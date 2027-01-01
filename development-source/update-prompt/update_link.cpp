// Runs SaberTrialsUpdate.exe without a window and exchanges short text lines with it.
// Closing the game closes the pipes, which also ends a download that was in progress.
#include "update_link.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
namespace updateLink {
static HANDLE input, output;   // our ends: written to and read from the updater
static std::string buffer;
static bool closed = true;

static void release(HANDLE& handle) { if (handle) CloseHandle(handle); handle = nullptr; }

void stop() { release(input); release(output); buffer.clear(); closed = true; }

bool start() {
    stop();
    std::vector<wchar_t> path(32768);
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), (DWORD)path.size());
    if (!length || length >= path.size()) return false;
    std::wstring folder(path.data(), length);
    folder.erase(folder.find_last_of(L"\\/"));
    const std::wstring program = folder + L"\\SaberTrialsUpdate.exe";
    if (GetFileAttributesW(program.c_str()) == INVALID_FILE_ATTRIBUTES) return false;

    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
    HANDLE childInput = nullptr, childOutput = nullptr;
    if (!CreatePipe(&childInput, &input, &inherit, 0)) return false;
    if (!CreatePipe(&output, &childOutput, &inherit, 65536)) { release(childInput); stop(); return false; }
    SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);

    // Pass on these two handles and nothing else the game has open.
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> storage(size);
    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = childInput;
    startup.StartupInfo.hStdOutput = childOutput;
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE handles[] = {childInput, childOutput};
    std::wstring command = L"\"" + program + L"\" /menu " + std::to_wstring(GetCurrentProcessId());
    PROCESS_INFORMATION process = {};
    bool started = false;
    if (InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size)) {
        started = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                            handles, sizeof(handles), nullptr, nullptr) &&
                  CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, TRUE,
                                 CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, folder.c_str(),
                                 &startup.StartupInfo, &process);
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    release(childInput);
    release(childOutput);
    if (!started) { stop(); return false; }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    closed = false;
    return true;
}

bool read(std::string& line) {
    DWORD available = 0;
    if (!closed && !PeekNamedPipe(output, nullptr, 0, nullptr, &available, nullptr)) closed = true;
    if (!closed && available) {
        char data[4096];
        DWORD received = 0;
        if (ReadFile(output, data, available < sizeof(data) ? available : (DWORD)sizeof(data), &received, nullptr))
            buffer.append(data, received);
    }
    const size_t end = buffer.find('\n');
    if (end == std::string::npos) {
        if (buffer.size() > 65536) stop();
        return false;
    }
    line = buffer.substr(0, end);
    buffer.erase(0, end + 1);
    return true;
}

void send(const char* line) {
    if (!input) return;
    const std::string text = std::string(line) + "\n";
    DWORD sent = 0;
    if (!WriteFile(input, text.data(), (DWORD)text.size(), &sent, nullptr)) release(input);
}

bool ended() { return closed && buffer.find('\n') == std::string::npos; }
}
#else
namespace updateLink {
bool start() { return false; }
bool read(std::string&) { return false; }
void send(const char*) {}
bool ended() { return true; }
void stop() {}
}
#endif
