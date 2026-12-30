#ifndef ST_SETUP_SECTIONS_H
#define ST_SETUP_SECTIONS_H

#include <cstring>
#include <initializer_list>

namespace setupSections {
enum Page {
    Display, Lighting, Shadows, Weather, Atmosphere, Environment, Lens, Details, CharacterFx, Textures, Performance,
    Volume, Playback, GameSounds,
    Hud, Chat, Portrait, Crosshair, Training, Appearance, Language, Console, Diagnostics,
    Player, Combat, Movement, Duels,
    Connection, Downloads, SharedWeather, HostWeather, Capture, Stream, Spectator, Framing, Smoothing, Perspective,
    PageCount
};
struct Section { int tab; const char *label; };
static const Section pages[] = {
    {0,"Display"}, {0,"Lighting"}, {0,"Shadows"}, {0,"Dynamic weather"}, {0,"Atmosphere"},
    {0,"Environment effects"}, {0,"Lens effects"}, {0,"Character details"}, {0,"Character effects"}, {0,"Textures"}, {0,"Performance"},
    {1,"Volume"}, {1,"Playback"}, {1,"Game sounds"},
    {2,"HUD"}, {2,"Chat box"}, {2,"Portraits"}, {2,"Crosshair"}, {2,"Training aids"}, {2,"Appearance"},
    {2,"Language"}, {2,"Console"}, {2,"Diagnostics"},
    {3,"Players"}, {3,"Combat effects"}, {3,"Movement"}, {3,"Private duels"},
    {4,"Connection"}, {4,"Downloads"}, {4,"Shared weather"}, {4,"Host weather"}, {5,"Capture"}, {5,"Streamer mode"}, {5,"Spectating"},
    {6,"Framing"}, {6,"Smoothing"}, {6,"Field of view"}
};
static_assert(sizeof(pages)/sizeof(pages[0]) == PageCount, "Every Setup section needs a title");

inline bool among(const char *text, std::initializer_list<const char *> options) {
    for (const char *option : options) if (!std::strcmp(text, option)) return true;
    return false;
}

// Catalog tabs also establish ownership (e.g. camera preview and network policy).
// Navigation can move a control without changing who saves or previews it.
inline Page page(const ssSetting_t &s) {
    const char *n = s.name, *g = s.group;
    if (!std::strcmp(g,"Dynamic weather") || among(n,{"r_stWeather","r_stWeatherDetail"})) return Weather;
    if (!std::strcmp(g,"Atmospheric effects")) return Atmosphere;
    if (!std::strcmp(g,"Environment effects")) return Environment;
    if (!std::strcmp(g,"Lens effects")) return Lens;
    if (!std::strcmp(g,"Character effects")) return CharacterFx;
    if (!std::strcmp(g,"Performance")) return Performance;
    if (!std::strcmp(g,"Host weather")) return HostWeather;
    if (!std::strcmp(g,"Shadows") || among(n,{"cg_shadows","r_sunShadows","r_shadowMapSize","r_stShadowStrength","r_ssao"})) return Shadows;
    if (among(n,{"com_maxfps","r_ext_multisample","r_colorbits","r_stVulkanHDR","r_stHDRPeak","r_stHDRPaperWhite"})) return Display;
    if (among(n,{"r_enhancedModels","r_vbo_models","r_lodbias","r_stModelMotion","r_stHairMotion"})) return Details;
    if (among(n,{"cg_drawFPS","cg_lagometer","st_netStats"})) return Diagnostics;
    if (among(n,{"cl_allowDownload"})) return Downloads;
    if (among(n,{"cg_teamChatsOnly"})) return Chat;
    if (among(n,{"st_menuLanguage","se_language"})) return Language;
    if (among(n,{"cg_marks"})) return Combat;
    if (among(n,{"st_notifications"})) return Appearance;
    if (among(n,{"r_parallaxmapping","r_genNormalMaps","r_ext_max_anisotropy"})) return Textures;
    if (s.tab==0) {
        if (!std::strcmp(g,"Display")) return Display;
        if (!std::strcmp(g,"Quality")) return Textures;
        if (!std::strcmp(g,"Weather")) return Atmosphere;
        return Lighting;
    }
    if (s.tab==1) return !std::strcmp(g,"Volume") ? Volume : !std::strcmp(g,"Playback") ? Playback : GameSounds;
    if (s.tab==2) {
        if (!std::strcmp(g,"HUD")) return Hud;
        if (!std::strcmp(g,"Portraits")) return Portrait;
        if (!std::strcmp(g,"Appearance")) return Appearance;
        if (!std::strcmp(g,"Chat")) return Chat;
        if (!std::strcmp(g,"Translation")) return Language;
        if (!std::strcmp(g,"Console")) return Console;
        if (!std::strcmp(g,"Movement training")) return Training;
        if (!std::strcmp(g,"Private duels")) return Duels;
        return Crosshair;
    }
    if (s.tab==3) return !std::strcmp(g,"Visual effects") ? Combat : !std::strcmp(g,"Movement effects") ? Movement : Player;
    if (s.tab==4) return Connection;
    if (s.tab==5) return !std::strcmp(g,"Capture") ? Capture : !std::strcmp(g,"Spectator camera") ? Spectator : Stream;
    return !std::strcmp(g,"Perspective") ? Perspective : !std::strcmp(g,"Camera smoothing") ? Smoothing : Framing;
}

inline bool vulkanSettings(const char *renderer) {
    return !std::strcmp(renderer,"rd-vulkan");
}
inline bool supports(const ssSetting_t &s, const char *renderer) {
    const bool vk = vulkanSettings(renderer), rend2 = !std::strcmp(renderer,"rd-rend2");
    if (!std::strcmp(s.name,"r_colorbits")) return !vk; // GL pixel format; Vulkan chooses a swapchain format.
    if (s.dependency==1) return rend2;
    if (s.dependency==6) return rend2 || vk;
    if (s.dependency==7) return vk;
    return true;
}

// Subpages keep the common lighting controls visible at every supported resolution.
inline int lightingGroup(Page p, const char *name) {
    if (p==Shadows)
        return among(name,{"r_stShadowStrength","r_shadowFilter","r_stSunMode","cg_shadows"}) ? 1 : 0;
    if (among(name,{"r_dynamiclight","r_stBouncedLight","r_stRayBounce","r_stIndirectLight","r_stLampLights","r_stLampReach","r_stEmissionLight","r_stModelPixelLight"}))
        return 0;
    if (among(name,{"r_dlightMode","r_vertexLight","r_floatLightmap","r_deluxemapping","r_normalMapping",
                    "r_specularMapping","r_deluxeSpecular","r_cubemapping","r_cubemappingBounces","r_intensity"}))
        return 2;
    return 1;
}

inline bool lightingPercent(const char *name) {
    return among(name,{"r_stLampReach","r_stIndirectLight","r_stSunBrightness","r_stEmissionLight"});
}

inline bool worldSlider(const char *name) {
    for (const auto &s:ssSettings) {
        if (!std::strcmp(s.name,name) && s.kind==3 &&
            among(s.group,{"Dynamic weather","Atmospheric effects","Environment effects","Lens effects"})) return true;
    }
    return lightingPercent(name) || among(name,{"r_stSunHour","r_stShadowStrength","r_stShadowSoftness",
                                               "r_stShadowDistance","r_stAmbientFill","r_stDust","r_stFogDensity"});
}
// Retain the control IDs used by existing profiles, controller navigation and QA.
// Additional catalog rows live in separate ranges for edits, sliders, results and reset.
inline int controlId(int base,int index) {
    if (index<200) return base+index;
    const int range=base==2200?6000:base==2400?7000:base==2600?8000:9000;
    return range+index;
}
inline int controlIndex(int base,int id) {
    if (id>=base && id<base+200 && id-base<SS_COUNT) return id-base;
    const int range=base==2200?6000:base==2400?7000:base==2600?8000:9000;
    return id>=range+200 && id<range+SS_COUNT ? id-range : -1;
}
static_assert(SS_COUNT<1000,"Setup control ranges must fit the catalog");

inline const char *label(const ssSetting_t &s) {
    if (!std::strcmp(s.name,"r_dynamiclight")) return "Real-time lighting";
    if (!std::strcmp(s.name,"r_vertexLight")) return "Map lighting";
    if (!std::strcmp(s.name,"r_cubemapping")) return "Environment reflections";
    if (!std::strcmp(s.name,"r_cubemappingBounces")) return "Reflection bounces";
    if (!std::strcmp(s.name,"r_deluxemapping")) return "Directional lightmaps";
    if (!std::strcmp(s.name,"r_dlightMode")) return "Dynamic light quality";
    if (!std::strcmp(s.name,"r_fbo")) return "Post-processing";
    if (!std::strcmp(s.name,"r_bloom")) return "Bloom";
    if (!std::strcmp(s.name,"r_hdr")) return "HDR scene lighting";
    if (!std::strcmp(s.name,"r_floatLightmap")) return "HDR map lighting";
    if (!std::strcmp(s.name,"r_ssao")) return "Contact shading (SSAO)";
    if (!std::strcmp(s.name,"cg_lagometer")) return "Lagometer";
    if (!std::strcmp(s.name,"cg_shadows")) return "Character ground shadows";
    return s.label;
}
}
#endif
