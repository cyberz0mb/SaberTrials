// Shared by the C game clients and C++ Workbench. No network state.
// Each strip has a moving centerline in blade space and a smooth cross-section.
#ifndef ST_BLADE_FX_H
#define ST_BLADE_FX_H
#include "st_fx_controls.h"
#include <math.h>

#define STB_MAX_QUADS 108
typedef struct {
#define STB_FIELD(field,name,def,lo,hi) int p##field;
    ST_TRAIL_CONTROLS(STB_FIELD)
#undef STB_FIELD
} stBladeLook_t;

typedef struct {
    polyVert_t verts[4*STB_MAX_QUADS];
    int count, warm;
    vec3_t origin, axis, side, depth, tint;
    float length, gain;
} stBladeBatch_t;

typedef struct { float u, offset, z, width, energy, heat; } stBladeNode_t;

static float STB_Clamp(float x, float lo, float hi) {
    return x>lo ? (x<hi ? x:hi) : lo;
}
static float STB_Noise(unsigned n) {
    n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; n^=n>>16;
    return (n&65535)/65535.f;
}
static int STB_Active(int style) { return style==4 || style==ST_STYLE_FLAME || style==10 || style==ST_STYLE_WATER; }
static void STB_Color(int packed, int color, vec3_t rgb) {
    static const int palette[]={0xff0000,0xff4000,0xffff00,0x00ff00,0x0040ff,0xdc00ff};
    if (packed<0) packed=palette[color>=0 && color<6 ? color:4];
    for (int c=0;c<3;++c) rgb[c]=(float)((packed>>(16-c*8)) & 255);
}
static void STB_Segment(stBladeBatch_t *b,stBladeNode_t a,stBladeNode_t d,float width,float power) {
    if (b->count>=STB_MAX_QUADS) return;
    polyVert_t *q=&b->verts[4*b->count++];
    for (int i=0;i<4;++i) {
        const stBladeNode_t *v=i<2 ? &a:&d;
        const int outer=i==1 || i==2;
        const float x=v->offset+(outer?1.f:-1.f)*v->width*width;
        q[i].st[0]=.5f;
        q[i].st[1]=outer?.995f:.005f;
        for (int c=0;c<3;++c) {
            q[i].xyz[c]=b->origin[c]+b->axis[c]*(v->u*b->length)+x*b->side[c]+v->z*b->depth[c];
            const float hot=b->warm ? (c==2?28.f:c==1?198.f:255.f):255.f;
            float tint=b->tint[c]+(hot-b->tint[c])*v->heat;
            q[i].modulate[c]=(byte)STB_Clamp(tint*power*v->energy*b->gain,0,255);
        }
        q[i].modulate[3]=255;
    }
}

// Shared Workbench and game space. Thin hot filaments and a wider tinted
// sheet follow the same backbone. Only detached tips fade out.
static void STB_Fluid(stBladeBatch_t *b,const stBladeLook_t *p,unsigned key,
    float t,float size,float density,int quality,int black,int contact) {
    const int water=p->pStyle==ST_STYLE_WATER;
    const float flow=water?STB_Clamp((float)p->pWaterFlow,0,2):1.f;
    const int steps=10+quality*3;
    const float crest=size*(water?.94f+flow*.21f:1.06f);
    const float phase=t*(water?3.35f:6.7f)+6.283185f*STB_Noise(key);
    const float reach=contact?1.f:(water?1.026f:1.068f);
    for (int k=0;k<2;++k) {
        const float sign=k?-1.f:1.f;
        stBladeNode_t prev={0},edge={0};
        for (int j=0;j<=steps;++j) {
            stBladeNode_t n={0};
            // Pin the last bright sample to the physical tip at every LOD.
            // A short, separate wisp tapers beyond it only in free space.
            const float f=(float)j/(contact?steps:steps-1);
            n.u=j==steps?reach:.008f+f*.992f;
            const float end=(j==steps && !contact)?0.f:1.f;
            const float envelope=(.19f+.81f*STB_Clamp(n.u*6.f,0,1))*
                (1.f-.38f*STB_Clamp((n.u-.84f)*6.25f,0,1))*(.28f+.72f*end);
            const float a=f*(water?8.2f:11.f)-phase+.37f*k;
            const float fine=sinf(a*2.13f+1.1f*k+.6f*sinf(phase))+.5f*sinf(23.f*f-phase*2.45f);
            if (water) {
                // Two strands alternate between the front and back of the blade.
                const float turn=a+.23f*fine;
                n.offset=sign*crest*envelope*(.97f*sinf(turn)+.12f*fine);
                n.z=black?0:sign*crest*.66f*cosf(turn)*envelope;
                n.width=crest*(k?.32f:.49f)*(.78f+.16f*fine)*envelope;
                n.heat=.055f;
                n.energy=(k?.48f:.72f)*(.9f+.12f*cosf(a*3.f))*end;
            } else {
                // A continuous flame at both edges, including the upper third.
                // Break up the far edge while leaving the center unsaturated.
                n.offset=crest*(sign*(.68f+.28f*sinf(a)+.17f*fine)*envelope
                    +.13f*sinf(phase*1.27f+f*9.f)*f);
                n.z=black?0:crest*.24f*cosf(a)*envelope;
                n.width=crest*(.54f+.14f*fine)*envelope;
                n.heat=.025f;
                n.energy=(.58f+.13f*sinf(a*1.4f))*(.80f+.20f*f)*end;
                if (n.u>=.94f && n.u<=1.f) n.energy=.64f;
            }
            if (contact && j==steps) n.energy=water?.48f:.54f;
            stBladeNode_t line=n;
            line.offset+=sign*n.width*(water?.39f:-.34f);
            line.width*=water?.158f:.21f;
            line.energy*=water?1.87f:1.29f;
            line.heat=water?.70f+.23f*sinf(3.f*a+phase):.56f+.24f*cosf(a*1.6f);
            if (j) {
                STB_Segment(b,prev,n,1.f,1.f);
                STB_Segment(b,edge,line,1.f,1.f);
            }
            prev=n;
            edge=line;
        }
    }
    // Moving tongues peel away from the shaft. At least one strand always
    // spans the last stretch, even when the short tongues loop back to base.
    const int plumes=water?(flow<1?1:2):3;
    for(int k=0;k<plumes;++k) {
        const float cycle=t*(water?.84f:1.32f)+k*.381966f+STB_Noise(key+3);
        const float rise=cycle-floorf(cycle);
        const float sign=(k==1 || (k==2 && sinf(phase)<0))?-1.f:1.f;
        const float base=k==2?.73f:.035f+.69f*rise;
        const float span=STB_Clamp(reach-base,.01f,water?.27f:.365f);
        const float life=k==2?1.f:sinf(3.14159265f*rise);
        stBladeNode_t prev={0};
        for(int j=0;j<=5;++j) {
            const float v=j*.2f;
            stBladeNode_t n={0};
            n.u=base+v*span;
            const float a=5.f*v-phase+k*1.62f;
            n.offset=sign*crest*(.60f+.51f*sinf(3.14159265f*v)+.32f*sinf(a))*(k==2?1.f:1.16f);
            n.z=black?0:.21f*size*cosf(a);
            n.width=crest*(water?.106f:.29f)*(1.f-.88f*v);
            n.energy=life*(.38f+.68f*sinf(3.14f*v))*(1.f-v*v);
            n.heat=water?.75f:.46f*(1.f-v);
            if (j) STB_Segment(b,prev,n,1.f,water?1.25f:1.f);
            prev=n;
        }
    }
    const int count=(int)(density*(water?3+5*flow:12)*(quality+2)*.20f);
    for (int j=0;j<count && b->count<STB_MAX_QUADS;++j) {
        const unsigned id=key+29*j;
        const float cycle=t*(water?1.48f:1.23f)+STB_Noise(id);
        const float age=cycle-floorf(cycle);
        const float sign=(j&1)?-1.f:1.f;
        const float f=.065f+STB_Noise(id+5)*.78f;
        stBladeNode_t bead={0};
        bead.u=STB_Clamp(f+(water?age*(.21f-.19f*age):.29f*age),.01f,reach-.025f);
        bead.offset=sign*crest*(.76f+age*(.68f+1.03f*STB_Noise(id+2)));
        bead.offset+=b->side[2]*size*age*(water?.8f-1.9f*age:1.22f);
        bead.width=size*(.047f+.066f*STB_Noise(id+3));
        bead.energy=1.35f*sinf(3.14159265f*age);
        bead.heat=water?.85f:.68f;
        stBladeNode_t tail=bead;
        tail.u+=STB_Clamp(bead.width/b->length*(water?2.6f:4.6f),.008f,.05f);
        tail.offset+=sign*size*(water?.016f:.07f);
        if (!water) {tail.energy=0; tail.width=0;}
        STB_Segment(b,bead,tail,1.f,1.45f);
        if (water) for (int i=0;i<4;++i)
            b->verts[(b->count-1)*4+i].st[0]=i<2?0.f:1.f;
    }
}

// Use stable per-strand noise. Only the bends change on the pulse clock,
// so rotating the camera never re-seeds the current frame.
static void STB_Build(stBladeBatch_t *b, const stBladeLook_t *p, const vec3_t origin,
    const vec3_t direction, const vec3_t eye, const vec3_t rgb, float length,
    float maxLength, float radius, int now, int seed, float motion, int contact, int glow) {
    b->count=0;
    if (!STB_Active(p->pStyle) || !(length>.5f && length<=512.f) || !(radius>0.f)
        || p->pOpacity<=0 || glow<=0 || now<0) return;
    VectorCopy(origin,b->origin);
    VectorCopy(direction,b->axis);
    if (VectorNormalize(b->axis)<.001f) return;
    vec3_t view;
    VectorSubtract(eye,origin,view);
    CrossProduct(b->axis,view,b->side);
    if (VectorNormalize(b->side)<.001f) {
        vec3_t ref={0,0,1};
        if (fabsf(b->axis[2])>.95f) { ref[2]=0;ref[1]=1; }
        CrossProduct(b->axis,ref,b->side);
        VectorNormalize(b->side);
    }
    CrossProduct(b->side,b->axis,b->depth);
    b->length=length;
    const int fire=p->pStyle==ST_STYLE_FLAME, storm=p->pStyle==10;
    const int quality=(int)STB_Clamp((float)p->pQuality,0,3);
    const float t=(now%1000000)*.00001f*STB_Clamp((float)p->pSpeed,10,300);
    const float density=.01f*STB_Clamp((float)p->pDensity,0,100);
    const float open=STB_Clamp(length/(maxLength>.5f?maxLength:length),0,1);
    const float swing=STB_Clamp(motion,0,1);
    const float power=(.82f+.34f*swing+(contact?.18f:0.f)+.30f*sinf(open*3.14159265f));
    const float size=STB_Clamp(radius,.35f,4.f)*STB_Clamp(length*.12f,0,1)*power;
    b->gain=STB_Clamp((float)glow*.01f,0,1)*STB_Clamp(p->pOpacity*.01f,0,1)*
        (.85f+.01f*STB_Clamp((float)p->pGlow,0,100))*(.6f+.4f*open);
    const float primary[3]={(float)p->pPrimaryR,(float)p->pPrimaryG,(float)p->pPrimaryB};
    const int black=(rgb[0]+rgb[1]+rgb[2])<1.f;
    for (int c=0;c<3;++c) b->tint[c]=p->pSync?(black?202.f:rgb[c]):primary[c];
    b->warm=0;
    const unsigned key=(unsigned)seed*193u+37u;
    if (fire || p->pStyle==ST_STYLE_WATER) {
        if (fire) {
            ST_FlameTint(b->tint);
            b->warm=b->tint[0]>1.5f*b->tint[1] && b->tint[0]>2.f*b->tint[2];
        } else ST_WaterTint(p->pWaterColor,rgb,primary,b->tint);
        b->gain=STB_Clamp(b->gain,0,1.12f);
        STB_Fluid(b,p,key,t,size,density,quality,black,contact);
        return;
    }
    const int paths=storm || quality>1?2:1;
    const int steps=7+2*quality;
    const int sparks=(int)(4*density)+(contact?6:0);
    // Keep both arc spines intact and reserve the contact burst before
    // spending the remaining geometry budget on optional forks.
    int forks=(72-2*paths*steps-sparks)/2;
    for (int k=0;k<paths;++k) {
        const float sign=(k%2==0?1.f:-1.f);
        const float phi=k*2.39996f+STB_Noise(key)*6.28f;
        const float pulse=t*(storm?15.f:10.f)+phi;
        const unsigned tick=(unsigned)floorf(pulse);
        const float fraction=STB_Clamp((pulse-floorf(pulse)) * 4.f,0,1);
        stBladeNode_t prev={0};
        for (int j=0;j<=steps;++j) {
            const float f=(float)j/steps;
            const float u=.015f+.97f*f;
            const float envelope=sinf(f*3.14159265f);
            stBladeNode_t n={0};
            n.u=u;
            const unsigned node=key+j*11u+103u*k;
            const float a=STB_Noise(node+tick*233u),d=STB_Noise(node+(tick+1u)*233u);
            const float jag=a+(d-a)*fraction-.5f;
            const float bend=.5f+.5f*sinf(11.f*u+phi+t*5.1f);
            n.offset=sign*size*envelope*((storm?.66f:.38f)+bend*.78f+jag*(storm?1.25f:.85f));
            n.z=black?0:size*.22f*envelope*sinf(u*9.f+phi+t*3.f);
            n.width=size*(storm?.107f:.083f)*(.7f+.45f*envelope);
            n.energy=(.80f+.20f*cosf(phi+t*16.f))*(.55f+.50f*envelope);
            n.heat=.09f;
            if(j) {
                STB_Segment(b,prev,n,5.8f,.66f);
                stBladeNode_t hot=prev,tip=n;
                hot.heat=tip.heat=.70f;
                STB_Segment(b,hot,tip,1.f,2.f);
                if(forks>0 && j>1 && j<steps-1 && STB_Noise(node+tick)<density*.58f) {
                    --forks;
                    stBladeNode_t fork=n;
                    fork.u+=.05f; fork.offset+=sign*size*.52f;
                    fork.width*=.55f; fork.energy*=.82f;
                    STB_Segment(b,tip,fork,.88f,1.6f);
                    stBladeNode_t end=fork;
                    end.u+=.072f; end.offset-=sign*size*.23f; end.width=0; end.energy=0;
                    STB_Segment(b,fork,end,1.f,1.35f);
                }
            }
            prev=n;
        }
    }
    // A bright ember follows a short ballistic streak. Contacts use the
    // already clipped endpoint, never a second collision query.
    for (int j=0;j<sparks && b->count<STB_MAX_QUADS;++j) {
        const unsigned id=key+j*13u;
        const float cycle=t*(contact?5.f:1.9f)+STB_Noise(id);
        const float age=cycle-floorf(cycle);
        const float sign=(j&1)?-1.f:1.f;
        stBladeNode_t p0={0};
        p0.u=contact?1.f-.16f*age:.09f+.64f*STB_Noise(id+1)+.26f*age;
        p0.offset=sign*size*(.25f+age*(.65f+STB_Noise(id+2)*1.25f));
        p0.offset+=b->side[2]*size*age*(1.55f-age);
        p0.width=size*(.035f+.06f*STB_Noise(id+3));
        p0.energy=1.2f*(1.f-age*age);
        p0.heat=contact?.74f:.47f;
        stBladeNode_t p1=p0;
        p1.u+=contact?-.026f:.022f;
        p1.offset+=sign*size*.13f;
        p1.width=0; p1.energy=0;
        STB_Segment(b,p0,p1,1.f,1.6f);
    }
}
#endif
