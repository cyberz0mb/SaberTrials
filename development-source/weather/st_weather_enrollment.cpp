#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include "st_weather_enrollment.h"
#include "../accounts/vendor/json.hpp"
#include "st_private_weather_tls.inc"

namespace stWeatherEnrollment {
namespace fs = std::filesystem;

static fs::path folder() {
    wchar_t value[32768];
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", value, 32768);
    if (!size || size >= 32768 || !fs::path(value).is_absolute()) return {};
    return fs::path(value) / L"SaberTrialsPrivateWeatherAccounts";
}

static bool regular(const fs::path &p) {
    const DWORD attributes = GetFileAttributesW(p.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

// Only called on the game thread. A tester can import a fresh invitation while the game is open.
static const staccount::Saved &identity() {
    static staccount::Saved saved;
    static fs::file_time_type previous;
    static std::chrono::steady_clock::time_point next;
    const auto now = std::chrono::steady_clock::now();
    if (now >= next) {
        next = now + std::chrono::seconds(2);
        const auto root = folder();
        const auto file = root / L"session.bin";
        std::error_code error;
        const auto stamp = fs::last_write_time(file, error);
        if (root.empty() || error || !regular(file) || !regular(root / L"weather-ca.pem")) {
            saved = {}; previous = {};
        } else if (stamp != previous) {
            saved = {};
            if (staccount::Load(file.u8string(), saved)) previous = stamp;
        }
    }
    if (saved.logout || saved.expires <= std::time(nullptr)) saved = {};
    return saved;
}
bool available() { return !identity().token.empty(); }
std::string session() { return identity().token; }

static bool privateAddress(const std::string &text, std::string &address) {
    IN_ADDR v4{};
    if (InetPtonA(AF_INET, text.c_str(), &v4) == 1) {
        const auto *p = reinterpret_cast<const unsigned char *>(&v4);
        if (!(p[0] == 10 || (p[0] == 172 && p[1] >= 16 && p[1] <= 31) ||
              (p[0] == 192 && p[1] == 168) || (p[0] == 100 && p[1] >= 64 && p[1] <= 127))) return false;
        address = text;
        return true;
    }
    IN6_ADDR v6{};
    if (InetPtonA(AF_INET6, text.c_str(), &v6) != 1 || (v6.u.Byte[0] & 0xfe) != 0xfc) return false;
    address = "[" + text + "]";
    return true;
}

staccount::Response send(const staccount::Job &job) {
    if (job.path != "/v1/weather/session" || job.method != "POST" || job.body.size() > 4096 ||
        job.bearer.size() != 43 || job.bearer.find_first_not_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return {};
    const auto root = folder();
    if (root.empty() || !regular(root / L"weather-ca.pem")) return {};
    const auto file = root / L"weather-forward-host.txt";
    std::string route;
    const DWORD attrs = GetFileAttributesW(file.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        std::error_code error;
        if (!regular(file) || fs::file_size(file, error) > 128 || error) return {};
        std::ifstream input(file);
        std::string ip;
        long long expires;
        if (!std::getline(input, ip) || !(input >> expires) || expires <= std::time(nullptr) ||
            !privateAddress(ip, route)) return {};
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) return {};
    return stPrivateWeatherTLS::send(job, (root / L"weather-ca.pem").u8string(), route);
}
}
