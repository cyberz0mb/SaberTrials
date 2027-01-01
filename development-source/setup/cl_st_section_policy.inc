#include "cl_st_lighting.inc"
static const char *SS_EffectAdvice(int i) {
    const auto &s=ssSettings[i];
    const bool preset=!strcmp(s.name,"st_effectPreset");
    const bool quality=setupSections::among(s.name,{"r_stCloudQuality","r_stReflectionQuality","r_stLensQuality","r_stRainQuality","r_stSnowQuality"});
    if ((!quality && !preset) || !lighting::displayReady) return s.help;
    const int value=atoi(SS_Get(s.name).c_str());
    if (preset && value==7) return s.help;
    const int tier=lighting::hardwareTier(cls.glconfig.vidWidth,cls.glconfig.vidHeight);
    const int recommended=preset ? (tier==0?2:tier==1?4:6) : tier+1;
    if (value>recommended) return "Not recommended for your current hardware configuration. Enabling this feature may significantly reduce performance.";
    return s.help;
}

static bool SS_VulkanDraft() { return setupSections::vulkanSettings(SS_Get("cl_renderer").c_str()); }

static const char *SS_RendererRestriction(int i) {
    const auto &s=ssSettings[i];
    if (!setupSections::supports(s,SS_Get("cl_renderer").c_str())) return "Choose a renderer that supports this setting.";
    if (!strcmp(s.group,"Host weather") && cls.state>=CA_CONNECTED && !Cvar_VariableIntegerValue("sv_running"))
        return "Host a local game to change these server settings.";
    const std::string source=SS_Get("st_weatherSource");
    if (!strncmp(s.name,"st_",3) && strcmp(s.name,"st_weatherSource") &&
        setupSections::among(s.group,{"Dynamic weather","Environment effects","Atmospheric effects"}) &&
        (source=="3" || source=="4" || *Cvar_VariableString("st_wxSharedFeed")))
        return "The weather controller sets these conditions. Your local render quality stays editable.";
    if (SS_Get("st_lightingMode")=="1" && lighting::managed(s.name,SS_Get("cl_renderer")))
        return "Choose Manual to adjust this setting.";
    if (setupSections::among(s.name,{"r_stSunHour","r_stShadowStrength","r_stSunBrightness"}) && SS_Get("r_stSunMode")=="0")
        return "Choose Fixed or Cycle under Sun position.";
    const bool lampOption=setupSections::among(s.name,{"r_stLampReach","r_stEmissionLight","r_stLampShadows","r_stModelPixelLight"});
    if ((lampOption || !strcmp(s.name,"r_stLampLights") || !strcmp(s.name,"r_dlightMode")) && SS_Get("r_dynamiclight")=="0")
        return "Turn on Real-time lighting under Light sources.";
    if (lampOption && SS_Get("r_stLampLights")=="0")
        return "Turn on Emissive lamp lights under Lighting.";
    if (setupSections::among(s.name,{"r_stRayBounce","r_stIndirectLight"}) && SS_Get("r_stBouncedLight")=="0")
        return "Turn on Bounced light under Light sources.";
    if (!strcmp(s.name,"r_stShadowSoftness") && !SS_VulkanDraft() && SS_Get("r_shadowFilter")=="0")
        return "Choose Filtered or Extra samples under Sun shadow filtering.";
    if (setupSections::among(s.name,{"r_stShadowSoftness","r_stShadowDistance","r_shadowCascadeZFar","r_shadowMapSize","r_stSunShadowQuality"}) &&
        SS_Get("r_stActorSunShadows")=="0" && SS_Get(SS_VulkanDraft()?"r_stWorldSunShadows":"r_sunShadows")=="0")
        return "Turn on World sun shadows or Character sun shadows.";
    if (!strcmp(s.name,"r_cubemappingBounces") && SS_Get("r_cubemapping")=="0")
        return "Turn on Environment reflections.";
    if (SS_VulkanDraft()) {
        if (setupSections::among(s.name,{"r_bloom","r_dynamicglow","r_bloom_intensity","r_bloom_threshold","r_softSprites"}) && SS_Get("r_fbo")=="0")
            return "Turn on Post-processing under Sun & glow.";
        if (setupSections::among(s.name,{"r_bloom_intensity","r_bloom_threshold"}) && SS_Get("r_bloom")=="0")
            return "Turn on Bloom.";
    }
    if (!strcmp(s.name,"r_ext_texture_filter_anisotropic") && !SS_VulkanDraft() &&
        SS_Get("cl_renderer")==Cvar_VariableString("st_activeRenderer") &&
        SS_Cvar("r_ext_texture_filter_anisotropic_avail") && !Cvar_VariableValue("r_ext_texture_filter_anisotropic_avail"))
        return "Unavailable — your current graphics hardware or driver does not support this feature.";
    return "";
}

static void SS_StageRendererPreference(const char *name,const char *value) {
    if (!Q_stricmp(name,"cl_renderer")) {
        for (const auto &s:ssSettings) {
            if (setupSections::supports(s,value)) continue;
            const auto key=stc::lower(s.name);
            ssDraft.value.vars[key]=stc::get(ssDraft.base.vars,key);
        }
    } else if (SS_VulkanDraft() && !Q_stricmp(name,"r_motionBlur") && atoi(value)>0) {
        if (SS_Get("r_fbo")=="0") ssDraft.value.vars["r_fbo"]="1"; // motion blur works on the offscreen picture
    } else if (SS_VulkanDraft() && !Q_stricmp(name,"r_ext_texture_filter_anisotropic") && atoi(value)>0) {
        // GL takes a level in this field. Vulkan enables its sampler here and takes
        // the actual level in r_ext_max_anisotropy. The menu presents one choice.
        ssDraft.value.vars["r_ext_max_anisotropy"]=value;
    }
}

static void SS_ResetSection(int section) {
    if (section<0 || section>=setupSections::PageCount) return;
    for (int i=0;i<SS_COUNT;++i) {
        const auto &s=ssSettings[i];
        if (setupSections::page(s)!=section || !strcmp(s.name,"cl_renderer") || !strcmp(s.name,"st_lightingMode") ||
            !setupSections::supports(s,SS_Get("cl_renderer").c_str()) || *SS_ModRestriction(s.name)) continue;
        if (SS_Get("st_lightingMode")=="1" && lighting::managed(s.name,SS_Get("cl_renderer"))) continue;
        if ((CL_TrialsGame() && setupSections::among(s.name,{"st_personalChat","st_personalHud"})) ||
            (!CL_TrialsGame() && !strcmp(s.name,"st_hudStyle"))) continue;
        const auto protection=Cvar_Flags(s.name);
        if (protection!=CVAR_NONEXISTENT && (protection&(CVAR_ROM|CVAR_INIT|CVAR_CHEAT|CVAR_SYSTEMINFO|CVAR_SERVER_CREATED|CVAR_INTERNAL))) continue;
        if (protection!=CVAR_NONEXISTENT && (protection&CVAR_PROTECTED) && Q_stricmp(s.name,"st_menuTheme")) continue;
        ssDraft.value.vars[stc::lower(s.name)]=SS_Default(i);
    }
}
