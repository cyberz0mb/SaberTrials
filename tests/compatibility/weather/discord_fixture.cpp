// Test-only replacement for the optional Discord adapter, never a game download.
// Independent game processes exchange the same two member fields on a private
// test directory, with authenticated-author IDs supplied by the fixture.
#define NOMINMAX
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include "social_api.h"
#include "weather_social_api.h"
namespace fs=std::filesystem;
static fs::path file;
static std::string card,grants;
static const char *env(const char *key) { auto v=std::getenv(key);return v?v:""; }
static uint64_t identity() { return std::strtoull(env("ST_WX_FIXTURE_USER"),nullptr,10); }
static void leave() { if (!file.empty()) { std::error_code error;fs::remove(file,error);file.clear(); } }
static void set(const char *match,const char *data,const char *allow) {
    if (!*match) { leave(); return; }
    const std::string scope=match;
    if (!identity() || !*env("ST_WX_FIXTURE_DIR") || scope.size()!=64 ||
        scope.find_first_not_of("0123456789abcdef")!=std::string::npos) return;
    auto target=fs::path(env("ST_WX_FIXTURE_DIR"))/scope/(std::to_string(identity())+".card");
    if (file==target && data==card && allow==grants) return;
    if (file!=target) { leave(); file=target; card.clear(); grants.clear(); fs::create_directories(file.parent_path()); }
    auto temp=file;temp.replace_extension(".tmp");
    { std::ofstream out(temp);out<<data<<'\n'<<allow<<'\n'<<GetCurrentProcessId()<<'\n'; }
    if (MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING)) { card=data; grants=allow; }
}
static bool visit(void (*add)(uint64_t,const char *,const char *)) {
    if (file.empty()) return false;
    for (const auto &entry:fs::directory_iterator(file.parent_path())) {
        if (entry.path()==file || entry.path().extension()!=".card") continue;
        std::ifstream in(entry.path());std::string state,approval;
        DWORD processId=0;
        if (!std::getline(in,state) || !std::getline(in,approval) || !(in>>processId)) continue;
        // The SDK's Connected flag describes membership even while the player idles.
        HANDLE actor=OpenProcess(SYNCHRONIZE,FALSE,processId);
        if (!actor) continue;
        const bool connected=WaitForSingleObject(actor,0)==WAIT_TIMEOUT;
        CloseHandle(actor);
        if (connected)
            add(std::strtoull(entry.path().stem().string().c_str(),nullptr,10),state.c_str(),approval.c_str());
    }
    return true;
}
static const STWeatherSocialApi weather={identity,set,visit};
static const STSocialApi social={[](const STSocialEvents*){},leave,[](){},[](){},[](const char*){},
                                [](uint64_t){},[](uint64_t,const char*){},[](bool){}};
extern "C" __declspec(dllexport) const STWeatherSocialApi *STDiscordWeatherV1(){return &weather;}
extern "C" __declspec(dllexport) const STSocialApi *STDiscordV1(){return &social;}
