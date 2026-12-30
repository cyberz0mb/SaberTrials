#include "st_weather_state.h"
#include <cstring>

namespace stWeatherControl {
struct Field { int stwx::Policy::*member; const char *name,*initial; int low, high; cvar_t *cvar; };
static Field fields[]={
#define ST_WX_FIELD(member,local,host,initial,low,high) {&stwx::Policy::member,local,initial,low,high,nullptr},
#include "st_weather_fields.inc"
#undef ST_WX_FIELD
};
static cvar_t *source,*cycle,*melting,*feed,*shared,*allowTraces,*budget,*draftKey,*draftValue;
static cvar_t *legacyMode,*hostPolicy,*sharedOffset,*windOut,*directionOut;
static stwx::Policy local,remote;
static stwx::Frame current;
static int lastTime=-1, lastSource=-1, lastCycle=-1, lastSeed=-1;
static bool remoteValid,inPreview;
static cvar_t *draftSettings,*hostGround;
static stwx::Policy displayed;
static char displayedWire[128];
static char remoteText[128];
static float value(const cvar_t *v) {
    if (inPreview && v && draftKey && draftKey->string[0] && !Q_stricmp(v->name,draftKey->string)) return draftValue->value;
    if (v && draftSettings && draftSettings->string[0]) {
        const char *staged=Info_ValueForKey(draftSettings->string,v->name);
        if (staged[0]) return atof(staged);
    }
    return v ? v->value : 0.f;
}
static int sourceMode(int old) {
    if (shared && shared->string[0]) return stwx::Shared;
    const int s=source ? int(value(source)) : -1;
    return s<0 ? (old==0 ? stwx::Map : old==1 ? stwx::Off : stwx::Client) : s;
}
}
static float ST_EffectValue(const cvar_t *v) { return stWeatherControl::value(v); }
static const stwx::Frame &ST_WeatherFrame() { return stWeatherControl::current; }
static int ST_WeatherAnimationTime() {
    using namespace stWeatherControl;
    if (current.source>=stwx::Server) return std::max(0,current.time-remote.start);
    if (current.source==stwx::Client && source && source->integer>=0) return std::max(0,current.time-local.start);
    return current.time;
}
static void ST_RegisterWeatherControl() {
    using namespace stWeatherControl;
    for (auto &f:fields) {
        f.cvar=ri.Cvar_Get(f.name,f.initial,CVAR_ARCHIVE,"Local weather conditions");
        ri.Cvar_CheckRange(f.cvar,f.low,f.high,qtrue);
    }
    source=ri.Cvar_Get("st_weatherSource","-1",CVAR_ARCHIVE,"Weather source. The initial value follows the saved outdoor weather.");
    ri.Cvar_CheckRange(source,-1,4,qtrue);
    legacyMode=ri.Cvar_Get("r_stWeather","0",CVAR_ARCHIVE,"Classic local precipitation setting");
    cycle=ri.Cvar_Get("st_weatherCycle","0",CVAR_ARCHIVE,"Cycle through weather conditions");
    melting=ri.Cvar_Get("st_snowMelting","1",CVAR_ARCHIVE,"Allow accumulated snow to melt");
    constexpr auto internal=CVAR_ROM|CVAR_INTERNAL|CVAR_TEMP;
    feed=ri.Cvar_Get("st_wxFeed","",internal,"Current server weather");
    hostGround=ri.Cvar_Get("st_wxGround","",internal,"Accumulated surface conditions at the last server weather edit");
    shared=ri.Cvar_Get("st_wxSharedFeed","",internal,"Consenting session weather");
    sharedOffset=ri.Cvar_Get("st_wxSharedOffset","0",internal,"Difference between weather and local map time");
    hostPolicy=ri.Cvar_Get("st_wxHostPolicy","",internal,"Weather available for an explicit sharing session");
    windOut=ri.Cvar_Get("st_wxWind","0",internal,"Resolved wind strength for cosmetic effects");
    directionOut=ri.Cvar_Get("st_wxWindDirection","0",internal,"Resolved wind direction for cosmetic effects");
    allowTraces=ri.Cvar_Get("st_wxTraces","1",internal,"Server environmental trace policy");
    budget=ri.Cvar_Get("st_wxBudget","100",internal,"Local effects budget");
    draftKey=ri.Cvar_Get("st_wxPreviewKey","",internal,"Weather preview control");
    draftValue=ri.Cvar_Get("st_wxPreviewValue","0",internal,"Weather preview value");
    draftSettings=ri.Cvar_Get("st_wxDraftSettings","",internal,"Local active-map weather preview");
    lastTime=lastSource=lastCycle=lastSeed=-1;
    remoteText[0]=0; remoteValid=false; current=stwx::Frame{};
}
static void ST_UpdateWeatherFrame(int now) {
    using namespace stWeatherControl;
    if (!source) return;
    const int old=legacyMode->integer;
    int selected=shared && *shared->string ? stwx::Shared : source->integer;
    if (selected<0) selected=old==0?stwx::Map:old==1?stwx::Off:stwx::Client;
    stwx::Policy next;
    for (const auto &f:fields) next.*(f.member)=stwx::clamp(f.cvar->integer,f.low,f.high);
    if (!cycle->integer) next.cycle=0;
    if (!melting->integer) next.melt=0;
    if (source->integer<0 && selected==stwx::Client) {
        next.state=old==4 ? stwx::Snowfall : stwx::Rainfall;
        next.intensity=old==2 ? 35 : 85;
        next.transition=0;
    }
    if (lastSource!=selected || lastTime<0 || now<lastTime || lastSeed!=next.seed || lastCycle!=next.cycle) {
        next.previous=next.state; next.start=now;
    } else if (next.state!=local.state) {
        next.previous=stwx::sample(local,stwx::Client,now).state; next.start=now;
    } else { next.previous=local.previous; next.start=local.start; }
    local=next; lastSource=selected; lastTime=now; lastCycle=next.cycle; lastSeed=next.seed;
    if (selected==stwx::Server || selected==stwx::Shared) {
        const char *wire=selected==stwx::Server ? feed->string : shared->string;
        if (std::strcmp(wire,remoteText)) {
            remoteValid=stwx::decode(wire,remote);
            Q_strncpyz(remoteText,wire,sizeof(remoteText));
        }
        if (!remoteValid) selected=stwx::Map;
    }
    {
        char wire[128]={};
        if (selected==stwx::Client) stwx::encode(local,wire,sizeof(wire));
        if (std::strcmp(hostPolicy->string,wire)) ri.Cvar_Set(hostPolicy->name,wire);
    }
    displayed=local;
    Q_strncpyz(displayedWire,hostPolicy->string,sizeof(displayedWire));
    if (draftSettings->string[0] && selected<stwx::Server) {
        const int previewSource=sourceMode(old);
        if (previewSource<stwx::Server) selected=previewSource;
        if (selected==stwx::Client && value(source)>=0) {
            for (const auto &f:fields)
                displayed.*(f.member)=stwx::clamp(int(value(f.cvar)),f.low,f.high);
            if (!value(cycle)) displayed.cycle=0;
            if (!value(melting)) displayed.melt=0;
            if (displayed.state!=local.state) displayed.previous=displayed.state;
            stwx::encode(displayed,displayedWire,sizeof(displayedWire));
        }
    }
    const long long sharedTime=static_cast<long long>(now)+sharedOffset->integer;
    const int clock=selected==stwx::Shared ? int(std::max(0LL,std::min(2147483647LL,sharedTime))) : now;
    current=stwx::sample(selected>=stwx::Server ? remote : displayed,selected,clock);
    if (selected<=stwx::Map) { current.state=stwx::Clear; current.intensity=0; }
    current.traces=allowTraces->integer!=0;
    current.budget=stwx::clamp(budget->integer,0,100)*.01f;
    const int wind=selected<=stwx::Map?0:current.wind;
    if (windOut->integer!=wind) ri.Cvar_SetValue(windOut->name,wind);
    if (directionOut->integer!=current.windDegrees) ri.Cvar_SetValue(directionOut->name,current.windDegrees);
}
static int ST_WeatherLegacyMode(int old) {
    using namespace stWeatherControl;
    const int selected=current.source;
    if (selected==stwx::Map || (selected>=stwx::Server && current.source==stwx::Map)) return 0;
    if (selected==stwx::Off) return 1;
    if (selected==stwx::Client && source && value(source)<0) return old;
    if (current.intensity<=0) return 1;
    if (current.state==stwx::Rainfall || current.state==stwx::Thunderstorm) return current.intensity<50 ? 2 : 3;
    if (current.state==stwx::Snowfall || current.state==stwx::Blizzard) return 4;
    return 1;
}
