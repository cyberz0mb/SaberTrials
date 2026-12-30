#pragma once
#include "st_weather_state.h"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// Discord authenticates the author of each member record. IDs in this protocol
// refer to a single visit to a map. Network records can never execute commands.
namespace stWeatherPresence {
inline bool token(const std::string &s) {
    return s.size()==12 && s.find_first_not_of("0123456789abcdef")==std::string::npos;
}
struct Pair {
    std::string peer, ticket;
    bool is(const std::string &p,const std::string &t) const { return peer==p && ticket==t && !t.empty(); }
    bool operator==(const Pair &p) const { return peer==p.peer && ticket==p.ticket; }
    std::string pack() const { return peer.empty() ? "-" : peer+"."+ticket; }
    bool read(const std::string &s) {
        if (s=="-") { *this={}; return true; }
        if (s.size()!=25 || s[12]!='.' || !token(s.substr(0,12)) || !token(s.substr(13))) return false;
        peer=s.substr(0,12); ticket=s.substr(13); return true;
    }
};
struct Card {
    int slot=-1;
    std::string nonce, nameHash, policy;
    Pair request, offer, follows, declined;
    std::map<std::string,std::string> grants;
    std::string pack() const {
        return "1 "+std::to_string(slot)+" "+nonce+" "+nameHash+" "+request.pack()+" "+offer.pack()+" "+
               follows.pack()+" "+declined.pack()+" "+(policy.empty()?"-":policy);
    }
    std::string approvals() const {
        std::string result;
        for (const auto &g:grants) {
            if (!result.empty()) result+=' ';
            result+=Pair{g.first,g.second}.pack();
        }
        return result;
    }
    static bool read(const char *state,const char *approvals,Card &out) {
        if (!state || !approvals || std::char_traits<char>::length(state)>384 ||
            std::char_traits<char>::length(approvals)>850) return false;
        Card c; std::string ver,r,o,f,d,p,extra;
        std::istringstream in(state);
        if (!(in>>ver>>c.slot>>c.nonce>>c.nameHash>>r>>o>>f>>d>>p) || in>>extra || ver!="1" ||
            c.slot<0 || c.slot>=32 || !token(c.nonce) || !token(c.nameHash) ||
            !c.request.read(r) || !c.offer.read(o) || !c.follows.read(f) || !c.declined.read(d) ||
            (!c.request.peer.empty() && !c.offer.peer.empty())) return false;
        stwx::Policy verified;
        if (p!="-") { if (!stwx::decode(p.c_str(),verified)) return false; c.policy=p; }
        std::istringstream grants(approvals);
        while (grants>>extra) {
            Pair g;
            if (!g.read(extra) || g.peer.empty() || c.grants.size()>=31 ||
                !c.grants.emplace(g.peer,g.ticket).second) return false;
        }
        out=std::move(c); return true;
    }
    bool allows(const std::string &peer,const std::string &ticket) const {
        auto it=grants.find(peer); return it!=grants.end() && it->second==ticket && !ticket.empty();
    }
};

using Roster=std::map<std::string,Card>;
struct Invitation { Pair from; bool offer=false; };
class Session {
    long long expires=0;
    bool active=false;
    // A handled offer remains suppressed until the sender withdraws it, even
    // when two declines reach different recipients before an SDK update.
    std::set<std::string> handled;
public:
    std::string id;
    Card me;
    std::string feed;
    std::vector<Invitation> inbox;
    bool live() const { return active; }
    bool pending() const { return !me.offer.peer.empty() || !me.request.peer.empty(); }
    bool canControl() const { return me.follows.peer.empty() && me.request.peer.empty(); }
    void leave() {
        for (const auto &invite:inbox) handled.insert(invite.from.pack());
        if (!inbox.empty()) me.declined=inbox.front().from;
        inbox.clear(); me.request={}; me.offer={}; me.follows={}; me.grants.clear();
        feed.clear(); me.policy.clear(); expires=0; active=false;
    }
    bool ask(const std::string &who,const std::string &ticket,bool offer,long long now) {
        if (!token(who) || who==id || !token(ticket) || pending() || !me.follows.peer.empty() ||
            (!offer && !me.grants.empty()) || me.grants.count(who)) return false;
        (offer?me.offer:me.request)={who,ticket}; expires=now+45000; return true;
    }
    bool answer(const std::string &ticket,bool yes,bool haveWeather,long long now) {
        if (inbox.empty() || inbox.front().from.ticket!=ticket) return false;
        const auto invite=inbox.front(); const auto &p=invite.from;
        if (yes) {
            if (invite.offer) {
                if (!me.grants.empty() || pending() || !me.follows.peer.empty()) return false;
                me.follows=p; expires=now+45000;
            } else {
                if (!haveWeather || !canControl()) return false;
                me.grants[p.peer]=p.ticket;
            }
        } else me.declined=p;
        handled.insert(p.pack()); inbox.erase(inbox.begin()); return true;
    }
    void update(const Roster &peers,const char *local,long long now) {
        auto absentOrDeclined=[&](const Pair &p) {
            auto it=peers.find(p.peer);
            return it==peers.end() || it->second.declined.is(id,p.ticket) || now>=expires;
        };
        if (!me.request.peer.empty()) {
            if (absentOrDeclined(me.request)) me.request={};
            else if (peers.at(me.request.peer).allows(id,me.request.ticket)) {
                me.follows=me.request; me.request={}; expires=now+45000;
            }
        }
        if (!me.offer.peer.empty()) {
            if (!local || absentOrDeclined(me.offer)) me.offer={};
            else if (peers.at(me.offer.peer).follows.is(id,me.offer.ticket)) {
                me.grants[me.offer.peer]=me.offer.ticket; me.offer={};
            }
        }
        for (auto it=me.grants.begin();it!=me.grants.end();) {
            auto p=peers.find(it->first);
            if (!local || p==peers.end() ||
                (!p->second.request.is(id,it->second) && !p->second.follows.is(id,it->second)))
                it=me.grants.erase(it);
            else ++it;
        }
        me.policy=local && !me.grants.empty() ? local : "";
        if (!me.follows.peer.empty()) {
            auto p=peers.find(me.follows.peer);
            if (p!=peers.end() && p->second.allows(id,me.follows.ticket) && !p->second.policy.empty()) {
                active=true; feed=p->second.policy;
            } else if (active || absentOrDeclined(me.follows)) {
                active=false; feed.clear(); me.follows={};
            }
        }
        std::set<std::string> seen;
        inbox.clear();
        for (const auto &entry:peers) {
            const Card &c=entry.second;
            for (bool offer:{false,true}) {
                const Pair &msg=offer?c.offer:c.request;
                if (msg.peer!=id) continue;
                Pair p{entry.first,msg.ticket};
                const auto key=p.pack(); seen.insert(key);
                if (handled.count(key) || me.follows.is(p.peer,p.ticket) || me.allows(p.peer,p.ticket)) continue;
                if (canControl() && (!offer || (me.grants.empty() && !pending()))) inbox.push_back({p,offer});
            }
        }
        for (auto it=handled.begin();it!=handled.end();)
            if (!seen.count(*it)) it=handled.erase(it); else ++it;
    }
};
}
