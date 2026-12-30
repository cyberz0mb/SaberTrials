#include "st_weather_peers.h"
#include "game/bg_public.h"
extern void STChat_WeatherNotice(const char *message);

namespace stWeatherPicker {
static cvar_t *mode,*roster,*ticket,*message,*feed,*offset;
static std::array<std::string,MAX_CLIENTS> ids;
static int savedSource=stwx::Map;
static bool following=false;
static void init() {
    constexpr auto flags=CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL;
    mode=Cvar_Get("st_wxPeerMode","0",flags); roster=Cvar_Get("st_wxPeerRoster","",flags);
    ticket=Cvar_Get("st_wxRequest","",flags); message=Cvar_Get("st_wxSharedStatus","Offline",flags);
    feed=Cvar_Get("st_wxSharedFeed","",flags); offset=Cvar_Get("st_wxSharedOffset","0",flags);
}
static bool onMap() { return cls.state==CA_ACTIVE && cl.snap.valid && !clc.demoplaying; }
static bool enhanced() {
    const char *r=Cvar_VariableString("st_activeRenderer");
    return !Q_stricmp(r,"rd-rend2") || !Q_stricmp(r,"rd-vulkan");
}
static const char *config(int i) { return cl.gameState.stringData+cl.gameState.stringOffsets[i]; }
static std::string name(int slot) {
    if (slot<0 || slot>=MAX_CLIENTS) return {};
    char clean[MAX_NAME_LENGTH]; Q_strncpyz(clean,Info_ValueForKey(config(CS_PLAYERS+slot),"n"),sizeof(clean));
    Q_StripColor(clean);
    return clean;
}
static int slotOf(const std::string &id) {
    if (!id.empty()) for (int i=0;i<MAX_CLIENTS;++i) if (id==ids[i]) return i;
    return -1;
}
static void showRoster() {
    std::string list;
    for (const auto &id:ids) { if (!list.empty()) list+=' '; list+=id.empty()?"0":id; }
    Cvar_Set(roster->name,list.c_str());
}
static void status(const std::string &s) { Cvar_Set(message->name,s.c_str()); }
static void notifyInvitation(const std::string &s) {
    Com_Printf("Shared weather: %s Open Setup > Network > Shared weather.\n",s.c_str());
    STChat_WeatherNotice(("Shared weather: "+s+"  Setup > Network > Shared weather").c_str());
}
static std::string target() {
    const std::string arg=Cmd_ArgsFrom(2);
    if (!arg.empty() && arg[0]=='@') {
        const std::string id=arg.substr(1); const int i=slotOf(id);
        if (i>=0 && i!=clc.clientNum && !name(i).empty()) return id;
    } else {
        std::string match;
        for (int i=0;i<MAX_CLIENTS;++i) {
            if (i==clc.clientNum || ids[i].empty() || arg.empty() || Q_stricmp(name(i).c_str(),arg.c_str())) continue;
            if (!match.empty()) { status("Several players have that name. Select one in Setup."); return {}; }
            match=ids[i];
        }
        if (!match.empty()) return match;
    }
    status("Select a player who is available for shared weather on this server."); return {};
}
static const char *localPolicy() {
    stwx::Policy p; const char *wire=Cvar_VariableString("st_wxHostPolicy");
    if (Cvar_VariableIntegerValue("st_weatherSource")==stwx::Client && stwx::decode(wire,p)) return wire;
    return nullptr;
}
static void rememberSource() {
    savedSource=Cvar_VariableIntegerValue("st_weatherSource");
    if (savedSource==stwx::Shared) savedSource=stwx::Map;
}
static void restore() {
    if (following && Cvar_VariableIntegerValue("st_weatherSource")==stwx::Shared) Cvar_SetValue("st_weatherSource",savedSource);
    following=false; Cvar_Set(feed->name,""); Cvar_Set(offset->name,"0");
}
static void reset() {
    restore(); ids={}; Cvar_Set(roster->name,""); Cvar_Set(ticket->name,""); Cvar_Set(mode->name,"0");
}
static bool changedSource() {
    const int s=Cvar_VariableIntegerValue("st_weatherSource");
    return following && s!=savedSource && s!=stwx::Shared;
}
static bool apply(const char *wire,int clockOffset) {
    stwx::Policy p; if (!stwx::decode(wire,p)) return false;
    Cvar_Set(offset->name,va("%d",clockOffset)); Cvar_Set(feed->name,wire); following=true; return true;
}
}

namespace stPeerWeather {
using namespace stWeatherPicker;
using stWeatherPeers::number;
static bool subscribed=false;
static int mapId=-1,serial=0,consent=0,leader=0,followers=0,incoming=0,inKind=0,outKind=0;
static int wanted=0;
static long long nextPublish=0,heartbeat=0;
static std::string previousPolicy;
static int hostPolicy() {
    if (!onMap()) return 0;
    const char *version=Info_ValueForKey(config(CS_SERVERINFO),"stwxpeer");
    if (!*version) return 0;
    return !strcmp(version,"1")?1:-1;
}
static bool advertised() { return hostPolicy()==1; }
static void send(const std::string &action) {
    if (advertised()) CL_AddReliableCommand(("stwxp "+action).c_str(),qfalse);
}
static void clearMembership() {
    consent=wanted=leader=followers=incoming=inKind=outKind=0; nextPublish=heartbeat=0; previousPolicy.clear();
    Cvar_Set(ticket->name,""); restore();
}
static void disconnect() {
    if (!subscribed) return;
    clearMembership(); reset(); subscribed=false; mapId=-1; status("Weather sharing ended. Previous weather restored.");
}
static std::string display(int id) { return name(slotOf(std::to_string(id))); }
static void intend(int host) {
    if (serial==INT_MAX) serial=0;
    wanted=host; consent=++serial; rememberSource();
}
static void frame(int now) {
    const bool capable=advertised();
    if (subscribed && (!capable || mapId!=cl.serverId || !enhanced())) {
        if (capable && mapId==cl.serverId) send("bye");
        disconnect();
    }
    if (hostPolicy()<0) {
        if (mode->integer!=-1) { Cvar_Set(mode->name,"-1");status("This host has disabled player weather sharing."); }
        return;
    }
    if (mode->integer==-1) Cvar_Set(mode->name,"0");
    if (!capable || !enhanced()) return;
    if (!subscribed) {
        subscribed=true; mapId=cl.serverId; Cvar_Set(mode->name,"1");
        status("Choose a player on this server."); send("hello");
    }
    const bool publishing=followers>0 || outKind==stWeatherPeers::Invite;
    if (changedSource() || (publishing && Cvar_VariableIntegerValue("st_weatherSource")!=stwx::Client)) {
        send("leave"); clearMembership(); status("Weather sharing ended."); return;
    }
    if (!publishing || now<nextPublish) return;
    const char *wire=localPolicy();
    if (wire && (now>=heartbeat || previousPolicy!=wire)) {
        previousPolicy=wire; nextPublish=static_cast<long long>(now)+500; heartbeat=static_cast<long long>(now)+7000;
        send("publish "+previousPolicy);
    }
}
static void command(const std::string &action) {
    if (!subscribed) { status("Enter a map with Rend2 or Vulkan to share weather."); return; }
    if (action=="leave") { send("leave"); clearMembership(); status("Left shared weather. Previous weather restored."); return; }
    const bool invite=action=="invite",request=action=="request",accept=action=="accept";
    if (invite || request) {
        if (outKind || leader || (request && followers)) {status("Finish or leave the current arrangement first.");return;}
        const std::string to=target(); if (to.empty()) return;
        if (request) { intend(number(to.c_str())); send("request "+to+" "+std::to_string(consent)); }
        else {
            const char *wire=localPolicy();
            if (!wire) { status("Select Client weather and apply your conditions first."); return; }
            send("invite "+to+" "+wire);
        }
        status("Waiting for the other player."); return;
    }
    if (accept || action=="decline") {
        if (!incoming || !*ticket->string || (Cmd_Argc()>2 && strcmp(Cmd_Argv(2),ticket->string))) {
            status("That invitation is no longer waiting."); return;
        }
        const std::string ref=ticket->string;
        if (!accept) { send("decline "+ref); return; }
        if (inKind==stWeatherPeers::Invite) { intend(incoming); send("accept "+ref+" "+std::to_string(consent)+" -"); }
        else {
            const char *wire=localPolicy();
            if (!wire) { status("Select Client weather and apply your conditions first."); return; }
            send("accept "+ref+" 0 "+wire);
        }
        return;
    }
    status("Choose Request, Invite, Accept, Decline or Leave in Shared weather.");
}
static bool receive() {
    if (strcmp(Cmd_Argv(0),"stwxp")) return false;
    if (!subscribed || !advertised() || mapId!=cl.serverId) return true;
    const char *action=Cmd_Argv(1);
    if (!strcmp(action,"roster") && Cmd_Argc()==2+MAX_CLIENTS) {
        std::array<std::string,MAX_CLIENTS> fresh;
        for (int i=0;i<MAX_CLIENTS;++i) {
            const int id=number(Cmd_Argv(2+i)); if (id<0) return true;
            if (id) fresh[i]=std::to_string(id);
        }
        ids=fresh; showRoster();
    } else if (!strcmp(action,"view") && Cmd_Argc()==10) {
        int v[8]; for (int i=0;i<8;++i) { v[i]=number(Cmd_Argv(i+2)); if (v[i]<0) return true; }
        if (v[2]>=MAX_CLIENTS || v[3]>2 || v[5]>2) return true;
        if (v[0] && (v[0]!=wanted || v[1]!=consent)) return true;
        const bool ended=leader && !v[0];
        const bool closedRequest=outKind==stWeatherPeers::Request && !v[3];
        const bool closedInvite=inKind==stWeatherPeers::Invite && incoming==wanted && incoming!=v[6];
        if (!v[0] && (ended || closedRequest || closedInvite)) { wanted=consent=0; restore(); }
        leader=v[0]; followers=v[2]; outKind=v[3]; inKind=v[5]; incoming=v[6];
        const bool newInvitation=incoming && v[7]!=number(ticket->string);
        Cvar_Set(ticket->name,v[7]?std::to_string(v[7]).c_str():"");
        if (incoming) {
            const std::string notice=display(incoming)+(inKind==stWeatherPeers::Request?" asks to follow your weather.":" invites you to follow their weather.");
            status(notice); if (newInvitation) notifyInvitation(notice);
        }
        else if (leader) status("Following "+display(leader)+".");
        else if (outKind) status("Waiting for "+display(v[4])+".");
        else if (followers) status(std::string("Controlling weather for ")+std::to_string(followers)+(followers==1?" player.":" players."));
        else if (ended) status("Weather sharing ended. Previous weather restored.");
        else if (closedRequest) status("The request closed. Choose a player to try again.");
        else status("Choose a player on this server.");
    } else if (!strcmp(action,"feed") && Cmd_Argc()==5) {
        const int host=number(Cmd_Argv(2)), agreed=number(Cmd_Argv(3));
        // A feed only activates after this client explicitly chose this connection and invitation.
        if (host>0 && agreed>0 && host==leader && host==wanted && agreed==consent) apply(Cmd_Argv(4),0);
    } else if (!strcmp(action,"unavailable")) {
        if (!leader && !outKind) wanted=consent=0;
        status("That player or invitation is no longer available.");
    }
    return true;
}
}
bool CL_WeatherPeerServerCommand() { return stPeerWeather::receive(); }
