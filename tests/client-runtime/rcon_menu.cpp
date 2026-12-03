#include <algorithm>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// Exercise the engine handler with a controlled peer, clock, keyboard and UI.
struct netadr_t { int endpoint; unsigned short port; };
static netadr_t rcon_address;
struct TestCvar { int integer; const char *string; };
static TestCvar running{0, ""}, address{0, ""};
static TestCvar *com_sv_running=&running, *rconAddress=&address;
enum { CA_DISCONNECTED=1, CA_CONNECTED=5, PORT_SERVER=29070 };
static bool NET_StringToAdr(const char *text, netadr_t *result) {
    if (std::strcmp(text, "localhost")) return false;
    *result = {35, 0};
    return true;
}
static unsigned short BigShort(unsigned short port) { return (port << 8) | (port >> 8); }
#ifdef _WIN32
#define Q_stricmp _stricmp
#define Q_stricmpn _strnicmp
#else
#include <strings.h>
#define Q_stricmp strcasecmp
#define Q_stricmpn strncasecmp
#endif
static void Q_strncpyz(char *out, const char *value, size_t size) { std::snprintf(out,size,"%s",value); }
static std::string lastReport;
static void Com_Printf(const char *format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    lastReport = text;
}
struct { int state, realtime; } cls;
struct { bool demoplaying; struct { netadr_t remoteAddress; } netchan; } clc;
using byte = unsigned char;
enum { CA_ACTIVE=8, KEYCATCH_UI=2, A_ENTER=13, A_KP_ENTER=14, A_ESCAPE=27, A_BACKSPACE=8, NS_CLIENT=0, MAX_RCON_MESSAGE=1024, MAX_CLIENTS=32 };
static std::map<std::string,std::string> vars;
static std::string action, packet;
static int catcher = KEYCATCH_UI;
static int Key_GetCatcher() { return catcher; }
static const char *Cmd_Argv(int index) { return index == 2 ? "0" : action.c_str(); }
static void Cvar_Set(const char *k,const char *v) { vars[k]=v; }
static const char *Cvar_VariableString(const char *k) { return vars[k].c_str(); }
static int Com_Clampi(int a,int b,int x) { return std::clamp(x,a,b); }
static void Com_RandomBytes(byte *p,int n) { memset(p,42,n); }
static bool NET_CompareAdr(const netadr_t *a,const netadr_t *b) { return a->endpoint==b->endpoint; }
static const char *va(const char *fmt,...) {
    static char out[256]; va_list args; va_start(args,fmt); vsnprintf(out,sizeof(out),fmt,args); va_end(args); return out;
}
#define Com_sprintf snprintf
static char *Sys_GetClipboardData() { return nullptr; }
static void Z_Free(void *) {}
static void NET_OutOfBandPrint(int,const netadr_t *peer,const char *fmt,...) {
    assert(peer->endpoint==35);
    char out[2048]; va_list args; va_start(args,fmt); vsnprintf(out,sizeof(out),fmt,args); va_end(args); packet=out;
}
#include "../../development-source/client-runtime/st_rcon_menu.inc"

static void selectAction(const char *name) { packet.clear(); action=name; AdminMenuCommand(); }
static void enterPassword() {
    selectAction("password");
    for (char c : std::string("testkey")) CL_AdminChar(c);
    assert(vars["ui_stRconMask"]=="*******");
    CL_AdminKey(A_ENTER);
    assert(packet=="rcon testkey echo "+std::string(verifyToken));
}

int main() {
    AdminReset(); cls.state=CA_ACTIVE; clc.netchan.remoteAddress={35};
    netadr_t stranger={12}, peer={35};
    selectAction("status"); assert(packet.empty());
    assert(vars["ui_stRconStatus"].find("Sign in first") != std::string::npos);
    enterPassword();
    assert(!AdminReply(&stranger,verifyToken));
    assert(!AdminReply(&peer,"other message"));
    assert(AdminReply(&peer,"Bad rconpassword.\n")); assert(!verified && !adminPassword[0]);
    enterPassword(); cls.realtime+=6000; AdminFrame(); assert(!verified && !adminPassword[0]);
    enterPassword(); std::string response=std::string(verifyToken)+"\n";
    assert(AdminReply(&peer,response.c_str()) && verified);
    selectAction("status"); assert(packet=="rcon testkey status st_actions");
    assert(AdminReply(&peer,"hostname: test\nmap: mp/ffa3\n"));
    assert(AdminReply(&peer,"cl score ping name\n-- ----- ---- ----\n0 3 45 Player"));
    assert(vars["ui_stRconLine0"]=="cl score ping name" && vars["ui_stRconLine2"]=="0 3 45 Player");
    assert(vars["ui_stRconRow0"]=="0");
    for (const char *verb : {"silence", "kick", "ban"}) {
        selectAction("status");
        assert(AdminReply(&peer,"ST_ROSTER 1\nST_PLAYER 3 invalid 0 Ignore\nST_PLAYER 4 0123456789abcdef 1 Player Four\n"));
        assert(vars["ui_stRconRow0"]=="1" && vars["ui_stRconLine0"]=="#4   Player Four   (silenced)");
        selectAction("select"); assert(vars["ui_stRconSilence"]=="Unsilence");
        selectAction(verb);
        assert(packet==std::string("rcon testkey sv_playeraction 4 0123456789abcdef ") +
                       (std::string(verb)=="silence" ? "unsilence" : verb));
        selectAction(verb); assert(packet.empty());
    }
    vars["ui_stRcon_sv_announce"]="Get ready"; selectAction("sv_announce");
    assert(packet=="rcon testkey sv_announce Get ready");
    vars["ui_stRcon_map"]="mp/ffa3"; selectAction("map"); assert(packet=="rcon testkey map mp/ffa3");
    vars["ui_stRcon_fraglimit"]="ten"; selectAction("fraglimit"); assert(packet.empty());
    vars["ui_stRcon_custom"]="echo hello world"; selectAction("custom"); assert(packet=="rcon testkey echo hello world");
    assert(AdminReply(&peer,"a\nb\nc\nd\nhello world\n")); selectAction("next"); assert(vars["ui_stRconLine0"]=="hello world");
    clc.netchan.remoteAddress=stranger; selectAction("status"); assert(packet.empty());
    selectAction("logout"); assert(!adminPassword[0] && vars["ui_stRconReady"]=="0");
    cls.state = CA_DISCONNECTED;
    assert(CL_AdminConsolePassword("/rconPassword fixture"));
    assert(lastReport.find("set locally") != std::string::npos);
    address.string = "localhost";
    assert(CL_AdminConsolePassword("/set rconPassword fixture"));
    assert(lastReport.find("Checking password") != std::string::npos);
    assert(AdminReply(&peer, "Bad rconpassword.\n"));
    assert(lastReport.find("rejected") != std::string::npos);
    cls.state = CA_ACTIVE;
    clc.netchan.remoteAddress = peer;
    assert(CL_AdminConsolePassword("/rconPassword fixture"));
    response = std::string(verifyToken) + "\n";
    assert(AdminReply(&peer,response.c_str()));
    assert(lastReport.find("accepted") != std::string::npos);
    return 0;
}
