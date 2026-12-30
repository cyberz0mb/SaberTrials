// Shared world-space fog. Each slab integrates the optical depth of its slice.
// Depth testing against the world and characters leaves a short clear foreground.
// This path also works without post-processing and with multisampled depth/HDR.
#include "st_setup_preview_scene.h"
struct FogLamp { vec3_t origin, color; float radius; };
std::vector<FogLamp> fogLamps;
bool fogLampsLoaded;
qhandle_t fogMaterial, fogLightMaterial, fogCoreMaterial;

float FogExtinction(float density) {
    return density*(.00030f + .00720f*density);
}

void FogLightingColor(const refdef_t &view, vec3_t result) {
    vec3_t point, ambient, directed, dir;
    VectorCopy(view.vieworg,point);
    VectorSet(result,54,68,76);
    if (view.rdflags & RDF_ST_SETUP_PREVIEW) { VectorSet(result,76,87,95); return; }
    if (R_LightForPoint(point,ambient,directed,dir))
        for (int i=0;i<3;++i)
            result[i] += Com_Clamp(0.f,48.f,.21f*ambient[i]+.11f*directed[i]);
    const auto &w=ST_WeatherFrame();
    if (weatherBenchmarkMap && w.source>=stwx::Client && w.intensity>0 &&
        (w.state==stwx::Sandstorm || w.state==stwx::DustStorm || w.state==stwx::Blizzard) &&
        WeatherSkyAt(view.vieworg)) {
        const vec3_t sand={179,145,97}, dust={155,143,119}, ice={179,194,205};
        const float *air=w.state==stwx::Sandstorm ? sand : w.state==stwx::DustStorm ? dust : ice;
        const float amount=.0075f*w.intensity;
        for (int i=0;i<3;++i) result[i]+=amount*(air[i]-result[i]);
    }
}

void FogLayers(const refdef_t &view, float sigma, int detail) {
    const float horizontal = std::tan(Com_Clamp(1.f,175.f,view.fov_x)*.00872664626f)*1.012f;
    const float vertical = std::tan(Com_Clamp(1.f,175.f,view.fov_y)*.00872664626f)*1.012f;
    const int count = Q_min(20+detail*6,Q_min(max_polys-r_numpolys-16,(max_polyverts-r_numpolyverts-64)/4));
    if (count < 1) return;
    const float farClip = Q_min(5600.f,4.2f/sigma);
    vec3_t tint;
    FogLightingColor(view,tint);
    // Open sky lights the mist from above. Anchor the gradient to world up so
    // turning, looking down a staircase or rolling the camera never rotates it.
    float cornerLight[4];
    const float inverseRayLength=1.f/std::sqrt(1.f+horizontal*horizontal+vertical*vertical);
    for (int i=0;i<4;++i) {
        const float side=(i==0 || i==3)?horizontal:-horizontal;
        const float up=(i<2)?vertical:-vertical;
        cornerLight[i]=1.f+.26f*(view.viewaxis[0][2]+side*view.viewaxis[1][2]+up*view.viewaxis[2][2])*inverseRayLength;
    }
    // Quantize cumulative transmission, not each layer's opacity. A very low
    // slider value still produces the requested haze without rounding every layer away.
    float transmission = 1.f;
    for (int i=0;i<count;++i) {
        const float a = (float)i / count, b = (float)(i+1) / count;
        const float nearZ = farClip*a*(.35f+.65f*a), farZ = farClip*b*(.35f+.65f*b);
        const float target = std::exp(-sigma*farZ);
        const int alpha = (int)(255.f*Com_Clamp(0.f,1.f,1.f-target/transmission)+.5f);
        if (!alpha) continue;
        transmission *= 1.f-alpha/255.f;
        const float z = 7.f+.5f*(nearZ+farZ);
        vec3_t pos,left,up;
        VectorMA(view.vieworg,z,view.viewaxis[0],pos);
        VectorScale(view.viewaxis[1],horizontal*z,left);
        VectorScale(view.viewaxis[2],vertical*z,up);
        WeatherQuad(fogMaterial,pos,left,up,(byte)tint[0],(byte)tint[1],(byte)tint[2],(byte)alpha,cornerLight);
    }
}

bool FogLightVisible(const refdef_t &view, const vec3_t point) {
    if (view.rdflags & RDF_ST_SETUP_PREVIEW) return true;
    const vec3_t zero={};
    trace_t hit;
    ri.CM_BoxTrace(&hit,view.vieworg,point,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
    return !hit.startsolid && !hit.allsolid && hit.fraction >= .9999f;
}

void FogHalo(const refdef_t &view, const vec3_t point, const vec3_t color, float radius, float strength) {
    vec3_t left,up;
    const float brightest = Q_max(color[0],Q_max(color[1],color[2]));
    if (brightest < .002f || strength < 1.f) return;
    VectorScale(view.viewaxis[1],radius,left);
    VectorScale(view.viewaxis[2],radius,up);
    WeatherQuad(fogLightMaterial,point,left,up,
                (byte)(255.f*Com_Clamp(0.f,1.f,color[0]/brightest)),
                (byte)(255.f*Com_Clamp(0.f,1.f,color[1]/brightest)),
                (byte)(255.f*Com_Clamp(0.f,1.f,color[2]/brightest)),(byte)Com_Clamp(0.f,225.f,strength));
}

float FogSourceContribution(const refdef_t &view,const vec3_t point,float sigma,float radius,float horizontal,float vertical) {
    vec3_t delta;
    VectorSubtract(point,view.vieworg,delta);
    const float forward = DotProduct(delta,view.viewaxis[0]);
    if (forward <= 4.f) return 0.f;
    const float side = std::fabs(DotProduct(delta,view.viewaxis[1]))-radius;
    const float up = std::fabs(DotProduct(delta,view.viewaxis[2]))-radius;
    if (side > forward*horizontal || up > forward*vertical) return 0.f;
    const float distance = VectorLength(delta);
    return (1.f-std::exp(-sigma*radius*3.f))*std::exp(-sigma*distance*.80f);
}

// Ordinary saber cores blend without writing depth. The mist over the wall
// behind them would dim even a nearby core. Restore the missing emission using
// the air distance to the blade and to the first opaque surface on that ray.
void FogBladeCore(const refdef_t &view,const WeatherBlade &blade,const vec3_t mid,const vec3_t axis,float sigma) {
    const refEntity_t *line=nullptr;
    byte core[3];
    for (int i=blade.entityIndex+1;i<Q_min(blade.entityIndex+5,tr.refdef.num_entities);++i) {
        const auto &ent=tr.refdef.entities[i].e;
        if (ent.reType==RT_LINE && DistanceSquared(ent.origin,blade.tip)<9.f &&
            DistanceSquared(ent.oldorigin,blade.base)<9.f && R_WeatherCoreTint(ent,core)) { line=&ent; break; }
    }
    if (!line) return;
    vec3_t ray,farPoint,left,up;
    VectorSubtract(mid,view.vieworg,ray);
    const float distance=VectorNormalize(ray);
    if (distance < 1.f || std::exp(-sigma*distance)<.035f) return;
    const vec3_t zero={};
    const float background=Q_min(5600.f,4.2f/sigma);
    if (distance>=background) return;
    VectorMA(view.vieworg,background,ray,farPoint);
    trace_t hit;
    ri.CM_BoxTrace(&hit,view.vieworg,farPoint,zero,zero,0,CONTENTS_SOLID|CONTENTS_TERRAIN,0);
    if(hit.startsolid || hit.allsolid) return;
    const float emission=std::exp(-sigma*distance)-std::exp(-sigma*hit.fraction*background);
    if (emission<.012f) return;
    const float width=Com_Clamp(.65f,2.5f,line->radius*1.4f);
    CrossProduct(ray,axis,left);
    const float facing=VectorNormalize(left);
    if (facing<.001f) VectorCopy(view.viewaxis[1],left);
    VectorScale(left,width,left);
    VectorScale(axis,.5f*blade.length,up);
    if(facing*blade.length<width*2.f) VectorMA(up,width,view.viewaxis[2],up);
    WeatherQuad(fogCoreMaterial,mid,left,up,core[0],core[1],core[2],(byte)(.88f*line->shaderRGBA[3]*emission));
}

void DrawFogLights(const refdef_t &view,float sigma,int detail) {
    const float horizontal=std::tan(view.fov_x*.00872664626f);
    const float vertical=std::tan(view.fov_y*.00872664626f);
    const bool mapLights = !(view.rdflags & RDF_ST_SETUP_PREVIEW);
    if (mapLights && !fogLampsLoaded) {
        for (int i=0;i<tr.world->numsurfaces;++i) {
            FogLamp lamp{};
            if (R_WeatherLampAt(i,lamp.origin,lamp.color,lamp.radius)) fogLamps.push_back(lamp);
        }
        fogLampsLoaded=true;
        ri.Printf(PRINT_DEVELOPER,"Saber Trials fog found %d emissive map surfaces.\n",(int)fogLamps.size());
    }
    // Keep the strongest nearby map lights, independent of BSP enumeration order.
    struct Candidate { float weight; const FogLamp *lamp; };
    Candidate candidates[12]{};
    const int limit=4+detail*4;
    if (mapLights) for (const auto &lamp:fogLamps) {
        const float w=FogSourceContribution(view,lamp.origin,sigma,lamp.radius,horizontal,vertical);
        if (w < .014f || w <= candidates[limit-1].weight) continue;
        int at=limit-1;
        while (at>0 && w>candidates[at-1].weight) { candidates[at]=candidates[at-1]; --at; }
        candidates[at]={w,&lamp};
    }
    for (int i=0;i<limit && candidates[i].lamp;++i) {
        const auto &lamp=*candidates[i].lamp;
        if (FogLightVisible(view,lamp.origin))
            FogHalo(view,lamp.origin,lamp.color,lamp.radius,255.f*candidates[i].weight);
    }
    bool lightsOnBlades[MAX_DLIGHTS]={};
    const int numLights=Q_min(MAX_DLIGHTS,tr.refdef.num_dlights);
    // An extended blade lights a line in the fog. Use the colour emitted at
    // this blade (including custom colours) and the rendered base/tip pose.
    WeatherBlade blades[MaxWeatherBlades];
    const int numBlades=GatherWeatherBlades(view,blades,4600.f);
    for (int i=0;i<numBlades && WeatherPolyRoom();++i) {
        const auto &e=tr.refdef.entities[blades[i].entityIndex].e;
        vec3_t mid,axis,color;
        VectorCopy(e.axis[0],axis);
        if (VectorNormalize(axis)<.001f) continue;
        VectorMA(e.origin,.5f*e.saberLength,axis,mid);
        const float radius=Com_Clamp(14.f,54.f,e.saberLength*1.04f);
        const float weight=FogSourceContribution(view,mid,sigma,radius*1.25f,horizontal,vertical);
        if (weight < .009f) continue;
        R_WeatherBladeTint(e,color);
        float nearest = e.saberLength*e.saberLength*.38f;
        int linked=-1;
        for (int j=0;j<numLights;++j) {
            const auto &light=tr.refdef.dlights[j];
            const float dist=DistanceSquared(mid,light.origin);
            if (dist<nearest) { nearest=dist; linked=j; }
        }
        if (linked>=0) {
            lightsOnBlades[linked]=true;
            if (color[0]==color[1] && color[1]==color[2]) VectorCopy(tr.refdef.dlights[linked].color,color);
        }
        for (int sample=0;sample<3;++sample) {
            vec3_t point;
            VectorMA(e.origin,(.16f+.34f*sample)*e.saberLength,axis,point);
            if (FogLightVisible(view,point)) FogHalo(view,point,color,radius,65.f*weight);
        }
        FogBladeCore(view,blades[i],mid,axis,sigma);
    }
    for (int i=0;i<numLights && WeatherPolyRoom();++i) {
        if (lightsOnBlades[i]) continue;
        const auto &light=tr.refdef.dlights[i];
        const float radius=Com_Clamp(11.f,110.f,light.radius*.53f);
        const float weight=FogSourceContribution(view,light.origin,sigma,radius,horizontal,vertical);
        if (weight>.012f && FogLightVisible(view,light.origin))
            FogHalo(view,light.origin,light.color,radius,148.f*weight);
    }
}

void DrawAtmosphericFog(const refdef_t &view,int detail,float density) {
    const float sigma=FogExtinction(Com_Clamp(0.f,1.f,density));
    if (sigma<=0.f) return;
    FogLayers(view,sigma,detail);
    DrawFogLights(view,sigma,detail);
}
