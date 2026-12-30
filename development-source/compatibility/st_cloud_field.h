// Shared by the sky pass, wet surfaces, and shadow receivers. A scene owns a
// value snapshot so queued sky draws never sample cvars from a later scene.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

struct STCloudField {
    bool active, replaceSky, shadows, volume, scattering, storm;
    int detail;
    unsigned seed;
    float cover, density, fog, drift[2], sun[3], light[3];
};

namespace stcloud {
inline float saturate(float x) { return std::max(0.f, std::min(1.f, x)); }
inline float smooth(float x) { x = saturate(x); return x*x*(3.f-2.f*x); }
inline float mix(float a, float b, float t) { return a + (b-a)*t; }
inline float lattice(int x, int y, int z, unsigned seed) {
    uint32_t n = uint32_t(x)*0x1f123bb5u ^ uint32_t(y)*0x59279addu ^ uint32_t(z)*0xcc9e2d51u ^ seed;
    n ^= n >> 16; n *= 0x7feb352du; n ^= n >> 15; n *= 0x846ca68bu; n ^= n >> 16;
    return float(n >> 8) / 16777216.f;
}
inline float noise(float x, float y, float z, unsigned seed) {
    int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
    float u = smooth(x-ix), v = smooth(y-iy), w = smooth(z-iz);
    float rows[2];
    for (int k=0; k<2; ++k) {
        float a = mix(lattice(ix,iy,iz+k,seed), lattice(ix+1,iy,iz+k,seed), u);
        float b = mix(lattice(ix,iy+1,iz+k,seed), lattice(ix+1,iy+1,iz+k,seed), u);
        rows[k] = mix(a,b,v);
    }
    return mix(rows[0], rows[1], w);
}
inline float density(const STCloudField &f, float x, float y, float h) {
    if (f.cover<=0.f || f.density<=0.f) return 0.f;
    x=(x-f.drift[0])*.00048f; y=(y-f.drift[1])*.00048f;
    float n=.66f*noise(x,y,h*.85f,f.seed)+.25f*noise(2.23f*x,2.23f*y,1.9f*h,f.seed+17u)
            +.09f*noise(6.1f*x,6.1f*y,3.2f*h,f.seed+91u);
    return smooth((n-(.88f-.75f*f.cover))*4.2f) * f.density;
}
struct Sample { float rgb[3], alpha; };
inline Sample sample(const STCloudField &f, const float *eye, const float *dir) {
    Sample out{};
    if (!f.active) return out;
    float z=saturate(dir[2]);
    float haze=std::exp(-3.8f*z), solar=saturate(dir[0]*f.sun[0]+dir[1]*f.sun[1]+dir[2]*f.sun[2]);
    const float daylight=saturate(.35f+.75f*f.sun[2]);
    float horizon[3]={.58f,.66f,.74f}, zenith[3]={.23f,.41f,.62f};
    float airAlpha = f.replaceSky ? 1.f : f.scattering ? (.10f+.26f*f.fog)*haze : 0.f;
    float cloudAlpha=0.f, lit=0.f;
    if (dir[2]>-.13f && f.cover>0.f && f.density>0.f) {
        // Intersect a shallow curved layer. A finite horizon also keeps tangent
        // rays stable when a camera crosses the horizontal plane.
        const float rayZ=std::sqrt(z*z+.0324f);
        const int steps = f.volume ? 3+2*f.detail : 1;
        const float vertical=f.volume ? 1.65f : 1.30f;
        for (int i=0; i<steps; ++i) {
            float h=(i+.5f)/steps, distance=(1800.f+760.f*h)/rayZ;
            float x=eye[0]+dir[0]*distance, y=eye[1]+dir[1]*distance;
            float d=density(f,x,y,h);
            if (d<.001f) continue;
            float extinction = d * vertical / (steps*std::sqrt(rayZ));
            if (f.volume) extinction *= std::sin(3.14159265f*h)*1.57f;
            float optical=(1.f-cloudAlpha)*(1.f-std::exp(-extinction));
            float shadow=f.volume ? density(f,x+f.sun[0]*330.f,y+f.sun[1]*330.f,std::min(1.f,h+.23f)) : d;
            lit+=optical*(.78f+.20f*h-.30f*shadow+.14f*solar);
            cloudAlpha+=optical;
        }
        float edge=smooth((dir[2]+.13f)*6.f);
        lit*=edge; cloudAlpha*=edge;
    }
    out.alpha=cloudAlpha+(1.f-cloudAlpha)*airAlpha;
    if (out.alpha<=0.f) return out;
    for (int i=0; i<3; ++i) {
        float air=mix(zenith[i],horizon[i],haze)*(.48f+.52f*daylight);
        if (f.scattering) air+=(i==0 ? .15f : i==1 ? .09f : .035f)*std::pow(solar,12.f)*haze;
        float cloud=(f.storm ? .62f+.035f*i : .91f+.025f*i)*lit;
        out.rgb[i]=saturate(f.light[i]*(cloud+air*airAlpha*(1.f-cloudAlpha))/out.alpha);
    }
    return out;
}
inline float shadow(const STCloudField &f, const float *p) {
    if (!f.active || !f.shadows || f.sun[2]<=.04f) return 0.f;
    const float distance=2180.f/std::sqrt(f.sun[2]*f.sun[2]+.0324f);
    return density(f,p[0]+distance*f.sun[0],p[1]+distance*f.sun[1],.5f);
}
}
