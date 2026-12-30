#include "st_weather_peers.h"

namespace stServerWeatherPeers {
using namespace stWeatherPeers;
static_assert(MAX_CLIENTS==capacity,"Weather peer slots must match the engine");
static Relay relay;
static cvar_t *enabled,*advert;
static int mapId=-1;
static bool dirty=true;
struct Delivery {
    std::string roster,view,feed;
    int connected=0, challenge=0;
    long long nextAction=0,nextPublish=0;
};
static std::array<Delivery,capacity> delivered;
static void clearAll() { relay.reset(); delivered={}; dirty=true; }
static void drop(int i) {
    if (i<0 || i>=capacity || !relay.peers[i].id) return;
    relay.depart(i); delivered[i]={}; dirty=true;
}
static void prune() {
    if (mapId!=sv.serverId) { mapId=sv.serverId; clearAll(); }
    for (int i=0;i<capacity;++i) if (relay.peers[i].id) {
        if (!svs.clients || i>=sv_maxclients->integer) { drop(i); continue; }
        const auto &cl=svs.clients[i]; const auto &sent=delivered[i];
        if (cl.state!=CS_ACTIVE || cl.lastConnectTime!=sent.connected || cl.challenge!=sent.challenge) drop(i);
    }
    if (relay.expire(svs.time)) dirty=true;
}
static void sendChanged(int i,std::string &before,const std::string &after) {
    if (before==after) return;
    if (!after.empty()) SV_SendServerCommand(&svs.clients[i],"stwxp %s",after.c_str());
    before=after;
}
static void update() {
    if (!enabled) {
        enabled=Cvar_Get("sv_stWeatherPeers","1",CVAR_ARCHIVE,"Allow consenting players to follow weather on this server");
        advert=Cvar_Get("stwxpeer","",CVAR_SERVERINFO|CVAR_ROM,"Same-server weather invitation protocol");
    }
    const char *version=enabled->integer?"1":"0";
    if (strcmp(advert->string,version)) { Cvar_Set(advert->name,version); clearAll(); }
    if (!enabled->integer || !svs.clients || !sv_maxclients) return;
    prune();
    if (!dirty) return;
    dirty=false;
    std::string roster="roster";
    for (const auto &p:relay.peers) roster+=" "+std::to_string(p.id);
    for (int i=0;i<capacity;++i) {
        const auto &p=relay.peers[i]; if (!p.id) continue;
        auto &sent=delivered[i]; auto &cl=svs.clients[i];
        // A slow client catches up with the latest snapshot without growing its reliable queue.
        if (cl.reliableSequence-cl.reliableAcknowledge>MAX_RELIABLE_COMMANDS/2) { dirty=true; continue; }
        sendChanged(i,sent.roster,roster);
        const Peer *incoming=relay.incoming(p.id);
        const std::string view=va("view %d %d %d %d %d %d %d %d",p.leader,p.consent,relay.followers(p.id),
            int(p.out.kind),p.out.target,incoming?int(incoming->out.kind):0,incoming?incoming->id:0,incoming?incoming->out.ticket:0);
        sendChanged(i,sent.view,view);
        const int host=relay.slot(p.leader);
        const std::string feed=host<0?"":std::string(va("feed %d %d ",p.leader,p.consent))+relay.peers[host].policy;
        sendChanged(i,sent.feed,feed);
    }
}
}

void SV_WeatherPeerDrop(client_t *cl) {
    if (svs.clients && cl) stServerWeatherPeers::drop(int(cl-svs.clients));
}
bool SV_WeatherPeerCommand(client_t *cl) {
    using namespace stServerWeatherPeers;
    if (strcmp(Cmd_Argv(0),"stwxp")) return false;
    if (!enabled || !enabled->integer || sv.state!=SS_GAME || cl->state!=CS_ACTIVE || cl->netchan.remoteAddress.type==NA_BOT) return true;
    prune();
    const int i=int(cl-svs.clients), argc=Cmd_Argc();
    if (i<0 || i>=capacity) return true;
    auto &p=relay.peers[i]; auto &sent=delivered[i]; const char *action=Cmd_Argv(1);
    if (!strcmp(action,"hello") && argc==2) {
        if (!p.id) { relay.arrive(i); sent.connected=cl->lastConnectTime; sent.challenge=cl->challenge; dirty=true; }
        return true;
    }
    if (!p.id) return true;
    if (!strcmp(action,"bye") && argc==2) { drop(i); return true; }
    if (!strcmp(action,"leave") && argc==2) { relay.leave(i); dirty=true; return true; }
    if (!strcmp(action,"publish") && argc==3) {
        if (svs.time<sent.nextPublish || (p.out.kind!=Invite && !relay.followers(p.id))) return true;
        sent.nextPublish=static_cast<long long>(svs.time)+400;
        const std::string previous=p.policy;
        if (Relay::setPolicy(p,Cmd_Argv(2),svs.time) && previous!=p.policy) dirty=true;
        return true;
    }
    if (svs.time<sent.nextAction) return true;
    sent.nextAction=static_cast<long long>(svs.time)+150;
    bool ok=false;
    if (argc==4 && !strcmp(action,"invite")) ok=relay.ask(i,number(Cmd_Argv(2)),Invite,0,Cmd_Argv(3),svs.time);
    else if (argc==4 && !strcmp(action,"request")) ok=relay.ask(i,number(Cmd_Argv(2)),Request,number(Cmd_Argv(3)),"",svs.time);
    else if (argc==5 && !strcmp(action,"accept")) ok=relay.answer(i,number(Cmd_Argv(2)),true,number(Cmd_Argv(3)),Cmd_Argv(4),svs.time);
    else if (argc==3 && !strcmp(action,"decline")) ok=relay.answer(i,number(Cmd_Argv(2)),false,0,"",svs.time);
    else return true;
    if (ok) dirty=true;
    else if (cl->reliableSequence-cl->reliableAcknowledge<MAX_RELIABLE_COMMANDS/2)
        SV_SendServerCommand(cl,"stwxp unavailable");
    return true;
}
