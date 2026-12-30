#pragma once
#include "st_weather_state.h"
#include <array>
#include <climits>
#include <string>

namespace stWeatherPeers {
constexpr int capacity=32, maxInbox=4, requestLife=45000, hostLife=30000;
enum Kind { None, Request, Invite };

// The wire IDs identify this connection or invitation, independently of player slots and names.
inline int number(const char *s) {
    if (!s || !*s) return -1;
    int n=0;
    for (;*s;++s) {
        const int d=*s-'0';
        if (d<0 || d>9 || n>(INT_MAX-d)/10) return -1;
        n=n*10+d;
    }
    return n;
}
struct Pending {
    int ticket=0, target=0, consent=0;
    Kind kind=None;
    long long expires=0;
};
struct Peer {
    int id=0, leader=0, consent=0;
    long long nextRequest=0, lastPolicy=0;
    Pending out;
    std::string policy;
};
class Relay {
    int serial=0;
    int nextId() { if (serial==INT_MAX) serial=0; return ++serial; }
    void clearPending(int id) {
        for (auto &p:peers) if (p.id==id || p.out.target==id) p.out={};
    }
public:
    std::array<Peer,capacity> peers{};
    void reset() { peers={}; }
    void arrive(int slot) { if (!peers[slot].id) peers[slot].id=nextId(); }
    int slot(int id) const {
        if (id>0) for (int i=0;i<capacity;++i) if (peers[i].id==id) return i;
        return -1;
    }
    int followers(int id) const {
        int count=0;
        if (id) for (const auto &p:peers) if (p.leader==id) ++count;
        return count;
    }
    const Peer *incoming(int id) const {
        const Peer *first=nullptr;
        for (const auto &p:peers) if (p.out.ticket && p.out.target==id &&
            (!first || p.out.expires<first->out.expires ||
             (p.out.expires==first->out.expires && p.out.ticket<first->out.ticket))) first=&p;
        return first;
    }
    void leave(int slot) {
        Peer &p=peers[slot];
        if (!p.id) return;
        clearPending(p.id);
        p.leader=p.consent=0;
        p.policy.clear();
        for (auto &other:peers) if (other.leader==p.id) other.leader=other.consent=0;
    }
    void depart(int slot) { leave(slot); peers[slot]={}; }
    static bool setPolicy(Peer &p,const char *wire,long long now) {
        stwx::Policy verified;
        if (!stwx::decode(wire,verified)) return false;
        char normalized[128];
        if (!stwx::encode(verified,normalized,sizeof(normalized))) return false;
        p.policy=normalized; p.lastPolicy=now;
        return true;
    }
    bool ask(int from,int target,Kind kind,int consent,const char *wire,long long now) {
        Peer &a=peers[from]; const int to=slot(target);
        if (to<0 || from==to || !a.id || a.out.ticket || now<a.nextRequest ||
            (kind!=Invite && kind!=Request)) return false;
        a.nextRequest=now+1500;
        const Peer &b=peers[to];
        const Peer &host=kind==Invite?a:b, &guest=kind==Invite?b:a;
        if (host.leader || guest.leader || followers(guest.id) ||
            b.out.target==a.id || (kind==Request && consent<=0)) return false;
        int queued=0;
        for (const auto &p:peers) if (p.out.target==target) ++queued;
        if (queued>=maxInbox || (kind==Invite && !setPolicy(a,wire,now))) return false;
        a.out={nextId(),target,consent,kind,now+requestLife};
        return true;
    }
    bool answer(int to,int ticket,bool accept,int consent,const char *wire,long long now) {
        Peer &b=peers[to]; const Peer *first=incoming(b.id);
        if (!first || ticket<=0 || first->out.ticket!=ticket || now>=first->out.expires) return false;
        Peer &a=peers[slot(first->id)]; const auto pending=a.out;
        if (!accept) { a.out={}; return true; }
        Peer &host=pending.kind==Request?b:a, &guest=pending.kind==Request?a:b;
        const int agreed=pending.kind==Request?pending.consent:consent;
        if (host.leader || guest.leader || followers(guest.id) || agreed<=0) return false;
        if (pending.kind==Request && !setPolicy(host,wire,now)) return false;
        if (host.policy.empty()) return false;
        a.out={};
        clearPending(guest.id);
        // Discard outstanding arrangements in which the established controller would be a guest.
        if (host.out.kind==Request) host.out={};
        for (auto &other:peers) if (other.out.kind==Invite && other.out.target==host.id) other.out={};
        guest.leader=host.id; guest.consent=agreed;
        return true;
    }
    bool expire(long long now) {
        bool changed=false;
        for (int i=0;i<capacity;++i) {
            auto &p=peers[i];
            if (p.out.ticket && now>=p.out.expires) { p.out={}; changed=true; }
            if (!p.policy.empty()) {
                if (p.out.kind!=Invite && !followers(p.id)) p.policy.clear();
                else if (now-p.lastPolicy>=hostLife) { leave(i); changed=true; }
            }
        }
        return changed;
    }
};
}
