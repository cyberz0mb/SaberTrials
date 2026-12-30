// Use the tester's certificate for this one connection.
#include <vector>

namespace stPrivateWeatherTLS {
struct OwnedHandle {
    HANDLE value = nullptr;
    void close() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); value = nullptr; }
    ~OwnedHandle() { close(); }
    OwnedHandle() = default;
    OwnedHandle(const OwnedHandle &) = delete;
};

static std::string caPath() {
    wchar_t path[2048];
    const DWORD length = GetEnvironmentVariableW(L"ST_PRIVATE_WEATHER_CA", path, 2048);
    if (length < 4 || length >= 2048 || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return {};
    const DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, length, &result[0], size, nullptr, nullptr)) return {};
    return result;
}

static staccount::Response send(const staccount::Job &job, const std::string &ca, const std::string &route = {}) {
    if (ca.empty()) return {};
    wchar_t system[MAX_PATH];
    const UINT n = GetSystemDirectoryW(system, MAX_PATH);
    if (!n || n >= MAX_PATH) return {};
    const std::wstring executable = std::wstring(system, n) + L"\\curl.exe";
    std::wstring command = L"curl.exe -q --silent --noproxy * --no-netrc --no-location --max-redirs 0 "
        L"--proto =https --tlsv1.2 --no-ca-native --ssl-revoke-best-effort --resolve localhost:18443:127.0.0.1 "
        L"--connect-timeout 3 --max-time 8 --max-filesize 16384 --write-out \"\\n%{http_code}\" --config -";

    // The HTTP route/method/body limits and bearer grammar have already been checked by Send.
    // Curl config strings quote spaces, quotes and backslashes. No secrets reach argv or files.
    auto quoted = [](const std::string &s) { return nlohmann::json(s).dump(); };
    std::string config = "cacert = " + quoted(ca) + "\nurl = " + quoted("https://localhost:18443" + job.path)
        + "\nrequest = " + job.method + "\nheader = \"Content-Type: application/json\"\nheader = \"Accept: application/json\"\n";
    if (!route.empty()) config += "connect-to = " + quoted("localhost:18443:" + route + ":18444") + "\n";
    if (!job.bearer.empty()) config += "header = \"Authorization: Bearer " + job.bearer + "\"\n";
    if (job.method == "POST") config += "data-binary = " + quoted(job.body) + "\n";
    struct ClearConfig {
        std::string &value;
        ~ClearConfig() { if (!value.empty()) SecureZeroMemory(&value[0], value.size()); }
    } clear{config};
    if (config.size() > 32768) return {};

    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    OwnedHandle childIn, writeInput, readOutput, childOut, errorSink;
    if (!CreatePipe(&childIn.value, &writeInput.value, &inheritable, 65536) ||
        !CreatePipe(&readOutput.value, &childOut.value, &inheritable, 65536)) return {};
    errorSink.value = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (errorSink.value == INVALID_HANDLE_VALUE) return {};
    STARTUPINFOEXW start{};
    start.StartupInfo.cb = sizeof(start);
    start.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    start.StartupInfo.wShowWindow = SW_HIDE;
    start.StartupInfo.hStdInput = childIn.value;
    start.StartupInfo.hStdOutput = childOut.value;
    start.StartupInfo.hStdError = errorSink.value;
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    if (!bytes) return {};
    std::vector<unsigned char> storage(bytes);
    start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &bytes)) return {};
    HANDLE inherited[] = {childIn.value, childOut.value, errorSink.value};
    PROCESS_INFORMATION proc{};
    const BOOL launched = UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        inherited, sizeof(inherited), nullptr, nullptr) && CreateProcessW(executable.c_str(), &command[0],
        nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &start.StartupInfo, &proc);
    DeleteProcThreadAttributeList(start.lpAttributeList);
    if (!launched) return {};
    OwnedHandle process;
    process.value = proc.hProcess;
    CloseHandle(proc.hThread);
    childIn.close();
    childOut.close();
    errorSink.close();
    DWORD written = 0;
    const bool sent = WriteFile(writeInput.value, config.data(), static_cast<DWORD>(config.size()), &written, nullptr)
        && written == config.size();
    writeInput.close();
    if (!sent || WaitForSingleObject(process.value, 10000) != WAIT_OBJECT_0) {
        TerminateProcess(process.value, 1);
        WaitForSingleObject(process.value, 1000);
        return {};
    }
    DWORD code = 0;
    if (!GetExitCodeProcess(process.value, &code) || code != 0) return {};
    std::string data;
    char buffer[4096];
    DWORD count = 0;
    while (ReadFile(readOutput.value, buffer, sizeof(buffer), &count, nullptr) && count) {
        if (data.size() + count > 16388) return {};
        data.append(buffer, count);
    }
    if (data.size() < 4) return {};
    const size_t end = data.size() - 4;
    if (data[end] != '\n' || data[end + 1] < '1' || data[end + 1] > '5' ||
        data[end + 2] < '0' || data[end + 2] > '9' || data[end + 3] < '0' || data[end + 3] > '9') return {};
    staccount::Response response;
    response.status = (data[end + 1] - '0') * 100 + (data[end + 2] - '0') * 10 + data[end + 3] - '0';
    data.resize(end);
    response.body.swap(data);
    return response;
}
static staccount::Response send(const staccount::Job &job) { return send(job, caPath()); }
}
