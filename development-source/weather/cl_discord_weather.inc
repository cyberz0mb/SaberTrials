#include "weather_social_api.h"
#include "st_weather_presence.h"

extern const STWeatherSocialApi *STChat_WeatherSocial(bool find);
extern std::string CL_SocialGameSession();
namespace stDiscordWeather {
using namespace stWeatherPicker;
using stWeatherPresence::Card;
static const STWeatherSocialApi *api;
static stWeatherPresence::Session session;
static stWeatherPresence::Roster peers;
static std::array<int,MAX_CLIENTS> claims;
static cvar_t *discoverable;
static std::string room, notice;
static uint64_t owner;
static int slot=-1;
static long long nextRead, missingSince, feedbackUntil;
static bool listing, findAfterLogin;
static long long loginUntil;

static std::string fingerprint(const std::string &s) {
    unsigned char bytes[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(bytes,reinterpret_cast<const unsigned char *>(s.data()),s.size());
    return st::Hex(bytes,6);
}
static std::string fresh() {
    unsigned char bytes[6];
    randombytes_buf(bytes,sizeof(bytes)); return st::Hex(bytes,sizeof(bytes));
}
static std::string visitId(uint64_t user,const std::string &nonce) {
    return fingerprint(room+"/"+std::to_string(user)+"/"+nonce);
}
static std::string matchKey() {
    const char *map=Info_ValueForKey(config(CS_SERVERINFO),"mapname");
    if (!*map || clc.clientNum<0 || clc.clientNum>=MAX_CLIENTS) return {};
    // Both values come from this host's game state. Friends using different
    // routes to the host still meet, without sending its address or name.
    const std::string raw="Saber Trials weather room 1\n"+std::to_string(cl.serverId)+"\n"+
                          std::to_string(clc.checksumFeed)+"\n"+map;
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(digest,reinterpret_cast<const unsigned char *>(raw.data()),raw.size());
    return st::Hex(digest,sizeof(digest));
}
static void init() {
    discoverable=Cvar_Get("st_weatherDiscoverable","1",CVAR_ARCHIVE);
}
static void stop() {
    if (room.empty()) return;
    if (api) api->presence("","","");
    room.clear(); peers.clear(); session={}; notice.clear(); owner=0; slot=-1;
    nextRead=missingSince=feedbackUntil=0; listing=false; reset();
    status("Weather sharing ended. Previous weather restored.");
}
static void member(uint64_t author,const char *record,const char *grants) {
    Card c;
    if (!author || author==owner || !Card::read(record,grants,c) || c.slot==slot) return;
    const auto player=name(c.slot);
    if (player.empty() || fingerprint(player)!=c.nameHash) return;
    ++claims[c.slot];
    peers.emplace(visitId(author,c.nonce),std::move(c));
}
static std::string display(const std::string &player) { return name(slotOf(player)); }
static void refresh(long long now) {
    const bool wasLive=session.live();
    const bool wasPending=session.pending() || !session.me.follows.peer.empty();
    if (changedSource()) session.leave();
    session.update(peers,localPolicy(),now);
    if (session.live()) apply(session.feed.c_str(),0);
    else if (following) restore();
    const auto &c=session.me;
    api->presence(room.c_str(),c.pack().c_str(),c.approvals().c_str());
    const std::string before=ticket->string;
    std::string current;
    if (!session.inbox.empty()) {
        const auto &invite=session.inbox.front();
        const std::string msg=display(invite.from.peer)+(invite.offer?" offers to share their weather.":" wants to sync with your weather.");
        current=invite.from.ticket;
        if (current!=before) notifyInvitation(msg);
        status(msg);
    } else if (session.live()) status("Following "+display(c.follows.peer)+".");
    else if (session.pending() || !c.follows.peer.empty()) status("Waiting for the other player.");
    else if (!c.grants.empty()) status("Sharing your weather with "+std::to_string(c.grants.size())+(c.grants.size()==1?" player.":" players."));
    else {
        if (wasLive) notice="Weather sharing ended. Previous weather restored.";
        else if (wasPending) notice="The sync request closed.";
        status(notice.empty()?"Choose a player to sync with.":notice);
    }
    if (before!=current) Cvar_Set(ticket->name,current.c_str());
    if (now<feedbackUntil) status(notice);
}
static bool feedback(const char *text) {
    notice=text; feedbackUntil=static_cast<long long>(cls.realtime)+5000; status(notice); return true;
}
static void frame(int now) {
    if (findAfterLogin && (now>=loginUntil || !onMap() || stPeerWeather::hostPolicy()!=0)) findAfterLogin=false;
    if (findAfterLogin && !CL_SocialGameSession().empty()) {
        findAfterLogin=false; STChat_WeatherSocial(true);
        status("Connecting to Discord to find players.");
    }
    if (!discoverable->integer || !onMap() || !enhanced() || stPeerWeather::hostPolicy()!=0) { stop(); return; }
    api=STChat_WeatherSocial(false);
    const uint64_t who=api?api->identity():0;
    if (!who) { stop(); return; }
    if (now<nextRead) return;
    const auto match=matchKey();
    if (match.empty()) { stop(); return; }
    if (room!=match || owner!=who || slot!=clc.clientNum) {
        stop(); room=match; owner=who; slot=clc.clientNum;
        session.me.slot=slot; session.me.nonce=fresh(); session.id=visitId(owner,session.me.nonce);
    }
    nextRead=static_cast<long long>(now)+250;
    const auto player=name(slot);
    if (player.empty()) { stop(); return; }
    session.me.nameHash=fingerprint(player);
    api->presence(room.c_str(),session.me.pack().c_str(),session.me.approvals().c_str());
    peers.clear(); claims.fill(0);
    if (!api->visit(member)) {
        if (!missingSince) missingSince=now;
        if (now-missingSince>15000) {
            session.leave(); restore(); ids={}; showRoster(); Cvar_Set(ticket->name,"");
            status("Reconnecting to players on this server.");
        } else if (!session.live()) status("Finding Saber Trials players on this server.");
        return;
    }
    missingSince=0;
    std::array<std::string,MAX_CLIENTS> freshIds{};
    for (auto it=peers.begin();it!=peers.end();) {
        if (claims[it->second.slot]!=1) it=peers.erase(it);
        else { freshIds[it->second.slot]=it->first; ++it; }
    }
    if (freshIds!=ids) { ids=freshIds; showRoster(); }
    refresh(now);
    if (!session.inbox.empty()) listing=true;
    if (listing && mode->integer!=3) Cvar_Set(mode->name,"3");
}
static bool command(const std::string &action) {
    if (action=="hide") {
        findAfterLogin=false; Cvar_Set("st_weatherDiscoverable","0"); stop(); status("Hidden from Shared Weather."); return true;
    }
    if (action=="find") {
        if (!onMap() || !enhanced()) { status("Join a map with Vulkan or Rend2 to find players."); return true; }
        Cvar_Set("st_weatherDiscoverable","1");
        api=STChat_WeatherSocial(true);
        if (!api || !api->identity()) {
            if (!api) { status("Update the Saber Trials client to connect Discord."); return true; }
            listing=true;
            if (CL_SocialGameSession().empty()) {
                if (!findAfterLogin) { Cbuf_AddText("login\n"); findAfterLogin=true; loginUntil=static_cast<long long>(cls.realtime)+300000; }
                status("Finish signing in with Discord to find players.");
            } else status("Connecting to Discord. Confirm the request if prompted.");
            return true;
        }
        listing=true; Cvar_Set(mode->name,"3"); nextRead=0; frame(cls.realtime);
        listing=true; Cvar_Set(mode->name,"3"); return true;
    }
    if (room.empty()) return false;
    notice.clear(); feedbackUntil=0;
    if (action=="leave") {
        session.leave(); restore(); notice="Left shared weather. Your weather is restored.";
    } else if (action=="request" || action=="invite") {
        const auto to=target(); if (to.empty()) return true;
        const bool offer=action=="invite";
        if (offer && !localPolicy()) return feedback("Choose Client weather to share your conditions.");
        if (!session.ask(to,fresh(),offer,cls.realtime)) return feedback("Leave the current sync before starting another.");
        if (!offer) rememberSource();
    } else if (action=="accept" || action=="decline") {
        const std::string ref=Cmd_Argc()>2?Cmd_Argv(2):ticket->string;
        const bool yes=action=="accept";
        if (yes && !session.inbox.empty() && session.inbox.front().from.ticket==ref) {
            if (session.inbox.front().offer) rememberSource();
            else if (!localPolicy()) return feedback("Choose Client weather to share your conditions.");
        }
        if (!session.answer(ref,yes,localPolicy()!=nullptr,cls.realtime)) return feedback("That sync request has closed.");
    } else return false;
    refresh(cls.realtime); return true;
}
}
