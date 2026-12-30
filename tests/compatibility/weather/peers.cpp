#include "st_weather_peers.h"
#include <iostream>

int main() {
    using namespace stWeatherPeers;
    Relay room; for (int i=0;i<capacity;++i) room.arrive(i);
    const int host=room.peers[0].id, first=room.peers[1].id, second=room.peers[2].id;
    stwx::Policy rain; rain.state=stwx::Rainfall;
    char wire[128]; stwx::encode(rain,wire,sizeof(wire));
    if (number("")!=-1 || number("-1")!=-1 || number("99999999999")!=-1 || number("2147483647")!=INT_MAX) return 1;
    if (!room.ask(1,host,Request,72,"",100) || room.peers[1].leader || room.followers(host)) return 2;
    const int a=room.incoming(host)->out.ticket;
    if (room.answer(0,a+1,true,0,wire,200) || room.answer(0,a,true,0,"invalid",200)) return 3;
    if (!room.answer(0,a,true,0,wire,200) || room.peers[1].consent!=72 || room.peers[0].policy!=wire) return 4;
    if (!room.ask(0,second,Invite,0,wire,2000) || room.answer(2,room.peers[0].out.ticket,true,0,"",2100)) return 5;
    if (!room.answer(2,room.peers[0].out.ticket,true,95,"",2100) || room.followers(host)!=2 ||
        room.peers[2].leader!=host || room.peers[3].leader) return 6;
    if (room.ask(1,room.peers[3].id,Invite,0,wire,2200) || room.ask(3,first,Request,22,"",2200)) return 7;
    room.leave(1); if (room.followers(host)!=1 || room.peers[1].consent) return 8;
    room.depart(0); room.arrive(0);
    if (room.peers[0].id==host || room.peers[2].leader || room.ask(2,host,Request,94,"",4000)) return 9;
    const int newHost=room.peers[0].id;
    for (int i=1;i<=maxInbox;++i) if (!room.ask(i,newHost,Request,10+i,"",6000)) return 10;
    if (room.ask(6,newHost,Request,16,"",6000)) return 11;
    const int old=room.incoming(newHost)->out.ticket;
    if (!room.answer(0,old,false,0,"",6100) || room.answer(0,old,true,0,wire,6200)) return 12;
    room.expire(6000+requestLife); if (room.incoming(newHost)) return 13;
    if (!room.ask(3,newHost,Request,99,"",60000) || !room.answer(0,room.peers[3].out.ticket,true,0,wire,60001)) return 14;
    if (!room.expire(60001+hostLife) || room.peers[3].leader) return 15;
    room.reset(); room.arrive(0); if (room.peers[0].id==newHost) return 16;
    std::cout<<"Two-sided consent, multi-guest policy, queue limits, timeout, disconnect and slot reuse passed.\n";
}
