#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>

// The wire representation is a small, versioned weather description. Sample it
// against map time on each client, independently of display FPS and particle count.
namespace stwx {
enum Source { Off, Map, Client, Server, Shared };
enum State { Clear, PartlyCloudy, Overcast, Fog, Rainfall, Thunderstorm, Snowfall, Blizzard, DustStorm, Sandstorm };
struct Policy {
    int state=Clear, previous=Clear, start=0, seed=1, intensity=75, wind=25, windDegrees=0,
        cloud=55, accumulation=35, maxDepth=45, melt=30, drying=35, transition=3, cycle=0,
        rain=100, snow=100;
};
struct Frame {
    int source=Map, state=Clear, intensity=0, cloud=0, wind=0, windDegrees=0,
        accumulation=0, maxDepth=0, melt=30, drying=35, seed=1, time=0;
    bool traces=true;
    float budget=1.f;
};
inline int clamp(int v,int a,int b) { return std::max(a,std::min(v,b)); }
inline bool encode(const Policy &p,char *out,size_t cap) {
    const int written=std::snprintf(out,cap,"1.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d.%d",
        p.state,p.previous,p.start,p.seed,p.intensity,p.wind,p.windDegrees,p.cloud,
        p.accumulation,p.maxDepth,p.melt,p.drying,p.transition,p.cycle,p.rain,p.snow);
    return written>0 && static_cast<size_t>(written)<cap;
}
inline bool decode(const char *s,Policy &out) {
    if (!s || s[0]!='1' || s[1]!='.') return false;
    s+=2;
    Policy p;
    int *const dest[]={&p.state,&p.previous,&p.start,&p.seed,&p.intensity,&p.wind,&p.windDegrees,
        &p.cloud,&p.accumulation,&p.maxDepth,&p.melt,&p.drying,&p.transition,&p.cycle,&p.rain,&p.snow};
    const int bounds[]={9,9,2147483647,65535,100,100,359,100,100,100,100,100,60,3600,100,100};
    for (int i=0;i<16;++i) {
        if (*s<'0' || *s>'9') return false;
        int val=0, digits=0;
        do {
            const int digit=*s++-'0';
            if (++digits>10 || val>bounds[i]/10 || (val==bounds[i]/10 && digit>bounds[i]%10)) return false;
            val=val*10+digit;
        } while (*s>='0' && *s<='9');
        *dest[i]=val;
        if (i<15 && *s++!='.') return false;
    }
    if (*s || (p.cycle && p.cycle<15)) return false;
    out=p;
    return true;
}
inline int phaseState(const Policy &p,int phase) {
    if (!phase) return p.state;
    const std::uint32_t n=std::uint32_t(phase)*2654435761u+std::uint32_t(p.seed)*2246822519u;
    return int((n ^ (n>>16))%10u);
}
inline Frame sample(const Policy &p,int source,int now) {
    Frame f;
    f.source=source; f.seed=p.seed; f.time=now;
    const int elapsed=now>=p.start ? now-p.start : 0;
    const int interval=p.cycle>=15 ? p.cycle*1000 : 0;
    const int phase=interval ? elapsed/interval : 0;
    const int age=interval ? elapsed%interval : elapsed;
    const int next=phaseState(p,phase), prior=phase ? phaseState(p,phase-1) : p.previous;
    f.state=next; f.intensity=p.intensity;
    // A transition fades one weather type to zero before raising the next.
    const int blend=std::min(p.transition*1000,interval ? interval : 60000);
    if (blend>0 && age<blend && prior!=next) {
        const int twice=age*2;
        f.state=twice<blend ? prior : next;
        f.intensity=p.intensity*(twice<blend ? blend-twice : twice-blend)/blend;
    }
    f.cloud=p.cloud; f.wind=p.wind; f.windDegrees=p.windDegrees;
    if (f.state==Rainfall || f.state==Thunderstorm) f.intensity=f.intensity*p.rain/100;
    if (f.state==Snowfall || f.state==Blizzard) f.intensity=f.intensity*p.snow/100;
    f.accumulation=p.accumulation; f.maxDepth=p.maxDepth; f.melt=p.melt; f.drying=p.drying;
    return f;
}
struct GroundFilm {
    float wet=0.f, snow=0.f, puddle=0.f;
    int time=-1;
    static float unit(float n) { return std::max(0.f, std::min(1.f, n)); }
    void advance(int now, bool rain, bool snowing, float intensity, const Frame &w, float puddleLife, bool meltwater) {
        if (time>now) { *this=GroundFilm{}; }
        float seconds=time<0 ? 0.f : float(now-time)*.001f;
        time=now;
        const float wetBefore=wet;
        wet=unit(wet+seconds*(rain ? .11f*intensity : -.00065f*w.drying));
        float evaporation=1.f/std::max(1.f,puddleLife);
        puddle=unit(puddle+seconds*(rain ? .075f*intensity : -evaporation));
        float cap=.01f*w.maxDepth;
        if (snowing) snow=std::min(cap,snow+seconds*intensity*.00030f*w.accumulation);
        else if (w.melt>0) {
            const float previous=snow;
            const float meltRate=.00018f*w.melt*(rain ? 1.6f : 1.f);
            snow=std::max(0.f,snow-seconds*meltRate);
            if (meltwater && !rain && previous>snow) {
                // Meltwater dries from the instant the last snow disappears.
                const float melting=std::min(seconds,(previous-snow)/meltRate);
                const float dry=.00065f*w.drying;
                wet=unit(unit(wetBefore+melting*(meltRate*6.f-dry))-(seconds-melting)*dry);
            }
        }
    }
};

inline GroundFilm sampleGround(GroundFilm &boundary,const Policy &policy,int selected,int now,
                              float life,bool meltwater) {
    GroundFilm result=boundary;
    const int interval=policy.cycle>=15 ? policy.cycle*1000 : 0;
    const int blend=std::min(policy.transition*1000,interval ? interval : 60000);
    while (result.time<now) {
        const int start=result.time, elapsed=start-policy.start;
        const int age=interval ? elapsed%interval : elapsed;
        long long end=2147483647;
        if (age<blend/2) end=(long long)start+blend/2-age;
        else if (age<blend) end=(long long)start+blend-age;
        else if (interval) end=(long long)start+interval-age;
        const int stop=(int)std::min<long long>(end,now);
        // Within each half-transition the precipitation rate is linear.
        const auto w=stwx::sample(policy,selected,start+(stop-start)/2);
        const bool rain=w.intensity>0 && (w.state==stwx::Rainfall || w.state==stwx::Thunderstorm);
        const bool snow=w.intensity>0 && (w.state==stwx::Snowfall || w.state==stwx::Blizzard);
        result.advance(stop,rain,snow,.01f*w.intensity,w,life,meltwater);
        if (stop==end) boundary=result;
    }
    return result;
}

// Serialized separately from the original weather policy so older clients and
// hosts can continue to use that wire format. A checkpoint is sent only when
// the host changes a policy. All other frames use the shared map clock.
inline unsigned groundPolicyId(const char *wire) {
    unsigned hash=2166136261u;
    for (; *wire; ++wire) hash=(hash^static_cast<unsigned char>(*wire))*16777619u;
    return hash & 0x3fffffffu;
}
inline void encodeGround(const GroundFilm &film,const char *policy,char *out,size_t size) {
    auto fixed=[](float n) { return int(GroundFilm::unit(n)*10000.f+.5f); };
    std::snprintf(out,size,"1.%u.%d.%d.%d.%d",groundPolicyId(policy),film.time,
                  fixed(film.wet),fixed(film.snow),fixed(film.puddle));
}
inline bool decodeGround(const char *s,const char *policy,GroundFilm &out) {
    if (!s || s[0]!='1' || s[1]!='.') return false;
    s+=2;
    const int bounds[]={0x3fffffff,2147483647,10000,10000,10000};
    int fields[5]={};
    for (int i=0;i<5;++i) {
        if (*s<'0'||*s>'9') return false;
        int count=0;
        do {
            const int digit=*s++-'0';
            if (++count>10 || fields[i]>(bounds[i]-digit)/10) return false;
            fields[i]=fields[i]*10+digit;
        } while (*s>='0' && *s<='9');
        if (i<4 && *s++!='.') return false;
    }
    if (*s || static_cast<unsigned>(fields[0])!=groundPolicyId(policy)) return false;
    out.time=fields[1]; out.wet=fields[2]*.0001f;
    out.snow=fields[3]*.0001f; out.puddle=fields[4]*.0001f;
    return true;
}
}
