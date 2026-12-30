#include "st_status.h"

namespace playerStatus {
static cvar_t *holocron, *localState;
static bool connected;
static int serverId;
static unsigned lastActivity, recentSends[2], sendCount;
static stActivity_t current, lastSent, connectActivity;

// Base already broadcasts EF_TALK in movement snapshots. Its existing ~t
// marker tells Saber Trials peers to draw typing only while that bit is set.
static stActivity_t wireActivity(stActivity_t activity) {
    return activity == ST_PRESENT && !CL_TrialsGame() ? ST_TYPING : activity;
}

static void init() {
    holocron = Cvar_Get("st_pauseHolocron","0",CVAR_ARCHIVE);
    localState = Cvar_Get("cl_stPlayerStatus","0",CVAR_ROM);
}

static void update() {
    unsigned now = (unsigned)cls.realtime;
    if (!holocron || cls.state != CA_ACTIVE || clc.demoplaying) {
        connected = false;
        if (localState && localState->integer) Cvar_Set("cl_stPlayerStatus","0");
        return;
    }
    if (!connected || serverId != cl.serverId) {
        connected = true;
        serverId = cl.serverId;
        lastActivity = now;
        sendCount = 0;
        current = ST_PRESENT;
        lastSent = connectActivity;
    }
    const int catcher = Key_GetCatcher();
    if (now - lastActivity >= 60000u) current = ST_AWAY;
    else if (catcher & KEYCATCH_CONSOLE) current = ST_PRESENT;
    else if (catcher & KEYCATCH_UI) current = holocron->integer == 1 ? ST_PAUSE_SITH : ST_PAUSE_JEDI;
    else if (catcher & KEYCATCH_MESSAGE) current = ST_TYPING;
    else current = ST_PRESENT;
    if (localState->integer != (int)current) Cvar_Set("cl_stPlayerStatus", va("%d", (int)current));
}

static bool supports() {
    const char *mod = Cvar_VariableString("fs_game");
    return CL_TrialsGame() || !*mod || !Q_stricmp(mod, "base") || CL_JAConnection();
}

static void requestUpdate() {
    // Share the normal userinfo budget with name, outfit and saber color changes.
    const unsigned now = (unsigned)cls.realtime;
    if (!CL_TrialsGame() && (Key_GetCatcher() & KEYCATCH_MESSAGE)) return;
    if (connected && wireActivity(current) != lastSent && supports() &&
        (sendCount < 2 || now - recentSends[0] >= 6100u))
        cvar_modifiedFlags |= CVAR_USERINFO;
}

static void writeMarker(char *info, stActivity_t activity) {
    const char letter = ST_ActivityLetter(activity);
    if (!letter || strlen(info) + 2 >= MAX_INFO_STRING) return;
    // Prefer the unoccupied cosmetic slot even if both fields have space.
    static const char *const fields[] = { "color2", "color1" };
    for (int occupied = 0; occupied < 2; ++occupied) {
        for (const char *field : fields) {
            const char *value = Info_ValueForKey(info,field);
            const size_t n = strspn(value,"0123456789");
            if (!n || strlen(value) + 2 > 15 || (value[n] != 0) != occupied) continue;
            if (value[n] && !ST_WearableName(value+n)) continue;
            char marked[16];
            memcpy(marked,value,n);
            marked[n] = '~'; marked[n+1] = letter;
            strcpy(marked+n+2,value+n);
            Info_SetValueForKey(info,field,marked);
            return;
        }
    }
}

static void writeConnectInfo(char *info) {
    const char *game = Cvar_VariableString("fs_game");
    connectActivity = ST_PRESENT;
    if (!*game || !Q_stricmp(game, "base") || !Q_stricmp(game, "japlus"))
        connectActivity = ST_TYPING;
    writeMarker(info, connectActivity);
}

static void write(char *info) {
    if (!connected || !supports()) return;
    const unsigned now = (unsigned)cls.realtime;
    recentSends[0] = recentSends[1]; recentSends[1] = now;
    if (sendCount < 2) ++sendCount;
    lastSent = wireActivity(current);
    writeMarker(info, lastSent);
}
}

void ST_StatusInput() { playerStatus::lastActivity = (unsigned)cls.realtime; }
