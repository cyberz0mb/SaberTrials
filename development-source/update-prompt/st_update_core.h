/* What the update prompt shows, driven by lines from SaberTrialsUpdate.exe. No engine or Windows calls. */
#ifndef ST_UPDATE_CORE_H
#define ST_UPDATE_CORE_H
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>
namespace stupdate {
enum class Page { None, Available, Downloading, Permission, Restarting, Error, Installed, Failed };
struct State {
    Page page = Page::None;
    std::string version, current, message;
    std::vector<std::string> notes;
    long long size = 0, received = 0;
    double speed = 0;           // bytes per second, smoothed
    int sampleTime = 0;
    long long sampleBytes = 0;
    bool offered = false, checked = false, quit = false;
};
inline std::vector<std::string> split(const std::string& text, char at) {
    std::vector<std::string> out(1);
    for (char c : text) { if (c == at) out.emplace_back(); else out.back() += c; }
    return out;
}
// The updater already sends plain text. Refuse color codes and control bytes here as well.
inline std::string plain(const std::string& text) {
    std::string out;
    for (unsigned char c : text) if (c >= 32 && c < 127 && c != '^' && out.size() < 400) out += (char)c;
    return out;
}
inline std::vector<std::string> paragraphs(const std::string& text) {
    std::vector<std::string> out;
    for (const auto& line : split(text, '\x1f')) { auto s = plain(line); if (!s.empty() && out.size() < 60) out.push_back(s); }
    return out;
}
inline void message(State& s, const std::string& line, int now) {
    const auto f = split(line, '\t');
    const auto& kind = f[0];
    if (kind == "installed" && f.size() == 3) {
        s.page = Page::Installed; s.version = plain(f[1]); s.notes = paragraphs(f[2]);
    } else if (kind == "failed" && f.size() == 3) {
        s.page = Page::Failed; s.version = plain(f[1]); s.current = plain(f[2]);
    } else if (kind == "available" && f.size() == 5) {
        // After a failed update this notice stays up, with Try again as its action.
        s.offered = true; s.version = plain(f[1]); s.current = plain(f[2]);
        s.size = std::max(0LL, std::atoll(f[3].c_str())); s.notes = paragraphs(f[4]);
        if (s.page != Page::Failed) s.page = Page::Available;
    } else if (kind == "progress" && f.size() == 2 && s.page == Page::Downloading) {
        s.received = std::max(s.received, std::min(s.size, std::atoll(f[1].c_str())));
        const int elapsed = now - s.sampleTime;
        if (elapsed >= 500) {
            const double rate = (s.received - s.sampleBytes) * 1000.0 / elapsed;
            s.speed = s.speed > 0 ? s.speed * .7 + rate * .3 : rate;
            s.sampleTime = now; s.sampleBytes = s.received;
        }
    } else if (kind == "checked") { s.checked = true; s.received = s.size; }
    else if (kind == "permission") s.page = Page::Permission;
    else if (kind == "quit") { s.page = Page::Restarting; s.quit = true; }
    else if (kind == "cancelled") { s.page = Page::Available; }
    else if (kind == "error" && f.size() == 2) { s.page = Page::Error; s.message = plain(f[1]); }
}
inline void begin(State& s, int now) {
    s.page = Page::Downloading; s.received = s.sampleBytes = 0; s.speed = 0; s.sampleTime = now; s.checked = false; s.message.clear();
}
// The updater ended without finishing what the player asked for.
inline void lost(State& s) {
    if (s.page == Page::Downloading || s.page == Page::Permission) { s.page = Page::Error; s.message = "The updater stopped. Restart the game to try again."; }
    s.offered = false;
}
inline float fraction(const State& s) { return s.size > 0 ? float(double(s.received) / s.size) : 0.f; }
inline std::string megabytes(long long bytes) {
    const long long tenths = (bytes * 10 + 524288) / 1048576;
    return tenths < 100 ? std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) : std::to_string((tenths + 5) / 10);
}
inline std::string remaining(const State& s) {
    if (s.speed < 1024 || s.received >= s.size) return "";
    const long long seconds = (long long)((s.size - s.received) / s.speed) + 1;
    if (seconds < 60) return std::to_string(seconds) + " sec left";
    if (seconds < 3600) return std::to_string((seconds + 59) / 60) + " min left";
    return "over an hour left";
}
inline float ease(float t) { t = 1 - std::max(0.f, std::min(1.f, t)); return 1 - t * t * t; }
}
#endif
