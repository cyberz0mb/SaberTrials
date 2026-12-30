// Camera-attached drops use a small bounded screen grid. Simulate once per
// gameplay time step; mirrors, portraits and the cinematic camera never spawn them.
namespace stLens {
struct Drop { float x,y,size,age,life,fall; int type; };
struct Options {
    cvar_t *on,*react,*first,*third,*spectator,*moisture,*dirt,*glare,*bloom,*refraction,*life,*quality,*camera,*preset;
} static opt{};
static Drop drops[48];
static int last=-1, clockSeed=0;
static std::uint32_t randomState=1;
static vec3_t lastForward;
static float emission=0;
static qhandle_t bead,grain,crystal,refraction,halo;
static float randUnit() { randomState=1664525u*randomState+1013904223u; return (randomState>>8)*(1.f/16777216.f); }
static cvar_t *option(const char *name,const char *def,int max) {
    auto *v=ri.Cvar_Get(name,def,CVAR_ARCHIVE,"Local camera lens effect");
    ri.Cvar_CheckRange(v,0,max,qtrue); return v;
}
static void init() {
    opt.on=option("r_stLens","0",1); opt.react=option("r_stLensWeather","1",1);
    opt.first=option("r_stLensFirst","1",1); opt.third=option("r_stLensThird","1",1);
    opt.spectator=option("r_stLensSpectator","0",1); opt.moisture=option("r_stLensMoisture","55",100);
    opt.dirt=option("r_stLensDirt","35",100); opt.glare=option("r_stLensGlare","35",100);
    opt.bloom=option("r_stLensBloom","25",100); opt.refraction=option("r_stLensDistortion","20",100);
    opt.life=option("r_stLensPersistence","45",100); opt.quality=option("r_stLensQuality","2",3);
    opt.camera=ri.Cvar_Get("st_wxCamera","0",CVAR_TEMP|CVAR_ROM|CVAR_INTERNAL,"Current gameplay camera");
    opt.preset=ri.Cvar_Get("st_effectPreset","7",CVAR_ARCHIVE,"Visual effects preset");
}
static void clear() {
    for (auto &d:drops) d.life=0;
    emission=0; last=-1;
}
static void materials() {
    bead=RE_RegisterShader("st/weather/lensdrop"); grain=RE_RegisterShader("st/weather/lensdust");
    crystal=RE_RegisterShader("st/weather/snow"); halo=RE_RegisterShader("st/weather/lightscatter");
    refraction=RE_RegisterShader("st/weather/lensrefract");
}
static void mapLoaded() { clear(); materials(); }
static void warp(const refdef_t &fd,const Drop &d,const vec3_t pos,const vec3_t left,const vec3_t up,float strength,float aspect) {
    if (!refraction || strength<.005f || !WeatherPolyRoom()) return;
#ifndef ST_WEATHER_REND2
    if (!ri.Cvar_VariableIntegerValue("r_fbo")) return;
#endif
    // A radial fan bends the captured image outward. The rim fades back to the original pixels.
    const int count=8; polyVert_t verts[count+1]{};
    auto vertex=[&](polyVert_t &v,float x,float y,float bump,byte alpha) {
        VectorMA(pos,x,left,v.xyz); VectorMA(v.xyz,y,up,v.xyz);
#ifdef ST_WEATHER_REND2
        v.st[0]=.5f+.5f*x; v.st[1]=.5f-.5f*y;
#else
        v.st[0]=.5f-.5f*(d.x+x*d.size*aspect+bump*strength*.022f);
        v.st[1]=.5f-.5f*(d.y+y*d.size+bump*strength*.033f);
#endif
        v.modulate[0]=v.modulate[1]=v.modulate[2]=255;v.modulate[3]=alpha;
    };
    vertex(verts[0],0,0,1,byte(135*strength));
    for (int i=0;i<count;++i) {
        const float angle=i*6.2831853f/count;
        vertex(verts[1+i],std::cos(angle),std::sin(angle),0,0);
    }
    for (int i=0;i<count && WeatherPolyRoom();++i) {
        polyVert_t tri[3]={verts[0],verts[1+i],verts[1+(i+1)%count]};
        RE_AddPolyToScene(refraction,3,tri,1);
    }
}
}
static bool ST_LensEnabled() {
    using namespace stLens;
    if (!opt.on) init();
    const int camera=opt.camera->integer;
    return ST_EffectValue(opt.on)>0 && opt.preset->integer>1 && camera>0 && ST_WeatherFrame().budget>0.f &&
        ST_EffectValue(camera==1 ? opt.first : camera==2 ? opt.third : opt.spectator)>0;
}
static void ST_DrawLensDrops(const refdef_t &fd,const stLens::Drop *field,int count,float illumination);
static void ST_DrawWeatherLens(const refdef_t &fd,bool exposed) {
    using namespace stLens;
    if (!ST_LensEnabled()) { if (last>=0) clear(); return; }
    const auto &f=ST_WeatherFrame();
    if (last<0 || fd.time<last || fd.time-last>1000 || f.seed!=clockSeed) {
        clear(); randomState=std::uint32_t(f.seed)+71; clockSeed=f.seed; last=fd.time; VectorCopy(fd.viewaxis[0],lastForward);
    }
    const float dt=(fd.time-last)*.001f; last=fd.time;
    const float turn=1.f-Com_Clamp(-1.f,1.f,DotProduct(lastForward,fd.viewaxis[0]));
    VectorCopy(fd.viewaxis[0],lastForward);
    int type=f.state;
    float intensity=f.intensity*.01f;
    if (f.source==stwx::Map) {
        type=R_MapRainMode()?stwx::Rainfall:R_MapHasSnow()?stwx::Snowfall:stwx::Clear;
        intensity=.65f;
    }
    const bool wet=type==stwx::Rainfall || type==stwx::Thunderstorm;
    const bool snow=type==stwx::Snowfall || type==stwx::Blizzard;
    const bool dirt=type==stwx::Sandstorm || type==stwx::DustStorm;
    const bool mist=type==stwx::Fog;
    const float humidity=ST_EffectValue(opt.moisture)*.01f, dust=ST_EffectValue(opt.dirt)*.01f;
    const int cap=std::min(48,int((9+13*ST_EffectValue(opt.quality))*f.budget));
    if (exposed && ST_EffectValue(opt.react)>0 && (wet || snow || dirt || mist))
        emission=std::min(3.f,emission+dt*intensity*(dirt?dust:humidity)*(mist?1.5f:7.f)*f.budget);
    for (auto &d:drops) {
        if (d.life<=0 && emission>=1 && &d-drops<cap) {
            const float side=randUnit()*2.f-1.f;
            d.x=side; d.y=randUnit()*2.f-1.f;
            if (std::fabs(d.x)<.22f && std::fabs(d.y)<.18f) d.x+=(side<0?-.33f:.33f);
            d.type=dirt?2:snow?1:mist?3:0; d.size=.012f+randUnit()*.034f;
            d.age=0; d.life=(.6f+.055f*ST_EffectValue(opt.life))*(.55f+randUnit());
            d.fall=(dirt?.007f:snow?.025f:.055f)*(.5f+randUnit()); emission-=1;
        }
        if (d.life<=0) continue;
        d.age+=dt*(exposed?1.f:1.7f)+turn*.8f;
        if (d.age>=d.life || d.y< -1.05f) {d.life=0; continue;}
        d.y-=d.fall*dt*(1+d.age*.45f);
    }
    if (!bead) return;
    vec3_t ambient{},direct{},dir{},point; VectorCopy(fd.vieworg,point);
    float illumination=.25f;
    if (R_LightForPoint(point,ambient,direct,dir)) {
        const float peak=std::max(direct[0]+ambient[0],std::max(direct[1]+ambient[1],direct[2]+ambient[2]));
        illumination=Com_Clamp(.1f,1.f,peak/180.f);
    }
    ST_DrawLensDrops(fd,drops,48,illumination);
}
static void ST_DrawLensDrops(const refdef_t &fd,const stLens::Drop *field,int count,float illumination) {
    using namespace stLens;
    const float z=12.f,w=z*std::tan(fd.fov_x*.00872664626f),h=z*std::tan(fd.fov_y*.00872664626f);
    if (w<=0 || h<=0) return;
    for (int i=0;i<count;++i) {
        const auto &d=field[i];
        if (d.life<=0 || !WeatherPolyRoom()) continue;
        const float fade=std::min(1.f,d.age*6.f)*std::min(1.f,(d.life-d.age)*2.f);
        vec3_t pos,left,up;
        VectorMA(fd.vieworg,z,fd.viewaxis[0],pos);VectorMA(pos,w*d.x,fd.viewaxis[1],pos);
        VectorMA(pos,h*d.y,fd.viewaxis[2],pos);VectorScale(fd.viewaxis[1],h*d.size,left);
        VectorScale(fd.viewaxis[2],h*d.size*(d.type==0?1.22f:1.f),up);
        if (d.type==0) warp(fd,d,pos,left,up,fade*ST_EffectValue(opt.refraction)*.01f,h/w);
        const bool dirtDrop=d.type==2;
        const byte glow=byte(130+125*illumination);
        WeatherQuad(dirtDrop?grain:d.type==1?crystal:d.type==3?halo:bead,pos,left,up,
            dirtDrop?180:glow,dirtDrop?144:glow,dirtDrop?96:255,byte(fade*(d.type==3?28:86)));
        if (illumination>.4f && d.type!=2) {
            VectorMA(pos,.4f,left,pos);VectorMA(pos,.5f,up,pos);
            const float bloom=ST_EffectValue(opt.bloom)*.01f;
            VectorScale(left,.18f+bloom*.48f,left);VectorScale(up,.16f+bloom*.48f,up);
            WeatherQuad(halo,pos,left,up,225,237,255,byte(fade*illumination*ST_EffectValue(opt.glare)));
        }
    }
}
static void ST_DrawLensPreview(const refdef_t &fd) {
    using namespace stLens;
    const char *key=stWeatherControl::draftKey ? stWeatherControl::draftKey->string : "";
    if (std::strncmp(key,"r_stLens",8)) return;
    if (!opt.on) init();
    for (const auto *toggle : {opt.on,opt.react,opt.first,opt.third,opt.spectator})
        if (!Q_stricmp(key,toggle->name) && ST_EffectValue(toggle)<=0) return;
    if (!bead) materials();
    Drop example[18]{};
    const bool showDust=!std::strcmp(key,"r_stLensDirt");
    const float amount=ST_EffectValue(showDust?opt.dirt:opt.moisture)*.01f;
    const float lifetime=.6f+.055f*ST_EffectValue(opt.life);
    const int count=std::min(18,int((6+4*ST_EffectValue(opt.quality))*amount+.5f));
    for (int i=0;i<count;++i) {
        auto &d=example[i];
        const float phase=std::fmod(fd.time*.001f/lifetime+i*.381966f,1.f);
        d.x=std::fmod(.27f+i*.618034f,1.f)*1.84f-.92f;
        d.y=.9f-std::fmod(i*.41421f+phase*(showDust?.08f:.44f),1.f)*1.8f;
        d.size=.026f+.022f*std::fmod(i*.75488f,1.f);
        d.type=showDust?2:0; d.life=lifetime; d.age=phase*lifetime;
    }
    ST_DrawLensDrops(fd,example,count,.8f);
}
static const char *ST_LensShader(const char *name) {
    if (!Q_stricmp(name,"st/weather/lensdrop"))
        return "{\ncull none\nnopicmip\nsort 16.5\n{\nclampmap gfx/stweather/ring\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/lensdust"))
        return "{\ncull none\nnopicmip\nsort 16.5\n{\nclampmap gfx/stweather/mote\nblendFunc blend\nrgbGen vertex\nalphaGen vertex\n}\n}";
    if (!Q_stricmp(name,"st/weather/lensrefract"))
#ifdef ST_WEATHER_REND2
        return "{\ncull none\nrefractive\n{\nclampmap gfx/stweather/halo\nblendFunc blend\nalphaGen vertex\n}\n}";
#else
        return "{\ncull none\nsort 16.4\n{\nscreenMap $whiteimage\nblendFunc blend\nalphaGen vertex\n}\n}";
#endif
    return nullptr;
}
