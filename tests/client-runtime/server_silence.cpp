// Exercise the server's silence state and moderation actions with isolated engine fixtures.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
#ifdef _WIN32
#define Q_stricmp _stricmp
#else
#include <strings.h>
#define Q_stricmp strcasecmp
#endif
using byte = unsigned char;
enum { MAX_CLIENTS = 32, MAX_NAME_LENGTH = 32, CS_ZOMBIE = 1, CS_CONNECTED = 2, CS_ACTIVE = 4 };
struct client_t { int state; char name[MAX_NAME_LENGTH]; };
static struct { client_t clients[MAX_CLIENTS]; } svs;
struct TestCvar { int integer; };
static TestCvar running{1}, maximum{4};
static TestCvar *com_sv_running = &running, *sv_maxclients = &maximum;
static std::vector<std::string> args;
static int nextId, notices;
static void Com_RandomBytes(byte *out, int size) { memset(out, ++nextId, size); }
#define Com_sprintf snprintf
static void Com_Printf(const char *, ...) {}
static void SV_SendServerCommand(client_t *, const char *, ...) { ++notices; }
static void Q_strncpyz(char *out, const char *value, size_t size) { snprintf(out, size, "%s", value); }
static void Q_StripColor(char *) {}
static int Cmd_Argc() { return int(args.size()); }
static const char *Cmd_Argv(int index) { return args[index].c_str(); }
static const char *Cmd_Args() { return ""; }
static void Cmd_ExecuteString(const char *) {}
static const char *va(const char *format, ...) {
    static char out[256];
    va_list list;
    va_start(list, format);
    vsnprintf(out, sizeof(out), format, list);
    va_end(list);
    return out;
}
#include "../../development-source/client-runtime/sv_rcon_menu.inc"

static void moderate(const char *slot, const char *id, const char *action) {
    args = {"sv_playeraction", slot, id, action};
    SV_AdminPlayerAction();
}

int main() {
    for (int slot = 0; slot < 2; ++slot) {
        svs.clients[slot].state = CS_ACTIVE;
        SV_AdminNewConnection(slot);
    }
    const std::string id = adminClients[0].id;
    const auto chat = {"say", "say_team", "say_clan", "tell", "voice_cmd", "gc", "SAY_CLAN"};
    for (const char *command : chat) assert(!SV_AdminChatBlocked(0, command));

    moderate("0", "0000000000000000", "silence");
    assert(!SV_AdminChatBlocked(0, "say"));

    moderate("0", id.c_str(), "silence");
    for (const char *command : chat) {
        notices = 0;
        assert(SV_AdminChatBlocked(0, command) && notices == 1);
        assert(!SV_AdminChatBlocked(1, command));
    }
    assert(!SV_AdminChatBlocked(0, "team") && !SV_AdminChatBlocked(0, "score"));

    moderate("0", id.c_str(), "unsilence");
    for (const char *command : chat) assert(!SV_AdminChatBlocked(0, command));
    SV_AdminRoster();
    SV_AdminAnnounce();
    puts("Silence covers every chat command, including clan chat, for the chosen connection only.");
}
