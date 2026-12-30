#include "st_weather_state.h"
#include <cstring>
#include <iostream>

int main() {
    using namespace stwx;
    Policy initial;
    initial.state=Snowfall; initial.previous=Rainfall; initial.start=5000;
    initial.seed=65432; initial.transition=4; initial.cycle=15;
    char packet[128]; Policy received;
    if (!encode(initial,packet,sizeof(packet)) || !decode(packet,received)) return 1;
    for (int t:{5000,5990,7000,8800,15234,599999,2147483600}) {
        const auto a=sample(initial,Server,t),b=sample(received,Shared,t);
        if (a.intensity!=b.intensity || a.state!=b.state || a.wind!=b.wind || a.seed!=b.seed) return 2;
    }
    if (sample(initial,Client,6000).state!=Rainfall ||
        sample(initial,Client,7000).intensity!=0 || sample(initial,Client,8000).state!=Snowfall) return 3;
    for (const char *bad:{"","2.","1.-1.1","1.999999999999999999999.","1.0.0.0.0.0.0.0.0.0.0.0.0.0.1.0.0"})
        if (decode(bad,received)) return 4;
    if (encode(initial,packet,4) || decode(nullptr,received)) return 5;
    std::cout<<"Weather policy, late join, transition and bounds passed.\n";
}
