// Shared presentation for the actual event and the private menu scene.
// Input is an already-visible posed model. Every emitted fragment is sampled
// from a rendered triangle. Misses simply defer emission to a later frame.
#include "st_fx_controls.h"
#include "st_body_sample.h"
typedef struct {
#define ST_FIELD(field,name,def,min,max) int field;
    ST_BODY_CONTROLS(ST_FIELD)
#undef ST_FIELD
} stBodyOptions_t;
enum { ST_BODY_FRAGMENTS=112 };
typedef struct {
    int born, life, shader;
    vec3_t base, velocity, offset[3];
    vec2_t uv[3];
    float tint, spin;
} stFragment_t;
typedef struct {
    void *model;
    int id, start, lastDraw, tick, count, next, style;
    unsigned seed;
    stFragment_t parts[ST_BODY_FRAGMENTS];
} stBody_t;
typedef struct {
    vec3_t rgb;
    const char *edge;
    float rise, spread, gravity, angular;
} stBodyLook_t;
static const stBodyLook_t stBodyLooks[]={
    {{1,.65f,.37f},"gfx/effects/burn",4,6,0,0},
    {{.47f,.42f,.36f},"gfx/effects/burn",8,7,12,1.5f},
    {{.21f,.74f,1},"gfx/misc/electric",8,27,24,4},
    {{.19f,.91f,1},"gfx/misc/fullbodyelectric2",16,4,0,0},
    {{1,.32f,.055f},"gfx/effects/burn",26,13,21,2},
    {{.61f,.57f,1},"gfx/misc/electric",9,20,6,2},
    {{.96f,.16f,.86f},"gfx/misc/fullbodyelectric2",24,10,-6,3},
    {{.66f,.86f,1},"gfx/effects/forcePush",12,6,-8,.7f},
    {{.28f,.94f,.68f},"gfx/misc/fullbodyelectric2",7,18,4,0},
    {{.47f,.12f,.75f},"gfx/misc/electric",-4,-17,9,-3}
};
static float ST_BodyBound(float x,float lo,float hi) { return x<lo?lo:x>hi?hi:x; }
static unsigned ST_BodyHash(unsigned x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}
static float ST_BodyUnit(unsigned x) { return (ST_BodyHash(x)&65535)/65535.f; }
static void ST_BodyStart(stBody_t *s,void *model,int id,int start,int style,unsigned serial) {
    memset(s,0,sizeof(*s)); s->model=model; s->id=id; s->start=start; s->tick=-1; s->lastDraw=start;
    s->seed=ST_BodyHash((unsigned)start^ST_BodyHash((unsigned)id+serial*613u));
    s->style=style==10?1+(int)(s->seed%9):(int)ST_BodyBound((float)style,0,9);
}
static void ST_BodySpawn(stBody_t *s,const stBodyOptions_t *o,refEntity_t *ent,int now,unsigned seed,
                         const vec3_t wind,const vec3_t illum) {
    // Integer event keys stay exact even after a long-running map. The fallback
    // for older renderers is the textured body and its material-based edge.
    G2Trace_t samples;
    vec3_t query={(float)(seed&65535),(float)((unsigned)s->start&65535),(float)((unsigned)s->start>>16)};
    vec3_t angles={0,0,0};
    memset(samples,0,sizeof(samples));
    for (int i=0;i<MAX_G2_COLLISIONS;++i) samples[i].mEntityNum=-1;
    trap->G2API_CollisionDetect(samples,ent->ghoul2,angles,ent->origin,now,s->id,query,query,
                                ent->modelScale,ST_BODY_SAMPLE_QUERY,0,0);
    if (samples[0].mEntityNum!=s->id || samples[1].mEntityNum!=s->id ||
        samples[2].mEntityNum!=s->id || samples[0].mMaterial<=0) return;
    stFragment_t *f=&s->parts[s->next];
    s->next=(s->next+1)%ST_BODY_FRAGMENTS;
    if (s->count<ST_BODY_FRAGMENTS) ++s->count;
    memset(f,0,sizeof(*f)); f->born=now; f->life=(int)(o->Persistence*(.6f+.4f*ST_BodyUnit(seed+1)));
    f->shader=samples[0].mMaterial;
    const stBodyLook_t *look=&stBodyLooks[s->style];
    const float size=o->Size*.01f, cell=.2f+.38f*ST_BodyUnit(seed+2);
    vec3_t normal,edge1,edge2;
    VectorSubtract(samples[1].mCollisionPosition,samples[0].mCollisionPosition,edge1);
    VectorSubtract(samples[2].mCollisionPosition,samples[0].mCollisionPosition,edge2);
    CrossProduct(edge1,edge2,normal); VectorNormalize(normal);
    const float triSize=ST_BodyBound(VectorLength(edge1)+VectorLength(edge2),.05f,1000.f);
    // Keep very large costume faces from turning into screen-filling debris.
    const float scale=size*cell*ST_BodyBound(6.f/triSize,.005f,1.f);
    for (int c=0;c<3;++c) {
        f->base[c]=(samples[0].mCollisionPosition[c]+samples[1].mCollisionPosition[c]+samples[2].mCollisionPosition[c])/3.f;
        f->velocity[c]=normal[c]*(.65f+.6f*ST_BodyUnit(seed+3))*look->spread;
        if (o->Environment) f->velocity[c]+=wind[c];
    }
    for (int k=0;k<3;++k) {
        VectorSubtract(samples[k].mCollisionPosition,f->base,f->offset[k]); VectorScale(f->offset[k],scale,f->offset[k]);
        const float u=(samples[0].mBarycentricI+samples[1].mBarycentricI+samples[2].mBarycentricI)/3.f;
        const float v=(samples[0].mBarycentricJ+samples[1].mBarycentricJ+samples[2].mBarycentricJ)/3.f;
        f->uv[k][0]=u+(samples[k].mBarycentricI-u)*scale; f->uv[k][1]=v+(samples[k].mBarycentricJ-v)*scale;
    }
    f->velocity[2]+=look->rise; f->spin=look->angular*(2.f*ST_BodyUnit(seed+8)-1.f);
    f->tint=.80f+.2f*ST_BodyUnit(seed+4);
    if (o->Environment) f->tint*=ST_BodyBound((illum[0]+illum[1]+illum[2])/3.f,.15f,1.f);
}
static qhandle_t ST_BodyShader(const char *name) {
#ifdef UI_BUILD
    return trap->R_RegisterShaderNoMip(name);
#else
    return trap->R_RegisterShader(name);
#endif
}
static void ST_BodyFragments(stBody_t *s,const stBodyOptions_t *o,int now,const vec3_t right,const vec3_t up) {
    const stBodyLook_t *look=&stBodyLooks[s->style];
    const qhandle_t luminous=ST_BodyShader("gfx/st_crystals/rgbGlow");
    for (int i=0;i<s->count;++i) {
        const stFragment_t *f=&s->parts[i]; const int elapsed=now-f->born;
        if (elapsed<0 || elapsed>=f->life) continue;
        const float age=elapsed*.001f, fade=1.f-(float)elapsed/f->life;
        const float turn=age*f->spin, a=cosf(turn), b=sinf(turn);
        vec3_t org; VectorMA(f->base,age,f->velocity,org);
        if (o->Environment) org[2]-=.5f*look->gravity*age*age;
        const float progress=1.f-fade, phase=f->spin+age*6.f;
        float flare=fade*fade, shard=fade;
        switch (s->style) {
        case 1: // Ash drifts sideways as each flake cools.
            org[0]+=progress*2.f*sinf(phase); flare*=.25f; break;
        case 3: // A hologram drops alternating scan lines.
            flare*=.3f+.7f*fabsf(sinf(phase*6.f)); shard*=.5f+.5f*flare; break;
        case 4: // Lifting embers brighten and dim independently.
            org[1]+=progress*2.5f*sinf(phase*2.f);
            flare*=.55f+.45f*fabsf(sinf(phase*2.7f)); break;
        case 5:
            org[2]+=.65f*sinf(age*72.f+f->spin);
            flare*=.2f+.8f*fabsf(sinf(phase*8.f)); break;
        case 6: case 7: case 9: // Plasma, Force wisps and dark energy curl off the posed mesh.
            org[0]+=progress*3.f*cosf(phase); org[1]+=progress*3.f*sinf(phase);
            if (s->style==9) shard*=fade;
            break;
        case 8:
            for (int k=0;k<3;++k) org[k]=f->base[k]+floorf((org[k]-f->base[k])*2.f)*.5f;
            break;
        }
        polyVert_t tri[3];
        for (int k=0;k<3;++k) {
            const float *d=f->offset[k];
            tri[k].xyz[0]=org[0]+shard*(a*d[0]-b*d[1]);
            tri[k].xyz[1]=org[1]+shard*(b*d[0]+a*d[1]); tri[k].xyz[2]=org[2]+shard*d[2];
            tri[k].st[0]=f->uv[k][0]; tri[k].st[1]=f->uv[k][1];
            for (int c=0;c<3;++c) tri[k].modulate[c]=(byte)(255.f*f->tint*fade);
            tri[k].modulate[3]=(byte)(255.f*fade);
        }
        trap->R_AddPolysToScene(f->shader,3,tri,1);
        if (o->Glow>0) {
            polyVert_t glow[4]; const float radius=o->Size*.010f*fade;
            const float x[4]={-1,1,1,-1},y[4]={-1,-1,1,1};
            for (int k=0;k<4;++k) {
                VectorMA(org,x[k]*radius,right,glow[k].xyz); VectorMA(glow[k].xyz,y[k]*radius,up,glow[k].xyz);
                for (int c=0;c<3;++c) glow[k].modulate[c]=(byte)(2.55f*o->Glow*look->rgb[c]*flare);
                glow[k].modulate[3]=(byte)(255.f*fade);
                glow[k].st[0]=(x[k]+1.f)*.5f; glow[k].st[1]=(y[k]+1.f)*.5f;
            }
            trap->R_AddPolysToScene(luminous,4,glow,1);
        }
    }
}
static void ST_BodyRender(stBody_t *s,const stBodyOptions_t *o,const refEntity_t *source,
                          int now,int normalFade,int budget,int sampleAPI,const vec3_t wind,const vec3_t light,
                          const vec3_t eyeRight,const vec3_t eyeUp) {
    const int elapsed=now-s->start;
    if (elapsed<0) return;
    const stBodyLook_t *look=&stBodyLooks[s->style];
    const float t=ST_BodyBound((float)elapsed/o->Duration,0,1), glow=o->Glow*.01f;
    refEntity_t body=*source;
    body.endTime=s->start;
    if (o->Density && budget>0 && t<1) body.renderfx|=ST_BODY_CAPTURE_FLAG;
    if (normalFade) {
        // Raven retains this pass until its fade threshold. Keep that timing.
        if (elapsed<2550) {
            body.renderfx|=RF_FORCE_ENT_ALPHA;
            body.shaderRGBA[3]=(byte)ST_BodyBound(254.f-.08f*elapsed,1.f,255.f);
            trap->R_AddRefEntityToScene(&body);
        }
    } else {
        body.renderfx|=RF_DISINTEGRATE1;
        trap->R_AddRefEntityToScene(&body);
    }
    if (elapsed<o->Duration && glow>0) {
        refEntity_t edge=*source;
        // The native disintegration material clips the real posed mesh in model space.
        edge.endTime=now-(int)(t*1000.f);
        if (normalFade) memset(edge.oldorigin,0,sizeof(edge.oldorigin));
        edge.renderfx|=RF_DISINTEGRATE2|RF_RGB_TINT|RF_FORCE_ENT_ALPHA;
        edge.customShader=ST_BodyShader(look->edge);
        const float pulse=(s->style==3||s->style==5)?(.72f+.28f*sinf(elapsed*.04f)):1.f;
        for (int c=0;c<3;++c) edge.shaderRGBA[c]=(byte)(255.f*look->rgb[c]*pulse);
        edge.shaderRGBA[3]=(byte)(glow*(1.f-t)*210.f);
        trap->R_AddRefEntityToScene(&edge);
        if (o->Lights && !(source->renderfx&RF_THIRD_PERSON))
            trap->R_AddLightToScene(body.origin,42.f*glow*(1.f-t),look->rgb[0],look->rgb[1],look->rgb[2]);
    }
    const int interval=110-20*o->Quality;
    const int tick=elapsed/interval;
    if (s->tick!=tick && t<1 && sampleAPI && o->Density>0 && budget>0) {
        const float amount=(1.f+o->Quality)*o->Density*.01f*budget*.01f;
        const unsigned seed=ST_BodyHash(s->seed^(unsigned)tick);
        const int count=(int)amount+(ST_BodyUnit(seed+1)<amount-(int)amount);
        for (int n=0;n<count;++n) ST_BodySpawn(s,o,&body,now,seed+53*n,wind,light);
    }
    s->tick=tick; s->lastDraw=now;
    ST_BodyFragments(s,o,now,eyeRight,eyeUp);
}
