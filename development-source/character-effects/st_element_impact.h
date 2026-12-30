// Short-lived, world-space splashes and ember bursts. The client supplies the
// contact location and normal from its existing trace or a confirmed hit event.
#ifndef ST_ELEMENT_IMPACT_H
#define ST_ELEMENT_IMPACT_H
#include "st_blade_fx.h"
#include <string.h>
#define STI_POOL 4
#define STI_QUADS 84

typedef struct {
    vec3_t origin,normal,across,along,tint;
    int born,life,style,blade,person,quality;
    unsigned seed;
    float amount,opacity,scale;
} stImpact_t;

typedef struct {
    stImpact_t hits[STI_POOL];
    int head,lastTime;
} stImpactPool_t;

typedef struct {
    polyVert_t verts[STI_QUADS*4];
    int count;
    vec3_t eye,side,up;
} stImpactDraw_t;

static int STI_Enabled(const stBladeLook_t *look) {
    return (look->pStyle==ST_STYLE_WATER || look->pStyle==ST_STYLE_FLAME) && look->pOpacity>0;
}

static void STI_Push(stImpactPool_t *pool,int now,int blade,int person,
    const vec3_t point,const vec3_t normal,const vec3_t rgb,const stBladeLook_t *look) {
    if (!STI_Enabled(look) || now<0) return;
    if (now<pool->lastTime) memset(pool,0,sizeof(*pool));
    pool->lastTime=now;
    for (int i=0;i<STI_POOL;++i) {
        const stImpact_t *old=&pool->hits[i];
        if (!old->life || old->style!=look->pStyle || old->blade!=blade || old->person!=person) continue;
        vec3_t delta;
        VectorSubtract(point,old->origin,delta);
        // One burst per hit. Sliding along a wall leaves a spaced wake.
        if (now-old->born < (person?65:DotProduct(delta,delta)<36.f?260:98)) return;
    }
    stImpact_t *h=&pool->hits[pool->head];
    pool->head=(pool->head+1)%STI_POOL;
    const int water=look->pStyle==ST_STYLE_WATER;
    h->born=now; h->style=look->pStyle; h->blade=blade; h->person=person;
    h->life=person?290:water?465:395;
    h->quality=(int)STB_Clamp((float)look->pQuality,0,3);
    h->seed=(unsigned)now*513u+(unsigned)blade*87u;
    h->amount=STB_Clamp(look->pDensity*.01f,0,1);
    h->opacity=STB_Clamp(look->pOpacity*.01f,0,1)*(.65f+.005f*STB_Clamp((float)look->pGlow,0,100));
    h->scale=person?.63f:water?.82f+.17f*STB_Clamp((float)look->pWaterFlow,0,2):1.f;
    VectorCopy(point,h->origin);
    VectorCopy(normal,h->normal);
    if (VectorNormalize(h->normal)<.001f) {h->normal[0]=h->normal[1]=0;h->normal[2]=1;}
    vec3_t ref={0,0,1};
    if (fabsf(h->normal[2])>.90f) {ref[2]=0;ref[1]=1;}
    CrossProduct(ref,h->normal,h->across);
    VectorNormalize(h->across);
    CrossProduct(h->normal,h->across,h->along);
    const float primary[]={(float)look->pPrimaryR,(float)look->pPrimaryG,(float)look->pPrimaryB};
    if (water) ST_WaterTint(look->pWaterColor,rgb,primary,h->tint);
    else {
        for(int c=0;c<3;++c) h->tint[c]=look->pSync?rgb[c]:primary[c];
        if (look->pSync && h->tint[0]+h->tint[1]+h->tint[2]<1.f)
            h->tint[0]=h->tint[1]=h->tint[2]=186;
        ST_FlameTint(h->tint);
    }
}

static void STI_Point(const stImpact_t *h,float a,float r,float height,vec3_t point) {
    const float x=cosf(a)*r,y=sinf(a)*r;
    for(int c=0;c<3;++c)
        point[c]=h->origin[c]+h->normal[c]*(.24f+height*h->scale)+
                 (x*h->across[c]+y*h->along[c])*h->scale;
}

// A tapered camera-facing strip, a surface-aligned ripple or a soft sprite.
static void STI_Draw(stImpactDraw_t *d,const stImpact_t *h,const vec3_t a,const vec3_t b,
    const vec3_t sideA,const vec3_t sideB,float w0,float w1,float start,float end,float hot,int round) {
    if (d->count>=STI_QUADS || (start<=0 && end<=0)) return;
    polyVert_t *q=&d->verts[4*d->count++];
    const int warm=h->style==ST_STYLE_FLAME && h->tint[0]>1.5f*h->tint[1] && h->tint[0]>2*h->tint[2];
    for(int i=0;i<4;++i) {
        const int outside=i==1 || i==2;
        const float w=(outside?1.f:-1.f)*(i<2?w0:w1)*h->scale;
        q[i].st[0]=round?(i<2?0.f:1.f):.5f;
        q[i].st[1]=outside?.995f:.005f;
        for (int c=0;c<3;++c) {
            q[i].xyz[c]=i<2?a[c]+w*sideA[c]:b[c]+w*sideB[c];
            const float peak=warm?(c==0?255.f:c==1?211.f:54.f):255.f;
            const float tint=h->tint[c]+(peak-h->tint[c])*hot;
            q[i].modulate[c]=(byte)STB_Clamp(tint*h->opacity*(i<2?start:end),0,255);
        }
        q[i].modulate[3]=255;
    }
}

static void STI_Beam(stImpactDraw_t *d,const stImpact_t *h,const vec3_t a,const vec3_t b,
    float w0,float w1,float start,float end,float hot) {
    vec3_t axis,view,side;
    VectorSubtract(b,a,axis);
    VectorSubtract(d->eye,a,view);
    CrossProduct(axis,view,side);
    if(VectorNormalize(side)<.001f) VectorCopy(d->side,side);
    STI_Draw(d,h,a,b,side,side,w0,w1,start,end,hot,0);
}

static void STI_Puff(stImpactDraw_t *d,const stImpact_t *h,const vec3_t p,
    float w,float aspect,float alpha,float hot) {
    vec3_t a,b;
    VectorMA(p,-w*aspect*h->scale,d->up,a);
    VectorMA(p,w*aspect*h->scale,d->up,b);
    STI_Draw(d,h,a,b,d->side,d->side,w,w,alpha,alpha,hot,1);
}

static void STI_Build(stImpactDraw_t *d,const stImpact_t *h,int now,const vec3_t eye,
    const vec3_t side,const vec3_t up) {
    d->count=0;
    if (!h->life || now<h->born || now-h->born>=h->life) return;
    VectorCopy(eye,d->eye);VectorCopy(side,d->side);VectorCopy(up,d->up);
    const float age=(now-h->born)/(float)h->life;
    const float fade=1.f-age;
    const int water=h->style==ST_STYLE_WATER;
    const int floorHit=water && !h->person && h->normal[2]>.56f;
    const float tau=6.2831853f;
    vec3_t center;
    STI_Point(h,0,0,.56f,center);
    STI_Puff(d,h,center,3.f+age*6.f,1.f,1.8f*fade*fade,.22f);
    STI_Puff(d,h,center,1.65f,.85f,2.f*fade*fade,.85f);
    // Two wavefronts expand in the actual floor plane. Neither a wall nor a
    // character hit gets a vertical ring floating behind the spray.
    if (floorHit) {
        const int segments=10+2*h->quality;
        for(int wave=0;wave<(h->quality>0?2:1);++wave) {
            const float f=age-wave*.18f;
            if (f<0.f) break;
            const float radius=.85f+21.f*(1.f-(1.f-f)*(1.f-f));
            const float width=(wave?.35f:.58f)+.42f*f;
            const float bright=fade*(wave?.71f:1.24f);
            vec3_t last={0},previous={0};
            for(int i=0;i<=segments;++i) {
                const float a=tau*i/segments;
                vec3_t pos,out;
                STI_Point(h,a,radius,.12f,pos);
                for(int c=0;c<3;++c) out[c]=cosf(a)*h->across[c]+sinf(a)*h->along[c];
                if(i) STI_Draw(d,h,last,pos,previous,out,width,width,bright,bright,.57f,0);
                VectorCopy(out,previous); VectorCopy(pos,last);
            }
        }
    }
    // Curved jets opening into a crown, or narrow tongues curling upwards.
    const int jets=3+h->quality+(int)(2.f*h->amount);
    const float burst=STB_Clamp(age*3.4f+.1f,0,1);
    for(int i=0;i<jets && age<.79f;++i) {
        const unsigned id=h->seed+67u*i;
        const float a=tau*(i+STB_Noise(id)*.7f)/jets;
        const float span=(water?8.f:4.f)*(1.f+STB_Noise(id+1))*burst;
        const float height=(water?6.f:4.f)*(1.f+STB_Noise(id+2))*burst;
        const float strength=1.26f*STB_Clamp(1.f-age/.79f,0,1);
        vec3_t last;
        STI_Point(h,a,age*span,.52f,last);
        for (int j=1;j<=3;++j) {
            const float f=j/3.f;
            vec3_t q;
            const float turn=water?a+.25f*f:a+.67f*sinf(10.f*age+f*6.f+i);
            const float z=water?height*f*(1.38f-f*(.53f+.72f*age)):height*f*.53f;
            STI_Point(h,turn,span*(age+.79f*f),z+.42f,q);
            q[2]+=(water?-4.f*age:7.f*burst)*f*h->scale;
            const float w=(water?.92f:1.67f)*(1.15f-f);
            STI_Beam(d,h,last,q,w+.29f,w,strength,strength*(1.f-.52f*f),water?.58f:.29f);
            VectorCopy(q,last);
        }
    }
    const int particles=(int)((7+5*h->quality)*h->amount)+2;
    for(int j=0;j<particles;++j) {
        const unsigned id=h->seed+41u*j;
        const float a=tau*STB_Noise(id+5);
        const float f=age*(1.f+.74f*STB_Noise(id+1));
        if(f>=1) continue;
        vec3_t pos,tail;
        const float height=10.f+STB_Noise(id+2)*13.f;
        const float r=(10.f+16.f*STB_Noise(id+3))*(water?1.f:.79f);
        const float size=.17f+.23f*STB_Noise(id+4);
        if (water) {
            STI_Point(h,a,f*r*(floorHit?1.f:.76f),height*f*(floorHit?2.12f:1.04f),pos);
            pos[2]-=h->scale*(floorHit?36.f:24.f)*f*f;
            vec3_t disp; VectorSubtract(pos,h->origin,disp);
            if(DotProduct(disp,h->normal)<.12f) continue;
            STI_Puff(d,h,pos,size,1.43f,2.1f*(1.f-f),.84f);
        } else {
            const float prev=STB_Clamp(f-.105f,0,1);
            STI_Point(h,a,r*f,height*f,pos);
            STI_Point(h,a,r*prev,height*prev,tail);
            pos[2]+=h->scale*f*(14.f-17.f*f);
            tail[2]+=h->scale*prev*(14.f-17.f*prev);
            STI_Beam(d,h,tail,pos,.04f,size*.68f,.03f,2.25f*(1.f-f),.81f);
        }
    }
    if(water && !floorHit) {
        for(int j=0;j<4;++j) {
            vec3_t q;
            STI_Point(h,j*2.4f,age*9.f,age*6.f,q);
            q[2]-=age*age*7.f*h->scale;
            STI_Puff(d,h,q,3.f+age*5.f,.87f,.31f*fade,.54f);
        }
    }
}
#endif
