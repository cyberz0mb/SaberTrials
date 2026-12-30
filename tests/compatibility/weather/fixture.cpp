// Exercise the production scene overlay without opening a window or loading a player profile.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "qcommon/q_shared.h"
#include "qcommon/qfiles.h"
#include "rd-common/tr_types.h"
#include "game/surfaceflags.h"
#include "st_cloud_field.h"

static void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
int Q_stricmp(const char *a, const char *b) { return std::strcmp(a,b); } // fixture shader names are lowercase
char *Info_ValueForKey(const char *info,const char *key) {
    static std::string result;
    result.clear();
    std::istringstream pairs(info[0]=='\\' ? info+1 : info);
    std::string name,value;
    while (std::getline(pairs,name,'\\') && std::getline(pairs,value,'\\')) {
        if (!Q_stricmp(name.c_str(),key)) { result=value; break; }
    }
    return result.data();
}
void Q_strncpyz(char *out,const char *in,int cap) {
    if (cap>0) std::snprintf(out,static_cast<size_t>(cap),"%s",in);
}

struct FixtureSurfaceShader { bool isSky = true; } sky;
struct Surface { FixtureSurfaceShader *shader = &sky; } surface;
struct BModel { vec3_t bounds[2]; } mapModel = {{{-2048,-2048,-512},{4096,4096,2048}}},
                                       movingModel = {{{-48,-14,-4},{48,14,4}}};
struct World { int numsurfaces = 1; Surface *surfaces = &surface; BModel *bmodels = &mapModel;
               const char *name = "maps/mp/ffa3.bsp"; } testWorld;
enum { MOD_BRUSH = 1 };
struct model_t { int type; const char *name; struct { BModel *bmodel; } data; };
model_t moving = {MOD_BRUSH, "*1", {&movingModel}};
static model_t *R_GetModelByHandle(int h) { return h == 13 ? &moving : nullptr; }
struct StoredEntity { refEntity_t e; };
StoredEntity sceneEntities[8];
struct FixtureLight { vec3_t origin, color; float radius; } sceneLights[4];
struct { World *world = &testWorld; vec3_t sunDirection={0,0,1}; struct {
    STCloudField stClouds{}; qhandle_t stCloudMaterial{};
    struct { bool active{}; vec3_t direction{},sky{}; } stDaylight;
    int num_entities, num_dlights; StoredEntity *entities = sceneEntities; FixtureLight *dlights = sceneLights;
} refdef; } tr;
bool fixtureLamp, fogWall;
static bool R_WeatherLampAt(int index, vec3_t origin, vec3_t color, float &radius) {
    if (!fixtureLamp || index!=0) return false;
    VectorSet(origin,120,22,0); VectorSet(color,1.f,.55f,.12f); radius=60.f; return true;
}
static int R_LightForPoint(vec3_t, vec3_t ambient, vec3_t directed, vec3_t dir) {
    VectorSet(ambient,60,50,35); VectorSet(directed,22,18,17); VectorSet(dir,0,0,1); return 1;
}
static void R_WeatherBladeTint(const refEntity_t &blade, vec3_t color) {
    VectorSet(color,blade.shaderRGBA[0]/255.f,blade.shaderRGBA[1]/255.f,blade.shaderRGBA[2]/255.f);
}
static bool R_WeatherCoreTint(const refEntity_t &line,byte *rgb) {
    std::copy_n(line.shaderRGBA,3,rgb); return line.customShader!=0;
}

int r_numpolys, r_numpolyverts, max_polys = 600, max_polyverts = 3000, mapRain;
int r_numdlights;
void RE_AddLightToScene(const vec3_t, float, float, float, float) { ++r_numdlights; }
int R_MapRainMode() { return mapRain; }
bool mapSnow;
bool R_MapHasSnow() { return mapSnow; }
std::array<int, 12> draws;
std::array<byte, 12> lastAlpha;
std::array<std::array<polyVert_t,4>,12> lastQuad;
std::vector<std::pair<float,byte>> fogDepths;
qhandle_t RE_RegisterShader(const char *name) {
    if (!std::strcmp(name,"st/weather/rain")) return 1;
    if (!std::strcmp(name,"st/weather/snow")) return 2;
    if (!std::strcmp(name,"st/weather/steam")) return 3;
    if (!std::strcmp(name,"st/weather/ripple")) return 4;
    if (!std::strcmp(name,"st/weather/settled")) return 5;
    if (!std::strcmp(name,"st/weather/fog")) return 6;
    if (!std::strcmp(name,"st/weather/lightscatter")) return 7;
    if (!std::strcmp(name,"st/weather/bladecore")) return 8;
    if (!std::strcmp(name,"st/weather/lensdrop")) return 9;
    if (!std::strcmp(name,"st/weather/lensdust")) return 10;
    if (!std::strcmp(name,"st/weather/lensrefract")) return 11;
    return 0;
}
void RE_AddPolyToScene(qhandle_t shader, int n, const polyVert_t *v, int polys) {
    require((n == 4 || n == 3) && polys >= 1 && polys <= 32 && shader >= 1 && shader < (int)draws.size(),"unexpected particle submission");
    for (int i = 0; i < n*polys; ++i) for (float component : v[i].xyz)
        require(std::isfinite(component),"non-finite weather vertex");
    r_numpolys+=polys; r_numpolyverts += n*polys; draws[shader]+=polys;
    lastAlpha[shader] = v[0].modulate[3];
    if (shader==6) fogDepths.emplace_back(v[0].xyz[0],v[0].modulate[3]);
    std::copy_n(v,n,lastQuad[shader].begin());
}

template<class T> static std::vector<T> lump(const std::vector<char> &bytes, const dheader_t &header, int index) {
    const auto &l = header.lumps[index];
    require(l.fileofs >= 0 && l.filelen >= 0 && l.filelen % sizeof(T) == 0 &&
            (size_t)l.fileofs + l.filelen <= bytes.size(), "invalid BSP lump");
    std::vector<T> result(l.filelen / sizeof(T));
    if (!result.empty()) std::memcpy(result.data(), bytes.data()+l.fileofs, l.filelen);
    return result;
}

// Read the actual world brushes and their individual face flags. All weather
// traces in the main BSP are vertical; dynamic model traces run in local space.
struct FixtureBsp {
    std::vector<dshader_t> shaders;
    std::vector<dbrush_t> brushes;
    std::vector<dbrushside_t> sides;
    std::vector<dplane_t> planes;
    std::vector<std::array<float,4>> xy;
    bool active = false;
    void load(const char *path) {
        std::ifstream stream(path,std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(stream)),{});
        require(bytes.size() > sizeof(dheader_t) && !std::memcmp(bytes.data(),"RBSP",4),"Tatooine BSP missing");
        dheader_t header;
        std::memcpy(&header,bytes.data(),sizeof(header));
        shaders = lump<dshader_t>(bytes, header, LUMP_SHADERS);
        brushes = lump<dbrush_t>(bytes, header, LUMP_BRUSHES);
        sides = lump<dbrushside_t>(bytes, header, LUMP_BRUSHSIDES);
        planes = lump<dplane_t>(bytes, header, LUMP_PLANES);
        const auto models = lump<dmodel_t>(bytes, header, LUMP_MODELS);
        require(!models.empty() && models[0].firstBrush == 0,"expected main world model");
        brushes.resize(models[0].numBrushes);
        VectorCopy(models[0].mins, mapModel.bounds[0]);
        VectorCopy(models[0].maxs, mapModel.bounds[1]);
        xy.clear();
        for (const auto &b : brushes) {
            auto box = std::array<float,4>{-1e8f,-1e8f,1e8f,1e8f};
            for (int j = 0; j < b.numSides; ++j) {
                const auto &p = planes[sides[b.firstSide+j].planeNum];
                for (int k = 0; k < 2; ++k) {
                    if (p.normal[k] == 1.f) box[k+2] = std::min(box[k+2],p.dist);
                    if (p.normal[k] == -1.f) box[k] = std::max(box[k],-p.dist);
                }
            }
            xy.push_back(box);
        }
        active = true;
    }
    bool interval(int i, const float *point, float &lo, float &hi, int &lowerFace, int &upperFace) const {
        const auto &b = brushes[i];
        const auto &bounds = xy[i];
        if (point[0] < bounds[0] || point[0] > bounds[2] || point[1] < bounds[1] || point[1] > bounds[3]) return false;
        lo = -1e8f; hi = 1e8f;
        lowerFace = upperFace = b.shaderNum;
        for (int j = 0; j < b.numSides; ++j) {
            const auto &s = sides[b.firstSide+j]; const auto &p = planes[s.planeNum];
            const float delta = p.dist - p.normal[0]*point[0] - p.normal[1]*point[1];
            if (std::fabs(p.normal[2]) < 1e-6f) { if (delta < 0.0f) return false; continue; }
            const float height = delta / p.normal[2];
            if (p.normal[2] > 0 && height < hi) { hi = height; upperFace = s.shaderNum; }
            if (p.normal[2] < 0 && height > lo) { lo = height; lowerFace = s.shaderNum; }
        }
        return lo <= hi;
    }
} fixtureBsp;

cvar_t modeCvar{}, detailCvar{}, fogCvar{}, previewCvar{};
bool closedRoom, waterFloor;
const float floorHeight = -32.f, slope = .12f;
int worldTraces, moverTraces;
struct FixtureImports {
    struct Var { std::string text; cvar_t data{}; cvar_t *handle=nullptr; };
    std::map<std::string,Var> vars;
    void Printf(int, const char*, ...) {}
    cvar_t *Cvar_Get(const char *name, const char *value, unsigned flags, const char *) {
        auto entry=vars.try_emplace(name);
        auto &v=entry.first->second;
        if (entry.second) {
            v.handle=!std::strcmp(name,"r_stWeather")? &modeCvar :
                !std::strcmp(name,"r_stWeatherDetail")? &detailCvar :
                !std::strcmp(name,"r_stFogDensity")? &fogCvar :
                !std::strcmp(name,"st_setupFogPreview")? &previewCvar : &v.data;
            if (v.handle==&previewCvar) require(flags==(CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL),"draft fog must stay temporary");
            v.handle->name=const_cast<char*>(entry.first->first.c_str()); v.handle->flags=flags;
            Cvar_Set(name,value);
        }
        return v.handle;
    }
    void Cvar_Set(const char *name,const char *value) {
        auto &v=vars.at(name); v.text=value; v.handle->string=v.text.data();
        v.handle->integer=std::atoi(value); v.handle->value=std::atof(value);
    }
    void Cvar_SetValue(const char *name,float value) { Cvar_Set(name,std::to_string(value).c_str()); }
    int Cvar_VariableIntegerValue(const char *name) {
        const auto i=vars.find(name); return i==vars.end()?0:i->second.handle->integer;
    }
    const char *Cvar_VariableString(const char *name) {
        const auto i=vars.find(name); return i==vars.end()?"":i->second.text.c_str();
    }
    void Cvar_CheckRange(cvar_t*, float, float, qboolean) {}
    int CM_LeafCluster(int) { return 1; }
    int CM_PointLeafnum(const float*) { return 1; }
    int CM_PointContents(const float *p,int) {
        if (!fixtureBsp.active) return p[2] < floorHeight + slope*p[0] ? (waterFloor ? CONTENTS_WATER : CONTENTS_SOLID) : 0;
        int result = 0;
        for (int i = 0; i < (int)fixtureBsp.brushes.size(); ++i) {
            float lo,hi; int lowerFace,upperFace;
            if (fixtureBsp.interval(i,p,lo,hi,lowerFace,upperFace) && p[2] >= lo && p[2] <= hi)
                result |= fixtureBsp.shaders[fixtureBsp.brushes[i].shaderNum].contentFlags;
        }
        return result;
    }
    void CM_BoxTrace(trace_t *out,const float *p,const float *end,const float*,const float*,int model,int mask,int) {
        *out = {}; out->fraction = 1.0f;
        if (model) {
            ++moverTraces;
            require(model == 1,"renderer handle must translate to the inline collision handle");
            float enter = 0.0f, exit = 1.0f; bool inside = true;
            for (int k = 0; k < 3; ++k) {
                const float low = movingModel.bounds[0][k], high = movingModel.bounds[1][k], delta = end[k]-p[k];
                inside &= p[k] >= low && p[k] <= high;
                if (std::fabs(delta) < 1e-8f) { if (p[k] < low || p[k] > high) { exit = -1.0f; break; } continue; }
                float a = (low-p[k])/delta, b = (high-p[k])/delta;
                if (a>b) std::swap(a,b);
                enter = std::max(enter,a); exit = std::min(exit,b);
            }
            if (enter <= exit) { out->fraction = enter; out->startsolid = inside ? qtrue : qfalse; }
        } else {
            ++worldTraces;
            if (!fixtureBsp.active && (end[0]!=p[0] || end[1]!=p[1])) {
                if (fogWall && end[0]>p[0]+24.f) out->fraction=24.f/(end[0]-p[0]);
            } else if (fixtureBsp.active) {
                const float dz = end[2] - p[2];
                for (int i = 0; i < (int)fixtureBsp.brushes.size(); ++i) {
                    if (!(fixtureBsp.shaders[fixtureBsp.brushes[i].shaderNum].contentFlags & mask)) continue;
                    float lo, hi; int lowerFace, upperFace;
                    if (!fixtureBsp.interval(i,p,lo,hi,lowerFace,upperFace)) continue;
                    if (p[2] >= lo && p[2] <= hi) { out->startsolid = qtrue; continue; }
                    const float fraction = ((dz>0 ? lo : hi)-p[2])/dz;
                    if (fraction >= 0.0f && fraction < out->fraction) {
                        out->fraction = fraction;
                        out->surfaceFlags = fixtureBsp.shaders[dz>0 ? lowerFace : upperFace].surfaceFlags;
                        out->contents = fixtureBsp.shaders[fixtureBsp.brushes[i].shaderNum].contentFlags;
                        VectorSet(out->plane.normal,0,0,dz>0 ? -1 : 1);
                    }
                }
            } else if (end[2] > p[2]) {
                out->fraction = 0.9f;
                out->surfaceFlags = closedRoom ? 0 : SURF_SKY;
            } else if (p[2] >= floorHeight+slope*p[0] && end[2] < floorHeight+slope*p[0]) {
                out->fraction = (floorHeight+slope*p[0]-p[2])/(end[2]-p[2]);
                out->contents = waterFloor ? CONTENTS_WATER : CONTENTS_SOLID;
                VectorSet(out->plane.normal,-slope,0,1); VectorNormalize(out->plane.normal);
            }
        }
        for (int k = 0; k < 3; ++k) out->endpos[k] = p[k] + out->fraction*(end[k]-p[k]);
    }
} ri;

// The analytical floor is a single clipped face. Stock BSP shelter and surface
// flags still come from the brush trace above. Private renderer runs exercise
// the actual BSP mark fragmenter on the full map geometry.
static int R_MarkFragments(int n,const vec3_t *corners,const vec3_t projection,int maxVerts,
                           vec3_t output,int maxPieces,markFragment_t *pieces) {
    if (n<3 || n>maxVerts || !maxPieces) return 0;
    for(int i=0;i<n;++i) {
        if (!fixtureBsp.active) {
            float denominator=projection[2]-slope*projection[0];
            if (std::fabs(denominator)<.001f) return 0;
            float t=(floorHeight+slope*corners[i][0]-corners[i][2])/denominator;
            if (t<0.f || t>3.f) return 0;
            VectorMA(corners[i],t,projection,output+3*i);
            continue;
        }
        vec3_t end; VectorMA(corners[i],3.f,projection,end);
        const vec3_t zero={}; trace_t hit;
        ri.CM_BoxTrace(&hit,corners[i],end,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
        if (hit.fraction>=1.f || hit.startsolid) return 0;
        VectorCopy(hit.endpos,output+3*i);
    }
    pieces[0].firstPoint=0; pieces[0].numPoints=n; return 1;
}

#include "tr_local_weather.inc"
#include "st_weather_masks.h"

refdef_t view{};
static std::vector<int> fizzTimes;
static void QDECL fizz(const float *pos,unsigned,int volume) {
    require(volume > 0 && volume <= 100 && std::isfinite(pos[0]),"spatial saber hiss");
    if (!fizzTimes.empty()) require(view.time-fizzTimes.back() >= 230,"sizzle sound limit");
    fizzTimes.push_back(view.time);
}
static void frame(int time) {
    view.time = time; r_numpolys = r_numpolyverts = 0; draws.fill(0); fogDepths.clear(); R_AddLocalWeather(&view);
}
static float visibility(float depth) {
    float transmission=1.f;
    for(const auto &layer:fogDepths) if(layer.first < depth) transmission*=1.f-layer.second/255.f;
    return transmission;
}
static void blade(int i, float x, float y, float z, float dx, float dy, float dz) {
    auto &e = sceneEntities[i].e;
    e = {}; e.reType = RT_SABER_GLOW; e.saberLength = 36.0f;
    VectorSet(e.origin,x,y,z); VectorSet(e.axis[0],dx,dy,dz);
}
static std::set<unsigned> simulation(int fps, int mode, int detail, bool closed = false) {
    modeCvar.integer = mode; detailCvar.integer = detail; closedRoom = closed;
    R_LocalWeatherMapLoaded();
    fizzTimes.clear();
    std::set<unsigned> hits;
    for (int i = 0; i <= fps * 8; ++i) {
        frame(i*1000/fps);
        for (const auto &p : steamPuffs) if (p.active) hits.insert(p.seed);
    }
    return hits;
}
#include "surface_check.inc"

static std::vector<unsigned> thunderEvents;
static void QDECL thunder(const float *,unsigned seed,int volume) {
    require(volume>0 && volume<255,"bounded thunder volume");
    thunderEvents.push_back(seed);
}

static void CheckBenchmarkStorms() {
    ri.Cvar_Set("st_wxSharedFeed","");
    ri.Cvar_Set("st_weatherSource","2"); ri.Cvar_Set("st_weatherIntensity","100");
    ri.Cvar_Set("st_weatherType","5"); ri.Cvar_Set("st_weatherTransition","0");
    ri.Cvar_Set("st_weatherCycle","0"); ri.Cvar_Set("st_weatherSeed","11");
    ST_SetWeatherThunder(thunder);
    view.rdflags=0;
    closedRoom=waterFloor=fixtureBsp.active=fogWall=false;
    tr.refdef.num_entities=0;
    std::vector<unsigned> reference;
    for (int fps : {25,60,144}) {
        thunderEvents.clear(); R_LocalWeatherMapLoaded();
        for (int i=0;i<fps*24;++i) {
            const int now=i*1000/fps;
            ST_UpdateWeatherFrame(now);
            tr.refdef.num_dlights=r_numdlights=0;
            BenchmarkLightning(view,ST_WeatherFrame(),true);
            BenchmarkLightning(view,ST_WeatherFrame(),true);
        }
        if (reference.empty()) reference=thunderEvents;
        require(thunderEvents.size()==2 && thunderEvents==reference,"two shared-clock thunder events across frame rates");
    }
    ri.Cvar_Set("st_weatherType","6"); ri.Cvar_Set("st_snowMelting","0");
    ri.Cvar_Set("r_stCharacterSnow","1");
    ST_UpdateWeatherFrame(28000);
    refEntity_t actor{}; actor.reType=RT_MODEL; actor.ghoul2=&actor;
    VectorSet(actor.origin,8,4,16);
    weatherLastRain=0; weatherLastSnow=true;
    for(int i=0;i<=30;++i) {
        weatherLastTime=28000+i*250;
        vec3_t ambient={30,30,30},direct={40,40,40},direction={0,0,1};
        CoatActor(actor,0,ambient,direct,direction);
    }
    const auto *film=ActorFilmSlot(actor.ghoul2,weatherLastTime,false);
    require(film!=nullptr,"tracked character snow");
    const float outside=film->snow;
    weatherLastSnow=false;
    for(int i=1;i<=12;++i) {
        weatherLastTime=35500+i*250;
        vec3_t ambient={30,30,30},direct={40,40,40},direction={0,0,1};
        CoatActor(actor,0,ambient,direct,direction);
    }
    require(film->snow>0 && film->snow<outside && ST_WeatherFrame().melt==0,
            "character snow recedes independently of permanent ground snow");
    // Two Ghoul2 instances can start in the same weather-cache bucket.
    // Both must keep accumulating across frames when rendered together.
    alignas(16) byte identities[ARRAY_LEN(actorFilms)+1][16]{};
    void *buckets[ARRAY_LEN(actorFilms)]{};
    refEntity_t pair[2]={actor,actor};
    for (auto &identity:identities) {
        unsigned slot=WeatherHash(unsigned(uintptr_t(identity)>>4))%ARRAY_LEN(actorFilms);
        if (buckets[slot]) {
            pair[0].ghoul2=buckets[slot];
            pair[1].ghoul2=identity;
            break;
        }
        buckets[slot]=identity;
    }
    require(pair[0].ghoul2!=pair[1].ghoul2,"fixture found two distinct colliding identities");
    ri.Cvar_Set("st_weatherType","4");
    ri.Cvar_Set("r_stCharacterWetness","1");
    ST_UpdateWeatherFrame(40000);
    weatherLastRain=Rain;
    weatherLastSnow=false;
    for (int i=0;i<=30;++i) {
        weatherLastTime=40000+i*250;
        for (const auto &model:pair) {
            vec3_t ambient={30,30,30},direct={40,40,40},direction={0,0,1};
            CoatActor(model,0,ambient,direct,direction);
        }
    }
    for (const auto &model:pair) {
        const auto *coat=ActorFilmSlot(model.ghoul2,weatherLastTime,false);
        require(coat && coat->model==model.ghoul2 && coat->wet>.5f,
                "each colliding character retains its own rain film");
    }
    testWorld.name="maps/mp/ffa5.bsp"; R_LocalWeatherMapLoaded();
    require(!weatherBenchmarkMap,"benchmark is restricted to the complete stock map path");
    std::cout<<"Benchmark storm timing, repeated views, character recovery and map scope passed.\n";
}
int main(int argc, char **argv) {
  try {
    require(argc == 2,"supply stock Tatooine BSP");
    R_RegisterLocalWeather(); AxisClear(view.viewaxis); view.fov_x=90.f; view.fov_y=72.f;
    ST_SetWeatherSizzle(fizz);
    require(modeCvar.integer == 0 && detailCvar.integer == 1,"default mode and detail");
    require(std::strstr(R_LocalWeatherShader("st/weather/steam"),"alpha_smoke.tga") &&
            std::strstr(R_LocalWeatherShader("st/weather/snow"),"gfx/stweather/flake"),"filtered depth-tested effect materials");
    byte pixels[4*STWeatherMaskSize*STWeatherMaskSize];
    for (const char *name : {"drop","flake","ring","native_drop","native_flake","halo","filament"}) {
        const std::string path = std::string("gfx/stweather/")+name;
        require(ST_FillWeatherMask(path.c_str(),pixels),"embedded weather texture");
        std::set<byte> gradations;
        for(int i=0;i<STWeatherMaskSize*STWeatherMaskSize;i++) gradations.insert(pixels[4*i+3]);
        require(gradations.size()>70 && pixels[3]<2,"soft transparent weather mask");
    }
    fixtureBsp.load(argv[1]); R_LocalWeatherMapLoaded();
    vec3_t spawn = {728,1424,-32}, room = {2840,-400,-16};
    require(WeatherSkyAt(spawn) && !WeatherSkyAt(room),"Tatooine open spawn and stucco ceiling");
    modeCvar.integer = 2; VectorCopy(spawn,view.vieworg); frame(1200);
    require(draws[1] > 0 && draws[2] == 0,"Tatooine personal Light rain submits geometry");
    std::cout << "Tatooine outdoor spawn submitted " << draws[1] << " Light rain streaks; stucco ceiling blocks sky.\n";

    fixtureBsp.active = false; VectorClear(view.vieworg); R_LocalWeatherMapLoaded();
    blade(0,30,0,0,0,1,0); blade(1,30,0,0,0,-1,0); blade(2,30,22,2,0,0,1);
    sceneEntities[3] = sceneEntities[0]; tr.refdef.num_entities = 4;
    WeatherBlade blades[MaxWeatherBlades]; require(GatherWeatherBlades(view,blades) == 3,"two staff ends and a second saber, duplicated glow removed");
    const vec3_t crossing = {30,14,40}, offEnd = {30,45,40}, vertical = {30,22,45};
    vec3_t hit;
    require(BladeRainHit(blades[0],crossing,25,-9,hit) && std::fabs(hit[1]-14.0f) < 0.01f,"swept drop contacts the actual blade");
    require(!BladeRainHit(blades[0],offEnd,25,-9,hit) && BladeRainHit(blades[2],vertical,42,14,hit),"blade endpoints and vertical axes");
    const auto hit25 = simulation(25,3,1), hit60 = simulation(60,3,1), hit144 = simulation(144,3,1);
    require(!hit25.empty() && hit25 == hit60 && hit25 == hit144,"same contact seeds at 25, 60 and 144 fps");
    const auto lowHits = simulation(60,2,0), highHits = simulation(60,2,2);
    require(!lowHits.empty() && highHits.size() > lowHits.size(),"steam follows quality budget");
    std::cout << "Eight seconds of three-blade rain produced " << hit60.size()
              << " matching contacts at 25/60/144 fps. Light rain produced " << lowHits.size()
              << " Performance and " << highHits.size() << " Quality contacts.\n";
    require(simulation(30,3,1,true).empty() && draws[1] == 0, "covered room stays dry");
    const auto snow25 = simulation(25,4,1), snow144 = simulation(144,4,1);
    require(!snow25.empty() && snow25 == snow144 && draws[2] > 0 && draws[1] == 0 &&
            !fizzTimes.empty() && draws[5] > 0,"snow reaches the blade and the sloped floor");
    require(simulation(30,4,1,true).empty() && fizzTimes.empty() && r_numpolys==0,"shelter excludes snow and sizzle");
    require(simulation(30,1,1).empty() && r_numpolys == 0,"Off is dry immediately");
    require(simulation(30,0,1).empty() && r_numpolys == 0,"clear map default draws no personal precipitation");
    mapRain = 3; require(!simulation(30,0,1).empty(),"native rainy map supports steam"); mapRain = 0;
    mapSnow = true; require(!simulation(30,0,1).empty() && draws[5]>0 && !fizzTimes.empty(),"native map snowfall settles and sizzles");
    mapSnow = false;
    tr.refdef.num_entities = 0;
    require(simulation(30,3,1).empty(),"unlit sabers never emit steam");
    require(fizzTimes.empty() && draws[4]>0,"unlit blade stays silent while rain splashes");
    waterFloor = true;
    simulation(30,4,2);
    require(draws[4]>0 && draws[5]==0,"snow melts into a ripple on water");
    waterFloor = false;
    ResetGroundWeather(); WeatherColumn floor{};
    floor.ground=true; floor.x=32; floor.bottom=floorHeight+slope*floor.x;
    VectorSet(floor.normal,-slope,0,1); VectorNormalize(floor.normal);
    LandPrecipitation(floor,42,1000,true);
    auto &mark=groundMarks[MarksPerWeather];
    require(mark.hold>=3000 && mark.hold<=5000 && mark.lifetime==mark.hold+800,"real-time settled duration");
    view.time=mark.birth+mark.hold; draws.fill(0); DrawGroundWeather(view,2);
    require(draws[5]==1 && lastAlpha[5]>180,"flake stays opaque while resting");
    for(const auto &v:lastQuad[5]) {
        vec3_t offset; VectorSubtract(v.xyz,mark.origin,offset);
        require(std::fabs(DotProduct(offset,mark.normal))<.001f,"mark follows the sloped floor");
    }
    view.time+=600; DrawGroundWeather(view,2); require(lastAlpha[5]>0 && lastAlpha[5]<100,"flake melts gradually");
    view.time+=201; draws.fill(0); DrawGroundWeather(view,2); require(!draws[5] && !mark.lifetime,"melt completes");
    std::cout<<"Snow produced "<<snow144.size()<<" matching blade contacts at 25/144 fps. Sloped landings, 3-5 s hold, melt, water, audio and cover passed.\n";
    int light[3], heavy[3];
    for (int detail = 0; detail < 3; ++detail) {
        detailCvar.integer = detail; modeCvar.integer = 2; frame(1700); light[detail] = draws[1];
        modeCvar.integer = 3; frame(1700); heavy[detail] = draws[1];
        require(heavy[detail] > light[detail],"rain is denser than Light rain at every detail");
    }
    require(light[0]<light[1] && light[1]<light[2] && heavy[0]<heavy[1] && heavy[1]<heavy[2],"three distinct precipitation budgets");
    view.rdflags = RDF_NOWORLDMODEL; frame(1750); require(r_numpolys == 0,"menu preview must stay dry");
    view.rdflags = RDF_SKYBOXPORTAL; frame(1750); require(r_numpolys == 0,"sky portal must not duplicate weather"); view.rdflags = 0;
    tr.refdef.num_entities = 1;
    auto &m = sceneEntities[0].e; m = {}; m.reType = RT_MODEL; m.hModel = 13;
    AxisClear(m.axis); VectorSet(m.origin,30,0,56); GatherWeatherMovers(view);
    WeatherColumn cached{}; vec3_t p = {30,20,7};
    require(WeatherSkyAt(p,&cached),"door open beside a rain column");
    VectorSet(m.axis[0],0,1,0); VectorSet(m.axis[1],-1,0,0); GatherWeatherMovers(view);
    require(!WeatherSkyAt(p,&cached) && moverTraces > 0,"rotating door covers a previously clear cached column");
    m.origin[0] += 120; GatherWeatherMovers(view);
    require(WeatherSkyAt(p,&cached),"sliding door reveals the sky immediately");
    m.origin[0] -= 120; blade(1,30,0,7,0,1,0); tr.refdef.num_entities = 2;
    require(simulation(60,3,2).empty(),"moving BSP roof prevents saber impacts");
    R_LocalWeatherMapLoaded();
    require(WeatherSkyAt(p),"a map change discards the previous map's moving roof");
    std::cout << "Rain/snow/off/map default, indoor cover, lit blades, live quality and translating/rotating doors passed.\n";
    modeCvar.integer=1; fixtureLamp=true; tr.refdef.num_entities=0; R_LocalWeatherMapLoaded();
    require(fogCvar.value==0.f,"personal fog defaults off");
    float previous=1.01f;
    for (int percent:{0,1,25,55,75,100}) {
        fogCvar.value=(float)percent; frame(4000+percent);
        const float near=visibility(40), far=visibility(450);
        require(far<=previous && (percent<25 || far<previous-.003f),"fog density steadily reduces distant visibility");
        require(near>=far && near>.70f,"clear foreground and stronger distance extinction");
        require(percent ? draws[6]>0 : !draws[6]&&!draws[7],"fog slider works with weather off");
        previous=far;
    }
    require(previous<.05f && visibility(1000)<.025f && draws[7]==1 && lastQuad[7][0].modulate[0]>lastQuad[7][0].modulate[2],"thick mist and warm map lamp");
    require(lastQuad[6][0].modulate[2]>lastQuad[6][3].modulate[2],"mist is softly lit from world up");
    previewCvar.value=0; frame(4101); require(!draws[6] && fogCvar.value==100,"clear preview without saving over dense fog");
    previewCvar.value=55; fogCvar.value=0; frame(4101); require(draws[6]>0 && fogCvar.value==0,"live preview without saving over clear skies");
    view.rdflags=RDF_NOWORLDMODEL|RDF_ST_SETUP_PREVIEW; tr.world=nullptr;
    frame(4101); require(draws[6]>0 && !draws[7],"offline setup uses fog without reading a map or its lights");
    tr.world=&testWorld; view.rdflags=0; previewCvar.value=-1;
    frame(4101); require(!draws[6],"ending preview restores saved atmosphere");
    fogCvar.value=100;
    fixtureLamp=false; R_LocalWeatherMapLoaded();
    blade(0,90,0,0,0,0,1); tr.refdef.num_entities=1;
    sceneEntities[0].e.shaderRGBA[1]=255;
    frame(4102); require(draws[7]==3 && !draws[8],"a glow without a luminous core keeps its authored shape");
    auto &line=sceneEntities[1].e; line={}; line.reType=RT_LINE; line.customShader=9; line.radius=1.f;
    VectorSet(line.origin,90,0,36); VectorSet(line.oldorigin,90,0,0); std::fill_n(line.shaderRGBA,4,255);
    tr.refdef.num_entities=2;
    frame(4102); require(draws[7]==3 && draws[8]==1 && lastQuad[7][0].modulate[1]==255 && !lastQuad[7][0].modulate[0],"green blade colors mist and retains its close luminous core");
    sceneEntities[2]=sceneEntities[0]; tr.refdef.num_entities=3;
    VectorSet(sceneLights[0].origin,90,0,18); VectorSet(sceneLights[0].color,0,1,0); sceneLights[0].radius=70;
    tr.refdef.num_dlights=1; frame(4102); require(draws[7]==3,"duplicate blade and its own dynamic light do not double the halo");
    fogWall=true; frame(4103); require(!draws[7] && !draws[8] && draws[6]>0,"opaque wall shields colored halos and core"); fogWall=false;
    view.rdflags=RDF_NOFOG; frame(4104); require(r_numpolys==0,"explicit no-fog scene");
    view.rdflags=RDF_NOWORLDMODEL; frame(4105); require(r_numpolys==0,"HUD and portraits stay clear");
    std::cout<<"Fog 0/1/25/55/75/100, foreground silhouettes, colored wall-occluded lamp and blade, and protected UI views passed.\n";
    CheckSurfaceWeather();
    CheckBenchmarkStorms();
  } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
