#include "st_weather_presence.h"
#include <cstdio>
#include <cstdlib>
using namespace stWeatherPresence;

static void check(bool ok,int line) { if (!ok) { std::fprintf(stderr,"Weather presence check failed at %d\n",line); std::exit(1); } }
#define REQUIRE(test) check((test),__LINE__)
int main() {
    const std::string host="111111111111", guest="222222222222", third="333333333333", other="444444444444";
    const std::string ticket="abcdefabcdef", second="aaaaaaaaaaaa", reject="bbbbbbbbbbbb", fourth="cccccccccccc";
    Session a,b,c,d; a.id=host;b.id=guest;c.id=third;d.id=other;
    stwx::Policy rain; rain.state=stwx::Rainfall; rain.start=450; rain.wind=41;
    char wire[128]; REQUIRE(stwx::encode(rain,wire,sizeof(wire)));
    auto cycle=[&](long long now) {
        Roster r={{host,a.me},{guest,b.me},{third,c.me},{other,d.me}};
        for (auto session:{&a,&b,&c,&d}) {
            auto others=r; others.erase(session->id);
            session->update(others,session==&a?wire:nullptr,now);
        }
    };
    REQUIRE(b.ask(host,reject,false,100));cycle(120);
    REQUIRE(a.inbox.size()==1 && b.feed.empty() && d.feed.empty() && a.me.policy.empty());
    REQUIRE(!a.answer(ticket,true,true,125));REQUIRE(a.answer(reject,false,true,130));cycle(145);
    REQUIRE(!b.pending() && !b.live());
    REQUIRE(b.ask(host,ticket,false,200));cycle(230);
    REQUIRE(a.answer(ticket,true,true,240));cycle(250);cycle(275);cycle(300);
    REQUIRE(b.live() && b.feed==wire && !d.live() && !a.live());
    REQUIRE(a.ask(third,second,true,500));cycle(550);
    REQUIRE(c.answer(second,true,false,560));cycle(600);cycle(650);cycle(700);
    REQUIRE(c.live() && a.me.grants.size()==2 && c.feed==wire);
    rain.state=stwx::Snowfall;rain.wind=72;REQUIRE(stwx::encode(rain,wire,sizeof(wire)));
    cycle(800);cycle(850); REQUIRE(b.feed==wire && c.feed==wire && d.feed.empty());
    b.leave();cycle(900);cycle(940);REQUIRE(a.me.grants.size()==1 && !b.live() && c.live());
    c.update({},nullptr,1000);REQUIRE(!c.live() && c.feed.empty());
    REQUIRE(d.ask(host,fourth,false,1000)); cycle(47000); REQUIRE(!d.pending());
    Card encoded; a.me.slot=5;a.me.nonce=third;a.me.nameHash=host;
    REQUIRE(Card::read(a.me.pack().c_str(),a.me.approvals().c_str(),encoded) && encoded.slot==5);
    REQUIRE(!Card::read("1 32 111111111111 222222222222 - - - - -","",encoded));
    REQUIRE(!Card::read(a.me.pack().c_str(),"bad",encoded));
    std::puts("Discovery cards, consent, decline, offers, two followers, isolation, disconnect and expiry passed.");
}
