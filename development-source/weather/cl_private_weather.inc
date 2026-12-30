// A tester must explicitly enter this roster on a host without a native relay.
#include "../accounts/account.h"
#include "../accounts/vendor/json.hpp"
#include "../staff/st_staff_types.h"
#include <sodium.h>
#include <future>
#include <chrono>
#ifdef ST_PRIVATE_WEATHER_TESTING
extern std::string CL_SocialGameSession();
#else
#include "st_weather_enrollment.h"
#endif

namespace stPrivateWeather {
using namespace stWeatherPicker;
using Json=nlohmann::json;
static std::future<staccount::Response> task;
static staccount::Job cleanup;
static std::string lobby,bearer,role,queued,targetId,wanted,from,kind;
static int localSlot=-1;
static unsigned epoch=0,inFlight=0;
static long long nextPoll=0,lastContact=0;
static bool visible=false,offered=false;
static std::array<std::string,MAX_CLIENTS> accountNames;
#ifdef ST_PRIVATE_WEATHER_TESTING
static auto privateSession = &CL_SocialGameSession;
static auto sendPrivate = &staccount::Send;
#else
static auto privateSession = &stWeatherEnrollment::session;
static auto sendPrivate = &stWeatherEnrollment::send;
#endif
static bool validId(const std::string &s) { return s.size()==12 && s.find_first_not_of("0123456789abcdef")==std::string::npos; }
static std::string scope() {
    if (!onMap() || !enhanced() || stPeerWeather::hostPolicy()!=0 || clc.clientNum<0 || clc.clientNum>=MAX_CLIENTS) return {};
    const std::string endpoint=clc.serverAddress.type==NA_LOOPBACK ?
        "127.0.0.1:"+std::to_string(Cvar_VariableIntegerValue("net_port")):NET_AdrToString(&clc.serverAddress);
    const char *map=Info_ValueForKey(config(CS_SERVERINFO),"mapname");
    if (endpoint.empty() || !*map) return {};
    const std::string key="st-weather-lobby-1\n"+endpoint+"\n"+std::to_string(cl.serverId)+"\n"+map;
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(digest,reinterpret_cast<const unsigned char *>(key.data()),key.size());
    return st::Hex(digest,sizeof(digest));
}
static staccount::Job job(const std::string &action,const std::string &target,const std::string &wire,int age) {
    staccount::Job j; j.method="POST"; j.path="/v1/weather/session"; j.bearer=bearer;
    j.body=Json{{"action",action},{"lobby",lobby},{"slot",localSlot},{"target",target},{"state",wire},{"age",age}}.dump();
    return j;
}
static void accountName(int slot,const std::string &name) {
    if (accountNames[slot]==name) return;
    accountNames[slot]=name;
    const std::string var="st_wxPeerAccount"+std::to_string(slot);
    Cvar_Get(var.c_str(),"",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL); Cvar_Set(var.c_str(),name.c_str());
}
static void stop(bool notify) {
    if (!notify) cleanup={};
    if (!visible) return;
    if (notify && !lobby.empty() && !bearer.empty()) cleanup=job("hide","","",0);
    visible=offered=false; ++epoch; role.clear(); queued.clear(); targetId.clear(); wanted.clear(); kind.clear(); from.clear();
    lobby.clear(); bearer.clear(); localSlot=-1; lastContact=nextPoll=0;
    for (int i=0;i<MAX_CLIENTS;++i) accountName(i,"");
    reset(); status("Private weather sharing ended. Previous weather restored.");
}
static void command(const std::string &action) {
    if (action=="leave") { stop(true); return; }
    if (action=="find") {
        if (visible) return;
        const std::string where=scope(), session=privateSession();
        if (where.empty() || session.empty()) {status("Import your private weather invitation and enter a map with Rend2 or Vulkan.");return;}
        lobby=where; bearer=session; localSlot=clc.clientNum; visible=true; ++epoch;
        lastContact=cls.realtime; nextPoll=0; Cvar_Set(mode->name,"2"); status("Finding players on this server."); return;
    }
    if (!visible) {status("Choose Find players to enter this server's private roster.");return;}
    if (!queued.empty()) {status("Waiting for your last action.");return;}
    if (action=="request" || action=="invite") {
        if (role=="guest" || role=="pending" || (action=="request" && role=="host")) {status("Finish or leave the current arrangement first.");return;}
        const auto to=target(); if (to.empty()) return;
        if (action=="invite" && !localPolicy()) {status("Select Client weather and apply your conditions first.");return;}
        if (action=="request") { wanted=to; rememberSource(); } else offered=true;
        queued=action; targetId=to;
    } else if (action=="accept" || action=="decline") {
        if (!validId(ticket->string) || (Cmd_Argc()>2 && strcmp(Cmd_Argv(2),ticket->string))) {status("That invitation is no longer waiting.");return;}
        if (action=="accept") {
            if (kind=="invite") { wanted=from; rememberSource(); }
            else if (!localPolicy()) {status("Select Client weather and apply your conditions first.");return;}
        }
        queued=action; targetId=ticket->string;
    } else { status("Choose Request, Invite, Accept, Decline or Leave in Shared weather.");return; }
    nextPoll=0;
}
static void receive(const staccount::Response &r,int now) {
    if (r.status!=200) {
        if (r.status==401 || r.status==403 || now-lastContact>=27000) stop(true);
        else status("The private weather request could not be completed.");
        return;
    }
    try {
        const auto j=Json::parse(r.body);
        const auto next=j.at("role").get<std::string>();
        if (next=="ended") { stop(false);return; }
        if (next!="guest" && next!="host" && next!="pending" && next!="idle") throw std::runtime_error("role");
        std::array<std::string,MAX_CLIENTS> fresh,names;
        const auto &peers=j.at("peers");
        if (!peers.is_array() || peers.size()>MAX_CLIENTS) throw std::runtime_error("peers");
        for (const auto &row:peers) {
            const int i=row.at("slot").get<int>(); const auto id=row.at("id").get<std::string>();
            if (i<0 || i>=MAX_CLIENTS || i==localSlot || !fresh[i].empty() || !validId(id)) throw std::runtime_error("peer");
            fresh[i]=id; names[i]=row.at("name").get<std::string>();
        }
        ids=fresh; showRoster(); for (int i=0;i<MAX_CLIENTS;++i) accountName(i,names[i]);
        const auto &pending=j.at("incoming");
        const std::string oldTicket=ticket->string;
        kind.clear(); from.clear(); Cvar_Set(ticket->name,"");
        std::string notice;
        if (!pending.empty()) {
            const auto &p=pending.at(0); const auto ref=p.at("ref").get<std::string>();
            kind=p.at("kind").get<std::string>(); from=p.at("id").get<std::string>();
            const int participant=slotOf(from);
            if (!validId(ref) || participant<0 || (kind!="invite" && kind!="request")) throw std::runtime_error("invitation");
            Cvar_Set(ticket->name,ref.c_str());
            const auto player=name(participant); const auto &account=names[participant];
            notice=player+(player==account?"":" ("+account+")")+
                (kind=="request"?" asks to follow your weather.":" invites you to follow their weather.");
            if (ref!=oldTicket) notifyInvitation(notice);
        }
        if (next=="guest") {
            stwx::Policy p; const auto controller=j.at("controller_id").get<std::string>(); const auto age=j.at("age").get<long long>();
            if (!validId(controller) || wanted!=controller || slotOf(controller)<0 || age<0 || age>INT_MAX ||
                !stwx::decode(j.at("state").get<std::string>().c_str(),p)) {stop(true);return;}
            p.start=0; char wire[128]; stwx::encode(p,wire,sizeof(wire)); apply(wire,int(age-cl.serverTime));
            if (notice.empty()) notice="Following "+name(slotOf(controller))+".";
        } else {
            if (role=="guest") { wanted.clear(); restore(); }
            if (notice.empty()) {
                if (next=="host") {
                    const auto count=j.at("following").size();
                    notice=count?"Controlling weather for "+std::to_string(count)+(count==1?" player.":" players."):"Waiting for the other player.";
                }
                else if (next=="pending") notice="Waiting for the other player.";
                else notice="Choose a player on this server.";
            }
        }
        if (queued.empty() && next!="host" && next!="pending") offered=false;
        role=next; lastContact=now; status(notice);
    } catch (...) {stop(true);status("The private service returned an invalid weather session.");}
}
static void start(staccount::Job work) {
    try {task=std::async(std::launch::async,[work]{return sendPrivate(work);});}
    catch (...) {stop(false);status("The private weather service could not start.");}
}
static void frame(int now) {
    if (visible && (localSlot!=clc.clientNum || lobby!=scope() || bearer!=privateSession() || changedSource() ||
        ((role=="host" || offered) && Cvar_VariableIntegerValue("st_weatherSource")!=stwx::Client) || now-lastContact>=30000)) stop(true);
    if (task.valid()) {
        if (task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        staccount::Response response; try {response=task.get();} catch (...) {}
        if (visible && inFlight==epoch) receive(response,now);
    }
    if (!cleanup.path.empty()) { auto work=std::move(cleanup); cleanup={}; inFlight=epoch-1; start(std::move(work));return; }
    if (!visible || (queued.empty() && now<nextPoll)) return;
    const std::string action=queued.empty()?"roster":queued, target=targetId;
    std::string wire; int age=0; stwx::Policy p;
    if (const char *local=localPolicy()) {wire=local; stwx::decode(local,p);age=std::max(0,cl.serverTime-p.start);}
    queued.clear(); targetId.clear(); inFlight=epoch; nextPoll=static_cast<long long>(now)+4000;
    start(job(action,target,wire,age));
}
static void shutdown() {
    stop(stPeerWeather::hostPolicy()==0);
    if (task.valid()) {try {task.get();} catch (...) {}}
    if (!cleanup.path.empty()) { try {sendPrivate(cleanup);} catch (...) {} cleanup={}; }
}
}
