#include "st_weather_state.h"
#include "sv_weather_peers.inc"
namespace stServerWeather {
struct Field { int stwx::Policy::*member; const char *name,*initial; int min,max; cvar_t *cvar; };
static Field fields[]={
#define ST_WX_FIELD(member,local,host,initial,low,high) {&stwx::Policy::member,host,initial,low,high,nullptr},
#include "st_weather_fields.inc"
#undef ST_WX_FIELD
};
static cvar_t *enabled,*cycle,*melting,*tracePolicy,*advert,*groundAdvert,*traces;
static stwx::Policy last;
static stwx::GroundFilm ground;
static int lastMap=-1, lastTime=-1;
static bool active=false;
static void update() {
    stServerWeatherPeers::update();
    if (!enabled) {
        enabled=Cvar_Get("sv_stWeatherSync","0",CVAR_ARCHIVE,"Offer synchronized weather to participating clients");
        cycle=Cvar_Get("sv_stWeatherCycle","0",CVAR_ARCHIVE,"Automatically cycle server weather");
        melting=Cvar_Get("sv_stSnowMelting","1",CVAR_ARCHIVE,"Allow synchronized snow to melt");
        tracePolicy=Cvar_Get("sv_stWeatherTraces","1",CVAR_ARCHIVE,"Allow persistent cosmetic movement traces");
        for (auto &f:fields) {
            f.cvar=Cvar_Get(f.name,f.initial,CVAR_ARCHIVE,"Server weather condition");
            Cvar_CheckRange(f.cvar,f.min,f.max,qtrue);
        }
        advert=Cvar_Get("stwx","",CVAR_SERVERINFO|CVAR_ROM,"Optional synchronized weather description");
        groundAdvert=Cvar_Get("stwxfilm","",CVAR_SERVERINFO|CVAR_ROM,"Tatooine surface conditions at the last weather edit");
        traces=Cvar_Get("stwxtrace","",CVAR_SERVERINFO|CVAR_ROM,"Optional limit on persistent weather traces");
    }
    const char *restriction=tracePolicy->integer ? "" : "0";
    if (strcmp(traces->string,restriction)) Cvar_Set(traces->name,restriction);
    if (!enabled->integer) {
        if (*advert->string) Cvar_Set(advert->name,"");
        if (*groundAdvert->string) Cvar_Set(groundAdvert->name,"");
        active=false;
        return;
    }
    stwx::Policy p;
    for (const auto &f:fields) p.*(f.member)=f.cvar->integer;
    if (!cycle->integer) p.cycle=0;
    if (!melting->integer) p.melt=0;
    if (!active || lastMap!=sv.serverId || sv.time<lastTime || p.cycle!=last.cycle || p.seed!=last.seed) {
        p.previous=p.state; p.start=sv.time;
    } else if (p.state!=last.state) {
        p.previous=stwx::sample(last,stwx::Server,sv.time).state; p.start=sv.time;
    } else { p.previous=last.previous; p.start=last.start; }
    char wire[128];
    if (!stwx::encode(p,wire,sizeof(wire))) return;
    const bool reset=!active || lastMap!=sv.serverId || sv.time<lastTime;
    if (reset || strcmp(advert->string,wire)) {
        if (!Q_stricmp(Cvar_VariableString("mapname"),"mp/ffa3")) {
            if (reset) { ground=stwx::GroundFilm{}; ground.time=sv.time; }
            else { ground=stwx::sampleGround(ground,last,stwx::Server,sv.time,35.f,true); }
            char record[64];
            stwx::encodeGround(ground,wire,record,sizeof(record));
            Cvar_Set(groundAdvert->name,record);
        } else if (*groundAdvert->string) Cvar_Set(groundAdvert->name,"");
        Cvar_Set(advert->name,wire);
    }
    lastMap=sv.serverId; lastTime=sv.time; last=p; active=true;
}
}
