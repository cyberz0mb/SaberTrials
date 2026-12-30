#pragma once

#include <cstdint>
#include <cstring>

namespace stLighting {
enum Backend : unsigned { Vanilla=1, Rend2=2, Vulkan=4, Enhanced=Rend2|Vulkan, All=Vanilla|Enhanced };
enum Tier { Performance, Balanced, Quality };

inline unsigned backend(const char *name) {
    if (!std::strcmp(name,"rd-vanilla")) return Vanilla;
    if (!std::strcmp(name,"rd-rend2")) return Rend2;
    if (!std::strcmp(name,"rd-vulkan")) return Vulkan;
    return 0;
}

struct Setting {
    const char *name;
    unsigned renderers;
    const char *values[3];
    bool adaptive=false;
};

// Only controls marked adaptive may change in response to frame times during a match.
static const Setting settings[]={
    {"r_dynamiclight", All, {"1","1","1"}},
    {"r_dynamicglow", All, {"0","1","1"}},
    {"r_vertexLight", All, {"0","0","0"}},
    {"r_intensity", All, {"1","1","1"}},
    {"cg_shadows", All, {"1","1","3"}, true},
    {"r_dlightMode", Enhanced, {"0","1","2"}, true},
    {"r_stRayBounce", Vulkan, {"0","1","1"}, true},
    {"r_stBouncedLight", Enhanced, {"1","1","1"}},
    {"r_stIndirectLight", Enhanced, {"1","1","1"}},
    {"r_stLampLights", Enhanced, {"1","1","1"}},
    {"r_stLampReach", Enhanced, {"2","4","4"}},
    {"r_stEmissionLight", Enhanced, {"1","1","1"}},
    {"r_stSunBrightness", Enhanced, {"1","1","1"}},
    {"r_stAmbientFill", Enhanced, {"0.025","0.025","0.025"}},
    {"r_stLampShadows", Enhanced, {"0","1","1"}},
    {"r_stModelPixelLight", Enhanced, {"0","1","1"}},
    {"r_stActorSunShadows", Enhanced, {"1","1","1"}},
    {"r_stWorldSunShadows", Vulkan, {"1","1","1"}},
    {"r_stSunShadowQuality", Vulkan, {"0","1","3"}},
    {"r_stShadowSoftness", Enhanced, {"30","55","75"}},
    {"r_stShadowDistance", Vulkan, {"768","1536","3072"}},
    {"r_shadowCascadeZFar", Rend2, {"2048","3072","6144"}},
    {"r_shadowFilter", Rend2, {"1","1","2"}},
    {"r_stShadowStrength", Enhanced, {"38","48","55"}},
    {"r_fbo", Vulkan, {"1","1","1"}},
    {"r_bloom", Vulkan, {"0","1","1"}},
    {"r_bloom_threshold", Vulkan, {"0.82","0.82","0.82"}},
    {"r_bloom_intensity", Vulkan, {"0.07","0.08","0.10"}},
    {"r_sunShadows", Rend2, {"1","1","1"}},
    {"r_shadowMapSize", Rend2, {"512","1024","4096"}},
    {"r_ssao", Rend2, {"0","0","0"}},
    {"r_drawSunRays", Rend2, {"0","1","1"}},
    {"r_normalMapping", Rend2, {"0","1","1"}},
    {"r_specularMapping", Rend2, {"0","1","1"}},
    {"r_cubemapping", Rend2, {"0","0","1"}},
    {"r_hdr", Rend2, {"0","1","1"}},
    {"r_tonemap", Rend2, {"0","1","1"}},
    {"r_autoexposure", Rend2, {"0","1","1"}},
};

// Evaluate consecutive windows of ordinary gameplay. A single hitch, a menu,
// or an idle background window must never downgrade lighting.
struct FrameBudget {
    int ceiling=Balanced, tier=Balanced;
    unsigned slowWindows=0, steadyWindows=0, count=0, elapsed=0, slow=0, offTarget=0;
    std::uint32_t last=0;
    bool started=false;

    void pause() {
        started=false;
        slowWindows=steadyWindows=count=elapsed=slow=offTarget=0;
    }
    void reset(int hardwareTier) {
        ceiling=tier=hardwareTier;
        pause();
    }
    bool sample(std::uint32_t now,int fps) {
        const auto interval=now-last;
        last=now;
        if (!started || interval>250 || fps<=0) {
            pause();
            started=true;
            return false;
        }
        ++count;
        elapsed+=interval;
        slow+=interval*fps>1350;
        offTarget+=interval*fps>1150;
        if (elapsed<4000) return false;
        if (slow*2<count) slowWindows=0;
        else if (slowWindows<3) ++slowWindows;
        if (offTarget*10>count) steadyWindows=0;
        else if (steadyWindows<8) ++steadyWindows;
        count=elapsed=slow=offTarget=0;
        const int previous=tier;
        if (slowWindows>=3 && tier>Performance) --tier;
        else if (steadyWindows>=8 && tier<ceiling) ++tier;
        if (tier!=previous) slowWindows=steadyWindows=0;
        return previous!=tier;
    }
};
}
