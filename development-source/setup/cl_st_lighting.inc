// Included in the native Setup owner. Automatic values use the same cvars that
// Manual edits, so handing control to the player does not swap or restore a preset.
#include "st_lighting_policy.h"
#include "sys/sys_public.h"

extern qboolean R_GetModeInfo(int *width,int *height,int mode);

namespace lighting {
static cvar_t *mode=nullptr, *swapInterval=nullptr;
static bool displayReady=false, review=true, wasAuto=false;
static unsigned active=0, pendingRestart=0;
static int lastServer=0, lastTarget=0, vram=0;
static std::string adapter;
static stLighting::FrameBudget budget;

static void initialize() {
    if (mode) return;
    struct stat profile{};
    const bool existing=!SS_Cvar("st_lightingMode") &&
        (stat(STC_Path(Q3CONFIG_CFG).c_str(), &profile)==0 ||
         stat(STC_Path("jampconfig.cfg").c_str(), &profile)==0 ||
         stat(FS_BuildOSPath(Cvar_VariableString("fs_homepath"),"base",Q3CONFIG_CFG), &profile)==0);
    mode=Cvar_Get("st_lightingMode","1",CVAR_ARCHIVE,"Automatic lighting and shadows, or manual control.");
    Cvar_CheckRange(mode,0,1,qtrue);
    if (existing) Cvar_SetSafe(mode->name,"0");
    // Ray-traced bounce used to be on by default, and profiles saved that. Turn it off
    // once; after that the player's own choice stays, in Auto and in Manual.
    if (!SS_Cvar("st_rayBounceOptIn")) {
        Cvar_Get("st_rayBounceOptIn","1",CVAR_ARCHIVE,"Ray-traced bounce is the player's own choice.");
        if (SS_Cvar("r_stRayBounce")) Cvar_SetSafe("r_stRayBounce","0");
    }
}

static int hardwareTier(int width,int height) {
    const std::string gpu=st_video::adapterKey(cls.glconfig.renderer_string);
    if (gpu!=adapter) {
        adapter=gpu;
        vram=st_video::dedicatedMiB(gpu);
    }
    const bool vulkan=setupSections::vulkanSettings(Cvar_VariableString("st_activeRenderer"));
    return st_video::recommend(gpu,vram,SDL_GetSystemRAM(),SDL_GetCPUCount(),
                               cls.glconfig.maxTextureSize,width,height,vulkan);
}

static bool writable(cvar_t *v) {
    return !v || !(v->flags & (CVAR_ROM|CVAR_INIT|CVAR_PROTECTED|CVAR_CHEAT|
                               CVAR_SYSTEMINFO|CVAR_SERVER_CREATED|CVAR_INTERNAL));
}

static bool managed(const char *name,const std::string &renderer) {
    const unsigned selected=stLighting::backend(renderer.c_str());
    for (const auto &s:stLighting::settings)
        if ((s.renderers & selected) && !Q_stricmp(s.name,name)) return true;
    return false;
}

// Keep the exact spelling in the profile when numeric values already match.
static bool matches(const char *value,const char *target) {
    char *end=nullptr;
    const double number=strtod(value,&end);
    return end!=value && !*end && fabs(number-atof(target))<0.00001;
}

static void stage(stc::Snapshot &values) {
    if (stc::get(values.vars,std::string("st_lightingmode"))!="1") return;
    const auto selected=stLighting::backend(stc::get(values.vars,std::string("cl_renderer")).c_str());
    int width=cls.glconfig.vidWidth, height=cls.glconfig.vidHeight;
    const int resolution=atoi(stc::get(values.vars,std::string("r_mode")).c_str());
    if (resolution==-1) {
        width=atoi(stc::get(values.vars,std::string("r_customwidth")).c_str());
        height=atoi(stc::get(values.vars,std::string("r_customheight")).c_str());
    } else if (resolution>=0) R_GetModeInfo(&width,&height,resolution);
    else if (resolution==-2 && Cvar_VariableIntegerValue("st_desktopWidth")>0 && Cvar_VariableIntegerValue("st_desktopHeight")>0) {
        width=Cvar_VariableIntegerValue("st_desktopWidth");
        height=Cvar_VariableIntegerValue("st_desktopHeight");
    }
    const int tier=hardwareTier(width,height);
    for (const auto &s:stLighting::settings) {
        if (!(s.renderers & selected) || !writable(SS_Cvar(s.name))) continue;
        auto &value=values.vars[stc::lower(s.name)];
        if (!matches(value.c_str(),s.values[tier])) value=s.values[tier];
    }
}

static void archive(cvar_t *v) {
    if (v && writable(v) && !(v->flags & CVAR_ARCHIVE)) {
        v->flags|=CVAR_ARCHIVE;
        cvar_modifiedFlags|=CVAR_ARCHIVE;
    }
}

static void apply(int tier,bool adaptive,bool allowRestart) {
    bool restart=false;
    for (const auto &s:stLighting::settings) {
        if (!(s.renderers & active) || (adaptive && !s.adaptive)) continue;
        auto *v=SS_Cvar(s.name);
        if (!writable(v)) continue;
        // cg_shadows belongs to cgame, which may not have started at the front end.
        if (!v && !strcmp(s.name,"cg_shadows")) v=Cvar_Get(s.name,"1",CVAR_ARCHIVE);
        if (!v || (adaptive && (v->flags & CVAR_LATCH))) continue;
        archive(v);
        if (matches(v->latchedString ? v->latchedString : v->string,s.values[tier])) continue;
        Cvar_SetSafe(s.name,s.values[tier]);
        const int index=SS_Index(s.name);
        if (!adaptive && (v->latchedString || (index>=0 && ssSettings[index].restart==1))) restart=true;
    }
    if (restart && allowRestart) {
        pendingRestart=active;
        // Process before a queued connect, demo or long startup config.
        Cbuf_ExecuteText(EXEC_INSERT,"vid_restart\n");
    }
}

static void frame(int now) {
    if (!mode || !displayReady || !cls.rendererStarted) return;
    if (!mode->integer) {
        wasAuto=false;
        pendingRestart=0;
        return;
    }
    if (ssRestoring || ssWaitingForVideo || ssDisplayTest.deadline) {
        budget.pause();
        return;
    }
    if (review || !wasAuto) {
        active=stLighting::backend(Cvar_VariableString("st_activeRenderer"));
        if (!active || !cls.glconfig.vidWidth || !*cls.glconfig.renderer_string) return;
        const int tier=hardwareTier(cls.glconfig.vidWidth,cls.glconfig.vidHeight);
        budget.reset(tier);
        swapInterval=SS_Cvar("r_swapInterval");
        // A driver may reject or clamp a requested value. Never start a
        // second automatic restart to chase it on the same renderer.
        const bool allowRestart=pendingRestart!=active;
        pendingRestart=0;
        apply(tier,false,allowRestart);
        review=false;
        wasAuto=true;
    }
    if (cls.state!=CA_ACTIVE || !cl.snap.valid || Key_GetCatcher() || clc.demoplaying ||
        *clc.downloadTempName || cl_paused->integer || com_minimized->integer || com_unfocused->integer) {
        budget.pause();
        return;
    }
    int target=com_maxfps->integer;
    const int refresh=cls.glconfig.displayFrequency>0 ? cls.glconfig.displayFrequency : 60;
    if (target<=0 || (swapInterval && swapInterval->integer && swapInterval->integer!=3 && target>refresh))
        target=refresh;
    target=Com_Clampi(1,240,target);
    if (cl.serverId!=lastServer || target!=lastTarget) {
        budget.pause();
        lastServer=cl.serverId;
        lastTarget=target;
    }
    if (budget.sample(static_cast<std::uint32_t>(now),target)) apply(budget.tier,true,false);
}
}
