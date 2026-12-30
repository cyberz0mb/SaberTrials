#include "st_weather_state.h"
#include "st_lighting_policy.h"
#include "game/bg_public.h"
#include <array>
#include <algorithm>
#include <cstring>
namespace stClientWeather {
static cvar_t *serverFeed,*groundFeed,*tracePolicy,*budget,*camera,*preset,*adaptive,*target,*status;
static stLighting::FrameBudget timing;
static int previousPreset=-1, previousTarget=0;
static bool previousAdaptive=false;
static std::array<int,720> benchmark;
static int samples=-1, lastTick=-1;
static void setInt(cvar_t *v,int n) {
    if (v->integer!=n) Cvar_SetValue(v->name,n);
}
static void startBenchmark() {
    if (cls.state!=CA_ACTIVE) { Com_Printf("Effects benchmark needs an active map.\n"); return; }
    samples=0; lastTick=-1;
    Com_Printf("Recording 720 in-game frame intervals.\n");
}
static void sampleBenchmark(int now,bool playing) {
    if (samples<0) return;
    if (cls.state!=CA_ACTIVE) { samples=-1; Com_Printf("Effects benchmark ended when the map closed.\n"); return; }
    if (!playing || lastTick<0 || now<=lastTick) {lastTick=playing?now:-1;return;}
    benchmark[samples++]=std::min(1000,now-lastTick);
    lastTick=now;
    if (samples==int(benchmark.size())) {
        std::sort(benchmark.begin(),benchmark.end());
        const char *message=va("720 frames: median %d ms, 95th percentile %d ms",benchmark[360],benchmark[683]);
        Cvar_Set(status->name,message); Com_Printf("Effects benchmark: %s.\n",message);
        samples=-1;
    }
}
static void init() {
    constexpr auto internal=CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL;
    serverFeed=Cvar_Get("st_wxFeed","",internal);
    groundFeed=Cvar_Get("st_wxGround","",internal);
    tracePolicy=Cvar_Get("st_wxTraces","1",internal);
    budget=Cvar_Get("st_wxBudget","100",internal);
    camera=Cvar_Get("st_wxCamera","0",internal);
    status=Cvar_Get("st_wxBenchmarkResult","",internal);
    preset=Cvar_Get("st_effectPreset","7",CVAR_ARCHIVE,"Visual effects quality preset");
    adaptive=Cvar_Get("st_effectAdaptive","0",CVAR_ARCHIVE,"Adapt local visual effects to measured frame times");
    target=Cvar_Get("st_effectTargetFPS","120",CVAR_ARCHIVE,"Target frame rate for adaptive effects");
    Cvar_CheckRange(preset,0,7,qtrue); Cvar_CheckRange(target,30,360,qtrue);
    Cmd_AddCommand("st_effectBenchmark",startBenchmark,"Measure frame times during 720 gameplay frames");
}
static void update(int now) {
    if (!serverFeed) return;
    const bool connected=cls.state==CA_ACTIVE && cl.snap.valid;
    const char *info=connected ? cl.gameState.stringData+cl.gameState.stringOffsets[CS_SERVERINFO] : "";
    const char *wire=Info_ValueForKey(info,"stwx");
    if (strcmp(serverFeed->string,wire)) {
        stwx::Policy verified;
        Cvar_Set(serverFeed->name,stwx::decode(wire,verified) ? wire : "");
    }
    const char *ground=Info_ValueForKey(info,"stwxfilm");
    if (strcmp(groundFeed->string,ground)) {
        stwx::GroundFilm verified;
        Cvar_Set(groundFeed->name,stwx::decodeGround(ground,serverFeed->string,verified) ? ground : "");
    }
    setInt(tracePolicy,strcmp(Info_ValueForKey(info,"stwxtrace"),"0")!=0);
    const bool cinematic=!connected || cl.snap.ps.pm_type==PM_INTERMISSION ||
        Cvar_VariableIntegerValue("st_photoMode") || !Cvar_VariableIntegerValue("cg_draw2D");
    const bool spectator=connected && (cl.snap.ps.pm_type==PM_SPECTATOR || cl.snap.ps.persistant[PERS_TEAM]==TEAM_SPECTATOR);
    setInt(camera,cinematic ? 0 : spectator ? 3 : Cvar_VariableIntegerValue("cg_thirdPerson") ? 2 : 1);
    // Menu, minimized and background frames do not represent the cost of gameplay.
    const bool playing=!cinematic && !Key_GetCatcher() && !Cvar_VariableIntegerValue("com_unfocused") &&
        !Cvar_VariableIntegerValue("com_minimized");
    sampleBenchmark(now,playing);
    const int p=preset->integer, wanted=target->integer;
    const bool automatic=adaptive->integer!=0;
    if (p!=previousPreset || wanted!=previousTarget || automatic!=previousAdaptive) {
        timing.reset(stLighting::Quality); previousPreset=p; previousTarget=wanted; previousAdaptive=automatic;
    }
    if (!automatic || !playing) timing.pause();
    else timing.sample(now,wanted);
    const int limits[]={0,25,36,55,75,90,100,100};
    const int scaling[]={50,75,100};
    setInt(budget,limits[stwx::clamp(p,0,7)]*(automatic?scaling[timing.tier]:100)/100);
}
}
