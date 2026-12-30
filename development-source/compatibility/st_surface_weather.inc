// Included by the scene frontend. Both renderers use the map collision flags,
// BSP mark clipping, entity lighting grid and the same bounded weather state.
enum STSurfaceOption {
    RainQuality, SnowQuality, WindResponse, SnowCover, Puddles, PuddleDensity, PuddleLife,
    WetSurfaces, WetStrength, Runoff, WetActors, SnowActors, RainSplashes, Reflections,
    SnowTracks, OtherTracks, Displacement, TraceLife, TraceDensity, SurfaceQuality,
    Clouds, ReplaceSky, CloudDensity, CloudSpeed, CloudShadows, CloudVolume, Scatter, CloudQuality,
    SurfaceOptionCount
};
struct STSurfaceSetting {
    const char *name, *label, *group, *help, *options, *initial;
    int tab, type, restart, backends, flags;
    float low, high;
};
const STSurfaceSetting surfaceSettings[] = {
#include "surface_settings.inc"
};
static_assert(sizeof(surfaceSettings)/sizeof(*surfaceSettings) == SurfaceOptionCount,"Surface controls and catalog differ");
cvar_t *surfaceCvars[SurfaceOptionCount];
cvar_t *surfacePreviewKey,*surfacePreviewValue;
float SurfaceSetting(STSurfaceOption key) {
    return surfaceCvars[key] ? ST_EffectValue(surfaceCvars[key]) : 0.f;
}
void RegisterSurfaceSettings() {
    const int internal=CVAR_ROM|CVAR_INTERNAL|CVAR_TEMP;
    surfacePreviewKey=ri.Cvar_Get("st_wxPreviewKey","",internal,"Private weather preview option");
    surfacePreviewValue=ri.Cvar_Get("st_wxPreviewValue","0",internal,"Private weather preview value");
    for (int i=0;i<SurfaceOptionCount;++i) {
        const auto &row=surfaceSettings[i];
        surfaceCvars[i]=ri.Cvar_Get(row.name,row.initial,row.flags,row.help);
        ri.Cvar_CheckRange(surfaceCvars[i],row.low,row.high,row.type==3 ? qfalse : qtrue);
    }
}

using SurfaceFilm=stwx::GroundFilm;
SurfaceFilm surfaceFilm;

// A server or invitation publishes the beginning of the current weather policy.
// Integrate its completed transition halves and cycles at identical boundaries on
// every client. Keep the last complete boundary so normal frames cost one sample.
struct SurfaceTimeline {
    SurfaceFilm carry,base;
    stwx::Policy active;
    char wire[128]{}, groundWire[64]{};
    int source=-1, resetAt=-1;
    float puddleLife=0.f;

    SurfaceFilm integrate(const stwx::Policy &policy,int selected,int now,float life) {
        const int startOfFilm=std::max(policy.start,carry.time);
        const int origin=std::max(startOfFilm,resetAt);
        if (base.time<origin || now<base.time || life!=puddleLife) {
            base=resetAt>=startOfFilm ? SurfaceFilm{} : carry;
            base.time=origin; puddleLife=life;
        }
        return stwx::sampleGround(base,policy,selected,now,life,weatherBenchmarkMap);
    }

    SurfaceFilm sample(const stwx::Policy &policy,const char *encoded,int selected,int now,const char *checkpoint="") {
        const float life=SurfaceSetting(PuddleLife);
        if (source!=selected || std::strcmp(wire,encoded) || std::strcmp(groundWire,checkpoint)) {
            if (source!=selected || policy.start<active.start) {
                carry=SurfaceFilm{}; resetAt=-1;
            } else {
                // State changes have a shared map timestamp. An edit to a rate
                // takes effect when received, without rewriting older deposits.
                const int changeAt=policy.start>active.start ? policy.start : now;
                if (resetAt<=changeAt) {
                    carry=integrate(active,source,changeAt,life);
                    resetAt=-1;
                }
            }
            SurfaceFilm host;
            if (stwx::decodeGround(checkpoint,encoded,host) && host.time>=policy.start) {
                carry=host;
                if (resetAt<=host.time) resetAt=-1;
            }
            Q_strncpyz(groundWire,checkpoint,sizeof(groundWire));
            source=selected; active=policy; Q_strncpyz(wire,encoded,sizeof(wire));
            base=SurfaceFilm{};
        }
        if (resetAt>now) { resetAt=-1; base=SurfaceFilm{}; }
        if (carry.time>now && checkpoint[0]) return SurfaceFilm{};
        if (carry.time>now) { carry=SurfaceFilm{}; base=SurfaceFilm{}; }
        return integrate(active,selected,now,life);
    }
} surfaceTimeline;

struct ActorSurfaceFilm {
    const void *model=nullptr;
    int seen=-1,checked=-1;
    float wet=0.f,snow=0.f;
    bool exposed=false;
    vec3_t position{};
};
ActorSurfaceFilm actorFilms[128];
constexpr int actorFilmTimeout = 2500;

// Start at the model's hash and keep colliding models in different slots.
// A full cache reuses the least recently seen actor. Reads never evict one.
ActorSurfaceFilm *ActorFilmSlot(const void *model, int now, bool allowReplacement) {
    const unsigned first=WeatherHash((unsigned)((uintptr_t)model>>4))%ARRAY_LEN(actorFilms);
    ActorSurfaceFilm *oldest=nullptr;
    for (unsigned i=0;i<ARRAY_LEN(actorFilms);++i) {
        auto &entry=actorFilms[(first+i)%ARRAY_LEN(actorFilms)];
        if (entry.model==model) return &entry;
        if (!entry.model) {
            if (!oldest || (now>=oldest->seen && now-oldest->seen<=actorFilmTimeout))
                oldest=&entry;
            break;
        }
        if (!oldest || entry.seen<oldest->seen) oldest=&entry;
    }
    return allowReplacement ? oldest : nullptr;
}
#ifdef ST_WEATHER_WORLD_RECEIVERS
bool actorNeedsWetMaterial = false;
#endif

void CoatActor(const refEntity_t &e,int flags,vec3_t ambient,vec3_t direct,vec3_t lightDirection) {
    if (!e.ghoul2 || e.reType!=RT_MODEL || e.customShader ||
        (flags&(RDF_NOWORLDMODEL|RDF_SKYBOXPORTAL|RDF_AUTOMAP|RDF_HYPERSPACE)) ||
        (e.renderfx&(RF_FORCE_ENT_ALPHA|RF_DISTORTION|RF_DEPTHHACK|RF_NODEPTH|RF_SHADOW_ONLY)) ||
        (!weatherBenchmarkMap && !ST_WeatherFrame().source) || (!SurfaceSetting(WetActors) && !SurfaceSetting(SnowActors))) return;
    const auto &w=ST_WeatherFrame(); int now=weatherLastTime;
    if (now<0) return;
    auto &a=*ActorFilmSlot(e.ghoul2,now,true);
    if (a.model!=e.ghoul2 || now<a.seen || now-a.seen>actorFilmTimeout) {
        a=ActorSurfaceFilm{}; a.model=e.ghoul2; a.seen=now;
    }
    const float dt=(now-a.seen)*.001f; a.seen=now;
    if (a.checked<0 || now-a.checked>=180 || DistanceSquared(e.origin,a.position)>18.f*18.f) {
        vec3_t point; VectorCopy(e.origin,point); point[2]+=12.f;
        a.exposed=WeatherSkyAt(point); a.checked=now; VectorCopy(e.origin,a.position);
    }
    float strength=w.source==stwx::Map ? 1.f : w.intensity*.01f;
    // Ground retention and model recovery are distinct. A coat or helmet
    // dries and sheds snow under cover even when the outdoor pack is permanent.
    const float drying=weatherBenchmarkMap ? std::max(15,w.drying) : w.drying;
    const float thaw=weatherBenchmarkMap ? std::max(35,w.melt) : w.melt;
    a.wet=stcloud::saturate(a.wet+dt*(weatherLastRain && a.exposed ? strength*.20f : -.0011f*drying));
    a.snow=stcloud::saturate(a.snow+dt*(weatherLastSnow && a.exposed ? strength*.0013f*w.accumulation : -.0009f*thaw));
    float wet=SurfaceSetting(WetActors) ? a.wet*.01f*SurfaceSetting(WetStrength) : 0.f;
#ifdef ST_WEATHER_WORLD_RECEIVERS
    // The next main view can prepare materials before any draw sorting, also
    // when the user enables a retained coat after walking indoors.
    if (weatherBenchmarkMap && wet >= 1.f / 32.f) actorNeedsWetMaterial = true;
#endif
    float snow=SurfaceSetting(SnowActors) ? a.snow : 0.f;
    if (wet==0.f && snow==0.f) return;
    float base=VectorLength(direct);
    for (int c=0;c<3;++c) {
        ambient[c]*=1.f-.29f*wet;
        direct[c]*=1.f+.18f*wet;
        direct[c]+=snow*(47.f+7.f*c);
    }
    if (snow>0.f) {
        // The existing model shader evaluates this light against the skinned
        // normals. Upper-facing cloth, helmets and shoulders receive the snow tint.
        VectorScale(lightDirection,std::max(1.f,base),lightDirection);
        lightDirection[2]+=snow*102.f;
        VectorNormalize(lightDirection);
    }
}

#ifdef ST_WEATHER_WORLD_RECEIVERS
#include "st_actor_weather.inc"
#endif

enum SurfaceMat { WetMat, PuddleMat, IceMat, ShadowMat, FootMat, RunoffMat, CloudMat, NumMats };
qhandle_t surfaceMaterials[NumMats];
qhandle_t weatherWallFilm;
const char *const surfaceNames[NumMats]={"st/weather/wetpatch","st/weather/puddle","st/weather/snowbed",
    "st/weather/cloudshade","st/weather/footprint","st/weather/runoff","st/weather/cloudsky"};
const char *SurfaceShader(const char *name) {
#ifdef ST_WEATHER_WORLD_RECEIVERS
    if (const char *film = FilmShaderText(name)) return film;
#endif
    if (!Q_stricmp(name,"st/weather/windbed"))
        return "{\ncull none\npolygonOffset\nsort 4.05\n{\nmap gfx/stweather/windbed\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/wallfilm"))
        return "{\ncull none\npolygonOffset\nsort 4.02\n{\nmap gfx/stweather/wallfilm\ntcMod scroll 0 .32\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/pressureprint"))
        return "{\ncull none\npolygonOffset\nsort 4.1\n{\nclampmap gfx/stweather/pressureprint\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    static const char *const shaders[NumMats]={
        "{\ncull none\npolygonOffset\nsort 4.01\n{\nmap $whiteimage\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\npolygonOffset\nsort 4.04\n{\nclampmap gfx/stweather/puddle\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\npolygonOffset\nsort 4.05\n{\nmap gfx/stweather/snowbed\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\npolygonOffset\nsort 4.08\n{\nmap $whiteimage\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\npolygonOffset\nsort 4.1\n{\nclampmap gfx/stweather/footprint\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\npolygonOffset\nsort 4.07\n{\nclampmap gfx/stweather/runoff\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}",
        "{\ncull none\nsort 2.25\n{\nmap $whiteimage\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}"
    };
    for (int i=0;i<NumMats;++i) if (!Q_stricmp(name,surfaceNames[i])) return shaders[i];
    return nullptr;
}
void LoadSurfaceMaterials() {
#ifdef ST_WEATHER_WORLD_RECEIVERS
    filmShadersLoaded = false;
    actorNeedsWetMaterial = false;
    memset(filmShaders, 0, sizeof(filmShaders));
#endif
    for (int i=0;i<NumMats;++i) surfaceMaterials[i]=RE_RegisterShader(surfaceNames[i]);
    if (weatherBenchmarkMap) {
        surfaceMaterials[FootMat]=RE_RegisterShader("st/weather/pressureprint");
        surfaceMaterials[IceMat]=RE_RegisterShader("st/weather/windbed");
        weatherWallFilm=RE_RegisterShader("st/weather/wallfilm");
    }
}

STCloudField CloudForView(const refdef_t &view,bool exposed) {
    STCloudField f{};
    const auto &w=ST_WeatherFrame();
    if (!w.source || !exposed || !weatherMapHasSky || !SurfaceSetting(Clouds)) return f;
    f.active=true; f.replaceSky=SurfaceSetting(ReplaceSky)!=0.f; f.shadows=SurfaceSetting(CloudShadows)!=0.f;
    f.scattering=SurfaceSetting(Scatter)!=0.f; f.volume=SurfaceSetting(CloudVolume)!=0.f && w.budget>=.35f;
    f.detail=(int)Com_Clamp(0.f,3.f,SurfaceSetting(CloudQuality)*w.budget+.49f);
    float weatherCover=w.source==stwx::Map ? 1.f : w.state==stwx::Clear ? .16f :
        w.state==stwx::PartlyCloudy ? .80f : w.state==stwx::Overcast || w.state==stwx::Thunderstorm ? 1.7f : 1.20f;
    f.cover=stcloud::saturate(.01f*w.cloud*weatherCover); f.density=.01f*SurfaceSetting(CloudDensity); f.seed=(unsigned)w.seed;
    f.storm=w.state==5 || w.state==7 || w.state>=8;
    if (w.source==1 && (R_MapRainMode() || R_MapHasSnow())) f.cover=std::max(.7f,f.cover);
    f.fog=stcloud::saturate(.01f*stFogDensity->value+(w.state==3 ? .55f : 0.f));
    float angle=w.windDegrees*.01745329252f;
    float travel=(float)((double)ST_WeatherAnimationTime()*.001*(2.f+.28f*w.wind)*.02f*SurfaceSetting(CloudSpeed));
    f.drift[0]=std::cos(angle)*travel; f.drift[1]=std::sin(angle)*travel;
    const auto &sun=tr.refdef.stDaylight;
    const float *dir=sun.active ? sun.direction : tr.sunDirection;
    VectorCopy(dir,f.sun);
    if (VectorNormalize(f.sun)<.01f) { VectorSet(f.sun,.3f,.4f,.866f); }
    for (int i=0;i<3;++i) f.light[i]=sun.active ? sun.sky[i] : 1.f;
    return f;
}

constexpr int SurfaceGrid=15, SurfaceStep=64, MaxSurfaceVerts=112, MaxSurfacePieces=28;
struct SurfacePatch {
    int x=0,y=0,layer=0;
    bool valid=false, exposed=false, checkedRunoff=false;
    int material=0, count=0, numVerts=0;
    unsigned seed=0;
    vec3_t center{},normal{}, runoffPoint{},runoffNormal{};
    float runoffLength=0.f;
    vec3_t points[MaxSurfaceVerts]{}, light[MaxSurfaceVerts]{};
    markFragment_t pieces[MaxSurfacePieces]{};
};
SurfacePatch surfacePatches[SurfaceGrid][SurfaceGrid];
int surfaceBuildCursor;

void BasisOnSurface(const vec3_t normal, float yaw, vec3_t forward, vec3_t side) {
    VectorSet(forward,std::cos(yaw),std::sin(yaw),0.f);
    VectorMA(forward,-DotProduct(forward,normal),normal,forward);
    if (VectorNormalize(forward)<.001f) PerpendicularVector(forward,normal);
    CrossProduct(normal,forward,side); VectorNormalize(side);
}
int ClipSurface(const vec3_t center,const vec3_t across,const vec3_t ahead,const vec3_t normal,
                int maxVerts, vec3_t *points, int maxPieces, markFragment_t *pieces, bool requireExposure) {
    vec3_t corners[4],projection,order;
    CrossProduct(across,ahead,order);
    const float sign=DotProduct(order,normal)>0 ? -1.f : 1.f;
    for (int i=0;i<4;++i) {
        VectorMA(center,(i==0 || i==3) ? 1.f : -1.f,across,corners[i]);
        VectorMA(corners[i],i<2 ? sign : -sign,ahead,corners[i]);
        VectorMA(corners[i],1.f,normal,corners[i]);
    }
    VectorScale(normal,-3.f,projection);
    const int found=R_MarkFragments(4,corners,projection,maxVerts,points[0],maxPieces,pieces);
    int kept=0;
    for (int i=0;i<found;++i) {
        auto p=pieces[i];
        if (p.numPoints<3 || p.numPoints>32 || p.firstPoint<0 || p.numPoints>maxVerts-p.firstPoint) continue;
        bool visible=true;
        for (int j=0;j<p.numPoints;++j) {
            vec3_t delta,check; VectorSubtract(points[p.firstPoint+j],center,delta);
            if (std::fabs(DotProduct(delta,normal))>1.8f) { visible=false; break; }
            if (requireExposure) {
                // Nudge boundary vertices into their own face before tracing.
                VectorMA(points[p.firstPoint+j],-.012f,delta,check); VectorMA(check,1.4f,normal,check);
                if (!WeatherStaticSkyAt(check,nullptr)) { visible=false; break; }
            }
        }
        if (visible) pieces[kept++]=p;
    }
    return kept;
}

void ProbeRunoff(SurfacePatch &p) {
    if (p.normal[2]<.55f) return;
    // A drip needs both a higher exposed face and an adjoining vertical wall.
    const vec3_t zero={};
    for (int i=0;i<4;++i) {
        vec3_t inside,outside,end; VectorCopy(p.center,inside); inside[2]-=3.f;
        VectorCopy(inside,outside); outside[i&1]+=(i&2 ? -1.f : 1.f)*43.f;
        trace_t face;
        ri.CM_BoxTrace(&face,outside,inside,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
        if (face.startsolid || face.allsolid || face.fraction>=1.f || std::fabs(face.plane.normal[2])>.22f ||
            (face.surfaceFlags&(SURF_SKY|SURF_NOMARKS|SURF_NODRAW))) continue;
        VectorMA(face.endpos,.7f,face.plane.normal,outside);
        vec3_t lip; VectorCopy(outside,lip); lip[2]+=5.f;
        if (!WeatherStaticSkyAt(lip,nullptr)) continue;
        VectorCopy(outside,end); end[2]-=80.f;
        trace_t floor; ri.CM_BoxTrace(&floor,outside,end,zero,zero,0,WeatherCoverMask,0);
        if (floor.startsolid || floor.fraction<.09f) continue;
        VectorCopy(outside,p.runoffPoint); VectorCopy(face.plane.normal,p.runoffNormal);
        p.runoffLength=std::min(64.f,78.f*floor.fraction); return;
    }
}
void BuildPatch(SurfacePatch &p,int x,int y,int layer,bool runoff) {
    p.valid=true; p.exposed=false; p.count=p.numVerts=0; p.runoffLength=0.f; p.checkedRunoff=runoff;
    p.x=x; p.y=y; p.layer=layer;
    p.seed=WeatherHash((unsigned)x*73856093u ^ (unsigned)y*19349663u);
    vec3_t point={(x+.5f)*SurfaceStep,(y+.5f)*SurfaceStep,(layer+.5f)*128.f};
    WeatherColumn column{};
    // Search several vertical intervals. This also locates a roof above the
    // viewer or a stair below it, without treating an interior ceiling as sky.
    for (float dz : {0.f,104.f,-96.f,244.f}) {
        point[2]=(layer+.5f)*128.f+dz;
        if (WeatherStaticSkyAt(point,&column) && column.ground && !(column.contents&CONTENTS_WATER)) {
            p.exposed=true; break;
        }
    }
    if (!p.exposed) return;
    p.material=column.surfaceFlags & MATERIAL_MASK;
    VectorSet(p.center,point[0],point[1],column.bottom);
    VectorCopy(column.normal,p.normal);
    vec3_t across={(float)SurfaceStep*.5f,0.f,0.f},ahead={0.f,(float)SurfaceStep*.5f,0.f};
    across[2]=-across[0]*p.normal[0]/p.normal[2]; ahead[2]=-ahead[1]*p.normal[1]/p.normal[2];
    p.count=ClipSurface(p.center,across,ahead,p.normal,MaxSurfaceVerts,p.points,MaxSurfacePieces,p.pieces,true);
    for (int k=0;k<p.count;++k) p.numVerts=std::max(p.numVerts,p.pieces[k].firstPoint+p.pieces[k].numPoints);
    for (int i=0;i<p.numVerts;++i) {
        vec3_t ambient,direct,dir; VectorMA(p.points[i],3.f,p.normal,point);
        if (R_LightForPoint(point,ambient,direct,dir)) {
            const float ndl=std::max(0.f,DotProduct(p.normal,dir));
            for(int c=0;c<3;++c) p.light[i][c]=Com_Clamp(.10f,1.35f,(ambient[c]+direct[c]*ndl)/180.f);
        } else VectorSet(p.light[i],.55f,.59f,.62f);
    }
    if (runoff) ProbeRunoff(p);
}

float MaterialRetention(int m) {
    switch(m) {
    case MATERIAL_DIRT: case MATERIAL_SAND: case MATERIAL_GRAVEL: case MATERIAL_CARPET:
    case MATERIAL_SHORTGRASS: case MATERIAL_LONGGRASS: return .30f;
    case MATERIAL_SOLIDWOOD: case MATERIAL_HOLLOWWOOD: case MATERIAL_ROCK: return .66f;
    case MATERIAL_GLASS: case MATERIAL_ICE: case MATERIAL_TILES: case MATERIAL_MARBLE:
    case MATERIAL_SOLIDMETAL: case MATERIAL_HOLLOWMETAL: return 1.f;
    default: return .82f;
    }
}
bool PuddleAt(const SurfacePatch &p) {
    return p.normal[2]>.976f && WeatherUnit(p.seed+19)<.01f*SurfaceSetting(PuddleDensity)*MaterialRetention(p.material);
}
bool FootInPuddle(const vec3_t point,const vec3_t normal,int material) {
    if (!SurfaceSetting(Puddles) || surfaceFilm.puddle<.13f) return false;
    SurfacePatch p{};
    const int x=(int)std::floor(point[0]/SurfaceStep), y=(int)std::floor(point[1]/SurfaceStep);
    p.seed=WeatherHash((unsigned)x*73856093u ^ (unsigned)y*19349663u);
    VectorCopy(normal,p.normal); p.material=material;
    if (!PuddleAt(p)) return false;
    const float r=7.f+13.f*WeatherUnit(p.seed+33);
    const float u=(point[0]-(x+.5f)*SurfaceStep-(WeatherUnit(p.seed+29)-.5f)*16.f)/r;
    const float v=(point[1]-(y+.5f)*SurfaceStep-(WeatherUnit(p.seed+31)-.5f)*16.f)/(.725f*r);
    const float theta=std::atan2(v,u), edge=.72f+.11f*std::sin(3.f*theta+.6f)+.07f*std::cos(5.f*theta);
    return u*u+v*v<edge*edge;
}
float SurfaceDepth(const float *p, const vec3_t normal, const stwx::Frame &w) {
    float angle=w.windDegrees*.01745329252f;
    float cross=p[0]*std::sin(angle)-p[1]*std::cos(angle);
    float drift=1.f-.003f*w.wind*(.5f+.5f*std::sin(cross*.027f+.48f*std::sin(p[1]*.013f)));
    return surfaceFilm.snow*stcloud::smooth((normal[2]-.30f)/.62f)*drift;
}
// Shared edges use the same neighboring collision patches from either side.
// A dry or missing neighbor tapers the deposit into the exposed ground.
bool SurfaceInterior(const SurfacePatch &p,const vec3_t point) {
    for (int i=0;i<4;++i) {
        const int x=(int)std::floor((point[0]+((i&1)?1.f:-1.f))/SurfaceStep);
        const int y=(int)std::floor((point[1]+((i&2)?1.f:-1.f))/SurfaceStep);
        const auto &neighbor=surfacePatches[(x%SurfaceGrid+SurfaceGrid)%SurfaceGrid][(y%SurfaceGrid+SurfaceGrid)%SurfaceGrid];
        if (!neighbor.valid || !neighbor.count || neighbor.x!=x || neighbor.y!=y || neighbor.layer!=p.layer) return false;
        vec3_t delta; VectorSubtract(point,neighbor.center,delta);
        if (std::fabs(DotProduct(delta,neighbor.normal))>5.f) return false;
    }
    return true;
}
void DrawPatch(const SurfacePatch &p, const refdef_t &view, SurfaceMat mat,float alpha,float reach,int reflection) {
    if (!p.count || alpha<=.003f || !surfaceMaterials[mat]) return;
    const auto &w=ST_WeatherFrame();
    const auto &cloud=tr.refdef.stClouds;
    float retention=MaterialRetention(p.material);
    float radius=7.f+13.f*WeatherUnit(p.seed+33);
    float px=(WeatherUnit(p.seed+29)-.5f)*16.f, py=(WeatherUnit(p.seed+31)-.5f)*16.f;
    vec3_t reflected{};
    if ((mat==IceMat || mat==PuddleMat) && reflection>0) {
        // Only actual light sources enter the surface shading. A solid BSP wall
        // blocks their contribution, and a reflection never samples player images.
        int sampled=0;
        const vec3_t zero={};
        for (int j=0;j<tr.refdef.num_dlights && sampled<reflection;++j) {
            const auto &d=tr.refdef.dlights[j];
            float dist=Distance(d.origin,p.center);
            if (d.radius<1.f || dist>=d.radius || d.origin[2]<p.center[2]+1.f) continue;
            vec3_t start; VectorMA(p.center,2.f,p.normal,start);
            trace_t hit; ri.CM_BoxTrace(&hit,start,d.origin,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
            if (hit.fraction<.999f || hit.startsolid) continue;
            float falloff=.30f*(1.f-dist/d.radius); ++sampled;
            for(int c=0;c<3;++c) reflected[c]+=falloff*d.color[c];
        }
    }
    for (int k=0;k<p.count && WeatherPolyRoom();++k) {
        const auto &piece=p.pieces[k]; polyVert_t verts[32],center{};
        float centerColor[4]={}; bool boundary=false;
        if (r_numpolyverts+piece.numPoints+64>=max_polyverts) return;
        for (int i=0;i<piece.numPoints;++i) {
            int index=piece.firstPoint+i; const float *q=p.points[index]; auto &v=verts[i];
            vec3_t lit; for(int c=0;c<3;++c) lit[c]=std::min(1.45f,p.light[index][c]+reflected[c]);
            const float fade=stcloud::smooth((reach-Distance(view.vieworg,q))/72.f);
            float dx=q[0]-p.center[0],dy=q[1]-p.center[1];
            float depth=SurfaceDepth(q,p.normal,w);
            float a=alpha*fade, height=.08f; vec3_t color;
            v.st[0]=.5f+dx/SurfaceStep; v.st[1]=.5f+dy/SurfaceStep;
            if (mat==IceMat) {
                height+=1.85f*depth; a*=stcloud::smooth(depth*2.1f);
                VectorSet(color,191.f*lit[0],210.f*lit[1],224.f*lit[2]);
                v.st[0]=q[0]/76.f; v.st[1]=q[1]/76.f;
            } else if (mat==PuddleMat) {
                v.st[0]=.5f+(dx-px)/(2.f*radius); v.st[1]=.5f+(dy-py)/(1.45f*radius);
                vec3_t ray,refl; VectorSubtract(view.vieworg,q,ray); VectorNormalize(ray);
                float ndv=stcloud::saturate(DotProduct(ray,p.normal));
                VectorScale(ray,-1.f,refl); VectorMA(refl,2.f*ndv,p.normal,refl);
                float f=reflection ? .13f+.6f*std::pow(1.f-ndv,5.f) : 0.f;
                auto sky=reflection>=2 ? stcloud::sample(cloud,q,refl) : stcloud::Sample{};
                for (int c=0;c<3;++c) color[c]=(1.f-f)*(18.f+7.f*c)*lit[c]+f*stcloud::mix(104.f+18.f*c,255.f*sky.rgb[c],sky.alpha);
            } else if (mat==ShadowMat) {
                a*=stcloud::shadow(cloud,q); VectorSet(color,12,17,23);
                height+=1.86f*depth*(SurfaceSetting(SnowCover)!=0.f);
            } else {
                a*=.70f+.30f*retention; VectorSet(color,12*lit[0],18*lit[1],24*lit[2]);
            }
            VectorMA(q,height,p.normal,v.xyz);
            for(int c=0;c<3;++c) v.modulate[c]=(byte)Com_Clamp(0.f,255.f,color[c]);
            v.modulate[3]=(byte)(255.f*stcloud::saturate(a));
            VectorAdd(center.xyz,v.xyz,center.xyz);
            for(int c=0;c<2;++c) center.st[c]+=v.st[c];
            for(int c=0;c<4;++c) centerColor[c]+=v.modulate[c];
            if (!SurfaceInterior(p,q)) { v.modulate[3]=0; boundary=true; }
        }
        if (!boundary) {
            RE_AddPolyToScene(surfaceMaterials[mat],piece.numPoints,verts,1);
        } else {
            const int n=piece.numPoints;
            if (r_numpolyverts+3*n+64>=max_polyverts || r_numpolys+n+16>=max_polys) return;
            const float inv=1.f/n;
            VectorScale(center.xyz,inv,center.xyz);
            for(int c=0;c<2;++c) center.st[c]*=inv;
            for(int c=0;c<4;++c) center.modulate[c]=(byte)(centerColor[c]*inv);
            polyVert_t triangles[3*32];
            for(int i=0;i<n;++i) { triangles[3*i]=center; triangles[3*i+1]=verts[i]; triangles[3*i+2]=verts[(i+1)%n]; }
            RE_AddPolyToScene(surfaceMaterials[mat],3,triangles,n);
        }
    }
}
void DrawRunoff(const SurfacePatch &p,const refdef_t &view,float strength,float fade) {
    if (p.runoffLength<=0.f || strength<=.01f) return;
    vec3_t center, up={0,0,p.runoffLength*.46f},side={-p.runoffNormal[1],p.runoffNormal[0],0};
    VectorCopy(p.runoffPoint,center); center[2]-=up[2];
    VectorScale(side,2.7f,side);
    float phase=std::fmod(view.time*.00059f+WeatherUnit(p.seed+21),1.f);
    WeatherQuad(surfaceMaterials[RunoffMat],center,side,up,125,159,172,(byte)(135.f*strength*fade*(.55f+.45f*phase)));
    VectorMA(p.runoffPoint,1.2f,p.runoffNormal,center); center[2]-=phase*phase*p.runoffLength;
    const vec3_t vertical={0,0,1}; RainStreak(view,center,vertical,.65f+phase,.38f,(byte)(185.f*strength*fade));
}

#ifdef ST_WEATHER_WORLD_RECEIVERS
#include "st_world_receivers.inc"
#endif

void DrawSurfaceWeather(const refdef_t &view,int rain,bool snow) {
    const auto &w=ST_WeatherFrame(); bool shower=rain!=0;
    static SurfaceTimeline draftTimeline;
    static SurfaceFilm beforeDraft;
    static bool wasDraft;
    const bool draft=stWeatherControl::draftSettings && *stWeatherControl::draftSettings->string;
    if (draft && !wasDraft) {
        draftTimeline=surfaceTimeline;
        beforeDraft=surfaceFilm;
    } else if (!draft && wasDraft) surfaceFilm=beforeDraft.time<=view.time?beforeDraft:SurfaceFilm{};
    wasDraft=draft;
    SurfaceTimeline &timeline=draft?draftTimeline:surfaceTimeline;
    float intensity = w.source==1 ? (rain==LightRain ? .48f : 1.f) : .01f*w.intensity;
    const bool local=w.source==stwx::Client && *stWeatherControl::displayedWire;
    if (w.source>=stwx::Server || local) {
        const auto &policy=local ? stWeatherControl::displayed : stWeatherControl::remote;
        const char *wire=local ? stWeatherControl::displayedWire : stWeatherControl::remoteText;
        const char *checkpoint=weatherBenchmarkMap && w.source==stwx::Server && !draft
            ? stWeatherControl::hostGround->string : "";
        surfaceFilm=timeline.sample(policy,wire,w.source,w.time,checkpoint);
        surfaceFilm.time=view.time;
    } else {
        timeline.source=-1;
        surfaceFilm.advance(view.time,shower && w.source,snow && w.source,intensity,w,SurfaceSetting(PuddleLife),weatherBenchmarkMap);
    }
    if (!w.source) return;
    const float wet=surfaceFilm.wet*.01f*SurfaceSetting(WetStrength);
#ifdef ST_WEATHER_WORLD_RECEIVERS
    const bool worldFilm=stReceivers::available;
#else
    const bool worldFilm=false;
#endif
    const bool damp=!worldFilm && SurfaceSetting(WetSurfaces) && wet>.005f;
    const bool pool=SurfaceSetting(Puddles) && surfaceFilm.puddle>.005f;
    const bool ice=!worldFilm && SurfaceSetting(SnowCover) && surfaceFilm.snow>.003f;
    const bool runoff=SurfaceSetting(Runoff) && shower;
    const bool shade=tr.refdef.stClouds.active && tr.refdef.stClouds.shadows;
    if (!damp && !pool && !ice && !runoff && !shade) return;
    const int quality=(int)Com_Clamp(0.f,3.f,SurfaceSetting(SurfaceQuality)*w.budget+.49f);
    const int radius=2+quality, n=radius*2+1, cells=n*n;
    int builds=2+quality*2;
    int cx=(int)std::floor(view.vieworg[0]/SurfaceStep), cy=(int)std::floor(view.vieworg[1]/SurfaceStep);
    int layer=(int)std::floor(view.vieworg[2]/128.f), refl=(int)(SurfaceSetting(Reflections)*w.budget+.49f);
    auto slot=[](int v) { return (v%SurfaceGrid+SurfaceGrid)%SurfaceGrid; };
    for (int i=0;i<cells && builds;++i) {
        int index=(surfaceBuildCursor+i)%cells, x=cx+index%n-radius,y=cy+index/n-radius;
        auto &p=surfacePatches[slot(x)][slot(y)];
        if (p.valid && p.x==x && p.y==y && p.layer==layer) {
            if (runoff && !p.checkedRunoff && p.exposed) { ProbeRunoff(p); p.checkedRunoff=true; --builds; }
            continue;
        }
        BuildPatch(p,x,y,layer,runoff); --builds;
    }
    surfaceBuildCursor=(surfaceBuildCursor+1)%cells;
    for (int y=cy-radius;y<=cy+radius && WeatherPolyRoom();++y) {
        for (int x=cx-radius;x<=cx+radius && WeatherPolyRoom();++x) {
            const auto &p=surfacePatches[slot(x)][slot(y)];
            if (!p.valid || !p.exposed || p.x!=x || p.y!=y || p.layer!=layer) continue;
            vec3_t d,probe; VectorSubtract(p.center,view.vieworg,d);
            const float reach=(radius+.5f)*SurfaceStep;
            const float fade=stcloud::saturate((reach-VectorLength(d))/72.f);
            if (VectorLength(d)>reach+46.f || DotProduct(d,view.viewaxis[0])< -47.f) continue;
            VectorMA(p.center,1.5f,p.normal,probe); if (WeatherMoverAbove(probe)) continue;
            if (damp) DrawPatch(p,view,WetMat,.40f*wet,reach,refl);
            if (pool && PuddleAt(p)) {
                DrawPatch(p,view,PuddleMat,.90f*surfaceFilm.puddle,reach,refl);
                if (shower && SurfaceSetting(RainSplashes)) {
                    vec3_t pos,side,up;
                    VectorCopy(p.center,pos); pos[0]+=(WeatherUnit(p.seed+29)-.5f)*16.f; pos[1]+=(WeatherUnit(p.seed+31)-.5f)*16.f;
                    pos[2]+=.16f-((pos[0]-p.center[0])*p.normal[0]+(pos[1]-p.center[1])*p.normal[1])/p.normal[2];
                    float t=std::fmod(view.time*.0014f+WeatherUnit(p.seed+52),1.f);
                    BasisOnSurface(p.normal,0.f,side,up); VectorScale(side,1.f+5.f*t,side); VectorScale(up,1.f+5.f*t,up);
                    WeatherQuad(rippleMaterial,pos,side,up,167,192,201,(byte)(104.f*intensity*fade*(1.f-t)*surfaceFilm.puddle));
                }
            }
            if (ice) DrawPatch(p,view,IceMat,.94f,reach,refl);
            if (shade) DrawPatch(p,view,ShadowMat,.24f,reach,0);
            if (runoff) DrawRunoff(p,view,intensity,fade);
        }
    }
}
