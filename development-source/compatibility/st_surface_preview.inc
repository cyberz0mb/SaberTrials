// The Setup room has its own floor, camera and clock. Editing a control here
// cannot advance a real map's deposits, emit gameplay events, or send a feed.
void DrawSurfacePreview(const refdef_t &v) {
    if (!surfacePreviewKey || !surfacePreviewKey->string[0]) return;
    const char *key=surfacePreviewKey->string;
    bool weather=false;
    for (const auto &s:surfaceSettings) if (!Q_stricmp(s.name,key)) {
        if (s.type==1 && !surfacePreviewValue->integer) return;
        weather=true;
        break;
    }
    auto has=[&](const char *part) {
        std::string name(key);
        for (auto &ch:name) if(ch>='A' && ch<='Z') ch+=('a'-'A');
        return name.find(part)!=std::string::npos;
    };
    if (!weather && !has("st_rain") && !has("st_snow") && !has("st_weather") && !has("st_surfacedry")) return;
    int state=ri.Cvar_VariableIntegerValue("st_weatherType");
    if (has("weathertype")) state=(int)surfacePreviewValue->value;
    const bool snow=has("snow") || has("melt") || state==6 || state==7;
    const bool clouds=has("cloud") || has("scattering") || has("sky") || has("weathertype");
    const bool tracks=has("footprint") || has("surfacepersistence") || has("surfacedensity") || has("displacement");
    const bool runoff=has("runoff");
    const bool pool=has("puddle") || has("reflection");
    const bool damp=has("wet") || has("dry") || pool || runoff;
    float amount=stcloud::saturate(surfacePreviewValue->value*.01f);
    const float intensity=has("intensity") || has("weatherrain") ? amount : .78f;
    const float seconds=v.time*.001f;
    const float rate=has("rate") ? .2f+2.6f*amount : .9f;
    // A six-second fill/dry cycle makes persistence readable from one slider drag.
    const float phase=std::fmod(seconds*rate,6.f)/6.f;
    float fill=phase<.5f ? .12f+1.76f*phase : 1.f-(phase-.5f)*1.8f;
    if (has("maxdepth") || has("wetnessintensity")) fill=amount;
    LoadSurfaceMaterials();
    const auto drop=RE_RegisterShader("st/weather/rain"), flake=RE_RegisterShader("st/weather/snow");
    const auto ring=RE_RegisterShader("st/weather/ripple");
    vec3_t floor={22,0,.3f},across={0,49.f,0},along={62.f,0,0};
    if (damp || snow || tracks) {
        WeatherQuad(surfaceMaterials[snow ? IceMat : WetMat],floor,across,along,snow ? 193 : 18,snow ? 211 : 29,
                    snow ? 224 : 38,(byte)((snow ? 197.f : 95.f)*fill));
    }
    if (pool || damp) {
        for (int i=0;i<5;++i) {
            if (has("puddledensity") && WeatherUnit(i+83)>amount) continue;
            vec3_t p={4.f+45.f*WeatherUnit(10+i),-33.f+64.f*WeatherUnit(37+i),.5f};
            vec3_t a={0,4.f+11.f*fill,0},b={6.f+16.f*fill,0,0};
            WeatherQuad(surfaceMaterials[PuddleMat],p,a,b,86,119,135,(byte)(180.f*fill));
            float circle=std::fmod(seconds*1.4f+.27f*i,1.f);
            VectorScale(a,circle*.47f,a); VectorScale(b,circle*.42f,b);
            WeatherQuad(ring,p,a,b,191,217,229,(byte)(100.f*(1.f-circle)));
        }
    }
    if (tracks) for (int i=0;i<7;++i) {
        float age=std::fmod(seconds+7.f-.65f*i,5.f);
        if (age>3.6f || (has("density") && WeatherUnit(i+74)>amount)) continue;
        vec3_t p={-20.f+9.f*i,(i&1 ? 3.6f : -3.6f),.76f},a={0,(i&1 ? -2.4f : 2.4f),0},b={5.3f,0,0};
        WeatherQuad(surfaceMaterials[FootMat],p,a,b,43,58,65,(byte)(180.f*(1.f-age/3.6f)));
    }
    if (runoff) for (int i=0;i<4;++i) {
        vec3_t p={35,-26.f+13*i,19},a={0,2.5f,0},b={0,0,18.f};
        WeatherQuad(surfaceMaterials[RunoffMat],p,a,b,144,171,190,(byte)(128+55*std::sin(seconds+i)));
    }
    if (snow || damp || has("rain") || has("wind") || has("weathertype")) {
        for(int i=0;i<82 && WeatherPolyRoom();++i) {
            if(WeatherUnit(i+17)>intensity) continue;
            float z=std::fmod(1.f+WeatherUnit(131+i)-std::fmod(seconds*(snow?.16f:1.35f),1.f),1.f)*100.f;
            vec3_t p={-14.f+120.f*WeatherUnit(i+91),-63.f+124.f*WeatherUnit(i+248),z+.7f};
            vec3_t a,b; VectorScale(v.viewaxis[1],snow?.82f:.35f,a); VectorSet(b,0,0,snow?.87f:3.1f);
            float wind=has("wind") ? amount : .4f; p[1]+=wind*z*.13f; b[1]+=wind*.4f;
            WeatherQuad(snow?flake:drop,p,a,b,201,219,235,(byte)(snow?181:137));
        }
    }
    if (clouds) {
        STCloudField f{}; f.active=true; f.replaceSky=has("sky"); f.scattering=true; f.seed=17;
        f.volume=SurfaceSetting(CloudVolume)!=0.f || has("volume"); f.detail=(int)SurfaceSetting(CloudQuality);
        f.cover=has("cover") ? amount : .86f; f.density=has("density") ? amount : .85f;
        f.drift[0]=seconds*(has("speed") ? amount*45.f : 28.f);
        VectorSet(f.sun,.35f,.42f,.84f); VectorSet(f.light,1.f,1.f,1.f);
        if (!surfaceMaterials[CloudMat]) return;
        const int cols=16, rows=6;
        for (int y=0;y<rows && WeatherPolyRoom();++y) for(int x=0;x<cols && WeatherPolyRoom();++x) {
            polyVert_t verts[4]{};
            for (int k=0;k<4;++k) {
                float a=(x+(k==1 || k==2))*(2.f/cols)-1.f, b=(y+(k>=2))*(.44f/rows)+.025f;
                vec3_t ray; VectorMA(v.viewaxis[0],a,v.viewaxis[1],ray); VectorMA(ray,b,v.viewaxis[2],ray); VectorNormalize(ray);
                auto sample=stcloud::sample(f,v.vieworg,ray); VectorMA(v.vieworg,510.f,ray,verts[k].xyz);
                for(int c=0;c<3;++c) verts[k].modulate[c]=(byte)(255.f*sample.rgb[c]);
                verts[k].modulate[3]=(byte)(255.f*sample.alpha);
            }
            RE_AddPolyToScene(surfaceMaterials[CloudMat],4,verts,1);
        }
    }
}
