// The engine FX system and the workbench draw the same measured blade sweep.
// Requires polyVert_t and vec3_t from the surrounding OpenJK module.
#ifndef ST_TRAIL_DRAW_H
#define ST_TRAIL_DRAW_H
#include "st_fx_controls.h"
#include <cmath>

namespace stTrail {
enum Style { Classic, Smooth, Cinematic, Plasma, Electrical, Flame, Particle, Ethereal,
             Distortion, Fractured, Lightning, Holographic, CustomGradient, Water };
static_assert(Water==ST_STYLE_WATER && Flame==ST_STYLE_FLAME,"Trail IDs must stay stable");
static const char *const names[] = { "Classic JKA","Smooth energy","Cinematic motion","Plasma",
    "Electrical","Flame","Particle","Ethereal","Distortion","Fractured energy","Lightning",
    "Holographic","Custom gradient","Water" };
enum Option {
#define ST_INDEX(field,name,def,lo,hi) field##Option,
    ST_TRAIL_CONTROLS(ST_INDEX)
#undef ST_INDEX
    Count
};
struct Control { const char *name; int initial, low, high; };
static const Control controls[] = {
#define ST_CONTROL(field,name,def,lo,hi) {#name,def,lo,hi},
    ST_TRAIL_CONTROLS(ST_CONTROL)
#undef ST_CONTROL
};
inline float clamp(float x,float lo,float hi) { return x<lo?lo:x>hi?hi:x; }
inline float mix(float a,float b,float t) { return a+(b-a)*t; }
inline unsigned hash(unsigned n) { n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; return n^(n>>16); }
inline float unit(unsigned n) { return (hash(n)&65535)/65535.f; }
struct Parameters {
    int data[Count];
    Parameters() { for (int i=0;i<Count;++i) data[i]=controls[i].initial; }
    void set(int i,float n) {
        data[i]=(int)clamp(std::isfinite(n)?n:controls[i].initial,controls[i].low,controls[i].high);
    }
    float pct(Option opt) const { return .01f*data[opt]; }
};
struct Sweep { vec3_t base[2],tip[2],bladeRGB; }; // Earlier and later measured endpoints.
inline float distanceSquared(const float *a,const float *b) {
    float n=0; for (int i=0;i<3;++i) {const float d=a[i]-b[i]; n+=d*d;} return n;
}
inline bool continuous(const Sweep &s) {
    // Skip jumps from teleportation, newly attached weapons, invalid poses or stale history.
    const float blade2=distanceSquared(s.base[1],s.tip[1]);
    return blade2>.01f && blade2<512.f*512.f && distanceSquared(s.base[0],s.base[1])<72.f*72.f &&
           distanceSquared(s.tip[0],s.tip[1])<4.f*blade2+64.f*64.f &&
           distanceSquared(s.base[0],s.tip[0])<512.f*512.f;
}
inline int lifetime(const Parameters &p,int moveMs) {
    return (int)clamp((moveMs*p.pct(LengthOption))+p.data[PersistenceOption],16.f,550.f);
}
inline void sample(const Sweep &s,float u,float v,vec3_t out) {
    vec3_t axis;
    for (int i=0;i<3;++i)
        axis[i]=mix(s.tip[0][i]-s.base[0][i],s.tip[1][i]-s.base[1][i],u);
    const float interpolated=std::sqrt(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]);
    const float length=mix(std::sqrt(distanceSquared(s.tip[0],s.base[0])),
                           std::sqrt(distanceSquared(s.tip[1],s.base[1])),u);
    const float scale=interpolated>.25f*length && interpolated>0.f ? length/interpolated : 1.f;
    for (int i=0;i<3;++i)
        out[i]=mix(s.base[0][i],s.base[1][i],u)+axis[i]*scale*v;
}
inline int pieces(const Parameters &p,int budget) {
    return 1+(int)((1+p.data[QualityOption])*clamp((float)budget,0,100)*.01f);
}
template<class Submit>
void draw(const Sweep &s,const Parameters &p,int age,int life,int born,int interval,
          int budget,int material,int distortion,Submit submit) {
    if (age<0 || age>=life || life<=0 || !material || !p.data[OpacityOption] || !continuous(s)) return;
    const int style=p.data[StyleOption];
    const bool water=style==Water, fire=style==Flame;
    const bool elemental=style==Lightning || style==Electrical || fire || water;
    const int flow=p.data[WaterFlowOption];
    const float primaryRGB[3]={(float)p.data[PrimaryROption],(float)p.data[PrimaryGOption],(float)p.data[PrimaryBOption]};
    vec3_t fluid;
    if (water) ST_WaterTint(p.data[WaterColorOption],s.bladeRGB,primaryRGB,fluid);
    if (fire) {
        for(int c=0;c<3;++c) fluid[c]=p.data[SyncOption]?s.bladeRGB[c]:primaryRGB[c];
        if (p.data[SyncOption] && fluid[0]+fluid[1]+fluid[2]<1.f) fluid[0]=fluid[1]=fluid[2]=184;
        ST_FlameTint(fluid);
    }
    const int lod=pieces(p,budget);
    const float fade=1.f-(float)age/life, glow=p.pct(GlowOption), opacity=p.pct(OpacityOption);
    const float width=p.pct(WidthOption), density=p.pct(DensityOption);
    const float speed=p.pct(SpeedOption), blend=p.pct(GradientOption);
    const float step=clamp((float)interval,1,80)*.009f*speed;
    const float phase=(born%1000000)*.009f*speed-step;
    const unsigned seed=hash((unsigned)born ^ (unsigned)(int)(s.base[1][2]*11.f));
    const float floor=1.f-width;
    // White glints sit on the crest. Heat shifts a red flame toward gold,
    // without adding the same white wash to every overlapping strand.
    auto elementTint=[&](int c,float gradient,float heat){
        const bool custom=water?p.data[WaterColorOption]==8:!p.data[SyncOption];
        const float target=custom?(float)p.data[SecondaryROption+c]:water?255.f:fluid[c];
        const float base=mix(fluid[c],target,custom?gradient:gradient*.17f);
        const bool warm=fire && fluid[0]>fluid[1]*1.5f && fluid[0]>fluid[2]*2.f;
        const float hot=warm?(c==2?48.f:c==1?202.f:255.f):255.f;
        return mix(base,hot,clamp(heat*(.32f+.64f*glow),0.f,1.f));
    };
    auto band=[&](float u0,float u1,float low0,float high0,float low1,float high1,
                  float alpha,float heat,int shader,bool ribbon=false) {
        // Subdivide wide turns; a rotating blade tip traces an arc around its hilt.
        const int spans=style==Classic || ribbon?1:(int)clamp(std::ceil((u1-u0)*clamp(interval/10.f,1.f,(float)lod)),1.f,(float)lod);
        for (int span=0;span<spans;++span) {
        const float a=float(span)/spans,b=float(span+1)/spans;
        polyVert_t q[4]={};
        const float u[]={mix(u0,u1,a),mix(u0,u1,a),mix(u0,u1,b),mix(u0,u1,b)};
        const float v[]={mix(low0,low1,a),mix(high0,high1,a),mix(high0,high1,b),mix(low0,low1,b)};
        for (int n=0;n<4;++n) {
            const float h=clamp(v[n],0,1);
            sample(s,u[n],floor+width*h,q[n].xyz);
            const float timeFade=clamp(1.f-(age+(1.f-u[n])*interval)/life,0.f,1.f);
            const float energy=timeFade*timeFade*(3.f-2.f*timeFade);
            // Traverse the center of a radial texture across the ribbon width.
            q[n].st[0]=style==Classic?1.f-timeFade:.5f;
            q[n].st[1]=ribbon?(n==1 || n==2?.99f:.01f):style==Classic?1.f-h:.24f+.52f*h;
            float gradient=blend*clamp(.78f*h+.22f*(1.f-fade),0,1);
            for (int c=0;c<3;++c) {
                if (fire || water) {
                    const float color=elementTint(c,gradient,heat);
                    q[n].modulate[c]=(unsigned char)clamp(color*energy*opacity*alpha,0,255);
                    continue;
                }
                const float primary=p.data[SyncOption]?s.bladeRGB[c]:(float)p.data[PrimaryROption+c];
                const float secondary=(float)p.data[SecondaryROption+c];
                float value=mix(primary,secondary,elemental && p.data[SyncOption]?gradient*.24f:gradient);
                if (elemental && p.data[SyncOption] && s.bladeRGB[0]+s.bladeRGB[1]+s.bladeRGB[2]<1.f) value=182;
                const float tint=mix(value,255.f,heat*glow*.44f);
                q[n].modulate[c]=(unsigned char)clamp(tint*energy*opacity*alpha,0,255);
            }
            q[n].modulate[3]=(unsigned char)clamp(255.f*opacity*fade*alpha,0,255);
        }
        submit(shader,q);
        }
    };
    auto wave=[](float angle){return .5f+.5f*std::sin(angle);};
    if (style==Classic) { band(0,1,0,1,0,1,1,0,material); return; }
    if (style==Smooth || style==Cinematic || style==CustomGradient) {
        const int rows=style==Cinematic?2:lod+1;
        for (int n=0;n<rows;++n) {
            const float a=(float)n/rows,b=(float)(n+1)/rows;
            const float k=style==Cinematic?.4f+.55f*b:style==CustomGradient?.88f:.32f+.62f*b;
            band(0,1,a,b,a,b,k,style==Smooth?.17f*b:0.f,material);
        }
        if (glow>0) band(0,1,.92f,1,.92f,1,glow,.65f,material);
    } else if (style==Particle || style==Fractured) {
        const int count=(int)((2+lod*2)*density);
        for (int n=0;n<count;++n) {
            const float u=unit(seed+n*7)*.78f, h=unit(seed+n*7+1)*.91f;
            const float length=style==Fractured?.12f+.2f*unit(seed+n*7+2):.045f+.05f*unit(seed+n*7+2);
            const float height=style==Fractured?.07f:.025f;
            band(u,clamp(u+length,0,1),h,h+height,h+.018f,h+height+.018f,.95f,.6f,material);
        }
    } else if (style==Holographic) {
        const int count=3+lod;
        for (int n=0;n<count;++n) {
            const float h=(n+.24f*wave(phase))/count;
            band(0,1,h,h+.44f/count,h,h+.44f/count,.43f+.5f*wave(phase+n),.52f,material);
        }
    } else if (elemental) {
        // Use absolute sweep time at both ends, so adjacent slices join even
        // at different frame rates. The wider pass carries the colored aura.
        auto strand=[&](float a,float b,float h0,float h1,float r0,float r1,float intensity,float heat) {
            band(a,b,h0-r0,h0+r0,h1-r1,h1+r1,intensity,heat,material,true);
        };
        const bool flame=style==Flame;
        strand(0,1,.60f,.60f,.49f,.49f,water?.17f+.08f*flow:flame?.30f:.24f,.04f);
        // Spend detail near the leading edge. On older, dimmer slices
        // preserve the continuous crest and strip away fine spray first.
        const int intervalMs=interval<3?3:interval;
        const bool distant=(water || flame) && (age*2>=life || age>=6*intervalMs);
        const bool full=!distant && age<3*intervalMs;
        const int count=water?(distant?1:!full || lod<2?2:2+flow):
            flame?(distant?1:full && lod>=3?4:2):(style==Lightning && lod>=2?2:1);
        const float end=phase+step;
        for (int k=0;k<count;++k) {
            if (water) {
                // The wave, its rim and the thinner secondary filaments
                // share the same phase at the seam of successive sweeps.
                const float phi=k*2.407f;
                auto crest=[&](float t) {
                    return .88f-.166f*k+(.035f+.012f*flow)*std::sin(2.12f*t+phi)
                         +.022f*std::sin(6.3f*t+phi)-.086f*(1.f-fade);
                };
                auto breadth=[&](float t){return (.072f+.028f*flow)*(.67f+.5f*wave(t*3.7f+phi));};
                const float a=crest(phase),b=crest(end),r=breadth(phase),d=breadth(end);
                strand(0,1,a,b,r,d,k?.44f:.74f,.06f);
                strand(0,1,a+r*.31f,b+d*.31f,.013f,.013f,k?.72f:1.3f,k?.56f:1.18f);
                if (full && k==0 && flow>0 && lod>1) {
                    const float foam=.92f+.43f*wave(phase*17.f);
                    strand(0,1,a-r*.48f,b-d*.48f,.019f,.008f,foam,.94f);
                }
            } else if (flame) {
                auto curl=[&](float t) {
                    return .13f+.73f*(k+.5f)/(lod>=3?4:2)+.08f*std::sin(3.8f*t+k*1.7f)
                         +.037f*std::sin(9.4f*t+k)+.046f*(1.f-fade);
                };
                auto size=[&](float t){return .044f+.135f*wave(t*4.3f+k*2.7f);};
                const float a=curl(phase),b=curl(end),r=size(phase),d=size(end);
                strand(0,1,a,b,r,d,.63f,.07f);
                strand(0,1,a,b,r*.24f,d*.24f,1.13f,.86f);
            } else {
                // Broken, branching filaments follow the swing. A deterministic
                // knot sequence keeps the path independent of the video rate.
                auto arc=[&](float t) {
                    const float x=t*(style==Lightning?7.3f:5.2f);
                    const int knot=(int)std::floor(x);
                    const unsigned id=(unsigned)knot+91u*k;
                    return .41f+.31f*k+.11f*std::sin(t*1.9f+k)
                         +.27f*(mix(unit(id),unit(id+1),x-knot)-.5f);
                };
                const float a=arc(phase),b=arc(end);
                const float r=style==Lightning?.015f:.011f;
                strand(0,1,a,b,r*5,r*5,.27f+.47f*glow,.15f);
                strand(0,1,a,b,r,r,1.55f,1.3f);
                if (unit(seed+47+k)<density*.55f) {
                    const float mid=(a+b)*.5f+(k?-.11f:.11f);
                    strand(0,.56f,a,mid,r*.82f,r*.55f,1.02f,1.3f);
                    strand(.56f,1,mid,mid+(k?.031f:-.031f),r*.55f,.001f,.8f,.95f);
                }
            }
        }
        strand(0,1,.962f,.962f,.037f,.037f,.45f+.64f*glow,1.05f);
        if(distant) return;
    } else {
        const int strands=style==Ethereal?2:3;
        const int cuts=1+lod;
        if (style==Plasma || style==Distortion)
            band(0,1,.05f,.98f,.05f,.98f,style==Distortion?.56f:.22f,.06f,
                 style==Distortion && distortion?distortion:material);
        for (int strand=0;strand<strands;++strand) {
            for (int j=0;j<cuts;++j) {
                const float a=(float)j/cuts,b=(float)(j+1)/cuts;
                auto height=[&](float u) {
                    const float t=phase+u*step;
                    switch (style) {
                    case Plasma: return .12f+.24f*strand+.14f*wave(2.f*t+strand);
                    case Ethereal: return .2f+.36f*strand+.15f*wave(.7f*t+strand*2.f);
                    default: return .2f+.22f*strand+.08f*wave(t+strand);
                    }
                };
                const float h0=height(a),h1=height(b);
                const float thickness=style==Plasma?.10f:.04f;
                band(a,b,h0,h0+thickness,h1,h1+thickness,style==Ethereal?.49f:.92f,.72f,material);
            }
        }
    }
    // Release droplets / embers into world space from the recorded arc.
    // Use a distance-based budget so high frame rates don't flood the scene.
    if (fire || water) {
        const float travel=std::sqrt(distanceSquared(s.tip[0],s.tip[1]));
        const float rate=density*(water?(flow==0?.06f:flow==1?.34f:.58f):.32f);
        const int count=(int)clamp(travel*rate+unit(seed+95),0.f,(float)(lod+1));
        const float t=age*.001f, gain=opacity*fade*fade;
        vec3_t radial,along;
        VectorSubtract(s.tip[1],s.base[1],radial);
        VectorSubtract(s.tip[1],s.tip[0],along);
        const float reach=std::sqrt(distanceSquared(s.tip[1],s.base[1]));
        for(int c=0;c<3;++c) radial[c]/=reach;
        float projection=0;
        for(int c=0;c<3;++c) projection+=radial[c]*along[c];
        float len=0;
        for(int c=0;c<3;++c) {along[c]-=projection*radial[c];len+=along[c]*along[c];}
        if(len<.0001f) return;
        for(int c=0;c<3;++c) along[c]/=std::sqrt(len);
        for(int j=0;j<count;++j) {
            const unsigned id=seed+23*j;
            const float r=.12f+.21f*unit(id+2), throwSpeed=6.f+unit(id+3)*26.f;
            const float lift=water?15.f+unit(id+4)*20.f:18.f+unit(id+4)*35.f;
            vec3_t pos;
            sample(s,unit(id+1),1.f-width*(water?.24f:.66f)*unit(id+5),pos);
            polyVert_t q[4]={};
            for (int n=0;n<4;++n) {
                const float across=n==1 || n==2?1.f:-1.f,up=n>=2?1.f:-1.f;
                q[n].st[0]=water?(up+1.f)*.5f:.5f;
                q[n].st[1]=(across+1.f)*.5f;
                for (int c=0;c<3;++c) {
                    q[n].xyz[c]=pos[c]+along[c]*(r*across+t*throwSpeed*.42f)+
                        radial[c]*(r*up*(water?1.28f:2.6f)+t*throwSpeed);
                    q[n].modulate[c]=(unsigned char)clamp(elementTint(c,blend,water?1.25f:.92f)*gain*(water||n>1?1.65f:.04f),0,255);
                }
                q[n].xyz[2]+=t*(lift-(water?145.f:20.f)*t);
                q[n].modulate[3]=255;
            }
            submit(material,q);
        }
        return;
    }
    if (density>0 && style!=Particle && style!=Fractured && style!=CustomGradient) {
        const int specks=(int)(density*lod);
        for (int n=0;n<specks;++n) {
            const float u=.92f*unit(seed+33+n*2),v=.94f*unit(seed+34+n*2);
            band(u,u+.06f,v,v+.025f,v,v+.025f,.7f,.9f,material);
        }
    }
}
}
#endif
