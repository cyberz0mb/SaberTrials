// An optional renderer may fail without rewriting the user's selected renderer.
// The Vulkan-only import extension uses API 13. Existing OpenGL DLLs keep API 12.
#include <string>
#include <vector>
extern cvar_t *cvar_vars;

static std::string stActiveRenderer;
static std::string stForcedRenderer;
// Optional effects requested by a foreign cgame can be absent from a pure
// server's filesystem. Do not enqueue a mark that will replay every frame.
static decltype(refexport_t::AddPolyToScene) stSubmitPoly;
static decltype(refexport_t::AddDecalToScene) stSubmitDecal;
static bool stMissingPoly, stMissingDecal;
static void ST_SubmitPoly(qhandle_t shader,int n,const polyVert_t *verts,int count) {
    if (shader <= 0 || !verts || n < 3 || count <= 0) {
        if (!stMissingPoly) Com_DPrintf("Skipped unavailable polygon material (%d vertices, %d polygons).\n",n,count);
        stMissingPoly = true;
        return;
    }
    stSubmitPoly(shader,n,verts,count);
}
static void ST_SubmitDecal(qhandle_t shader,const vec3_t origin,const vec3_t dir,float angle,
                           float r,float g,float b,float a,qboolean fade,float radius,qboolean temporary) {
    if (shader <= 0 || !(radius > 0.f)) {
        if (!stMissingDecal) Com_DPrintf("Skipped unavailable decal material or empty decal.\n");
        stMissingDecal = true;
        return;
    }
    stSubmitDecal(shader,origin,dir,angle,r,g,b,a,fade,radius,temporary);
}
static void QDECL ST_PlayWeatherSizzle(const float *origin, unsigned variant, int volume) {
    if (!cls.soundRegistered || cls.state != CA_ACTIVE) return;
    const char *const clips[] = {"sound/weapons/saber/rainfizz1.mp3", "sound/weapons/saber/rainfizz2.mp3",
                                 "sound/weapons/saber/rainfizz3.mp3"};
    const sfxHandle_t sound = S_RegisterSound(clips[variant % 3]);
    if (sound) S_StartAmbientSound(origin, ENTITYNUM_WORLD, (unsigned char)Com_Clamp(0, 255, volume), sound);
}
static bool ST_IsOpenGLRenderer(const char *name) {
    return !Q_stricmp(name, "rd-vanilla") || !Q_stricmp(name, "rd-rend2");
}
static void QDECL ST_PlayWeatherThunder(const float *origin,unsigned variant,int volume) {
    if (!cls.soundRegistered || cls.state!=CA_ACTIVE) return;
    const char *const clips[]={"sound/ambience/thunder1.mp3","sound/ambience/thunder2.wav",
                               "sound/ambience/thunder3.wav","sound/ambience/thunder4.mp3"};
    const sfxHandle_t sound=S_RegisterSound(clips[variant%4]);
    if (sound) S_StartAmbientSound(origin,ENTITYNUM_WORLD,(unsigned char)Com_Clamp(0,255,volume),sound);
}
static const char *ST_FallbackRenderer() {
    const char *last = Cvar_VariableString("st_lastGoodRenderer");
    return ST_IsOpenGLRenderer(last) ? last : "rd-vanilla";
}
static void ST_RendererFailure(const char *reason, const char *fallback) {
    Cvar_Set("st_rendererError", reason);
    Com_Printf("Saber Trials: %s; using %s for this session. Saved graphics settings retained.\n",
        reason, fallback);
}
static refexport_t *ST_LoadRenderer(refimport_t *imports) {
    std::string requested = stForcedRenderer.empty() ? cl_renderer->string : stForcedRenderer;
    // Migrate profiles from the retired private preview, including on a graphics restart.
    if (!Q_stricmp(cl_renderer->string, "rd-solar")) {
        Cvar_Set("cl_renderer", "rd-vulkan");
        if (stForcedRenderer.empty()) requested = "rd-vulkan";
    }
    if (!Q_stricmp(requested.c_str(), "rd-vulkan")) requested = "rd-vulkan";
    std::vector<std::string> candidates = {requested};
    if (requested != ST_FallbackRenderer()) candidates.push_back(ST_FallbackRenderer());
    if (requested != "rd-vanilla" && candidates.back() != "rd-vanilla") candidates.push_back("rd-vanilla");
    for (size_t index = 0; index < candidates.size(); ++index) {
        const std::string &name = candidates[index];
        char path[MAX_OSPATH];
        Com_sprintf(path, sizeof(path), "%s_" ARCH_STRING DLL_EXT, name.c_str());
        rendererLib = Sys_LoadDll(path, qfalse);
        if (rendererLib) {
            auto api = (GetRefAPI_t)Sys_LoadFunction(rendererLib, "GetRefAPI");
            // Do not call an unrelated upstream Vulkan binary with our extended ABI.
            const bool vulkan = name == "rd-vulkan";
            if (api && (!vulkan || Sys_LoadFunction(rendererLib, "STVulkan_TryBeginRegistration"))) {
                refexport_t *exports = api(vulkan ? 13 : REF_API_VERSION, imports);
                if (exports) {
                    if (vulkan || name == "rd-rend2") {
                        using SetSizzle = void (QDECL *)(void (QDECL *)(const float *, unsigned, int));
                        auto connect = (SetSizzle)Sys_LoadFunction(rendererLib, "ST_SetWeatherSizzle");
                        if (connect) connect(ST_PlayWeatherSizzle);
                        auto thunder = (SetSizzle)Sys_LoadFunction(rendererLib, "ST_SetWeatherThunder");
                        if (thunder) thunder(ST_PlayWeatherThunder);
                    }
                    stMissingPoly = stMissingDecal = false;
                    if (exports->AddPolyToScene && exports->AddPolyToScene != ST_SubmitPoly) {
                        stSubmitPoly = exports->AddPolyToScene;
                        exports->AddPolyToScene = ST_SubmitPoly;
                    }
                    if (exports->AddDecalToScene && exports->AddDecalToScene != ST_SubmitDecal) {
                        stSubmitDecal = exports->AddDecalToScene;
                        exports->AddDecalToScene = ST_SubmitDecal;
                    }
                    stActiveRenderer = name;
                    Cvar_Set("st_activeRenderer", name.c_str());
                    return exports;
                }
            }
            Sys_UnloadDll(rendererLib);
            rendererLib = nullptr;
        }
        if (index + 1 < candidates.size())
            ST_RendererFailure(va("Could not load compatible renderer %s", name.c_str()), candidates[index + 1].c_str());
    }
    return nullptr;
}

static void ST_BeginRenderer() {
    while (stActiveRenderer == "rd-vulkan") {
        struct Saved { std::string name, value, pending; bool latched; };
        std::vector<Saved> settings;
        for (cvar_t *v = cvar_vars; v; v = v->next)
            if (!Q_stricmpn(v->name, "r_", 2))
                settings.push_back({v->name, v->string, v->latchedString ? v->latchedString : "", v->latchedString != nullptr});
        typedef qboolean (QDECL *TryBegin)(glconfig_t *, char *, int);
        auto begin = (TryBegin)Sys_LoadFunction(rendererLib, "STVulkan_TryBeginRegistration");
        char error[MAXPRINTMSG] = "Vulkan initialization entry point unavailable";
        if (begin && begin(&cls.glconfig, error, sizeof(error))) return;
        // The DLL has released partial Vulkan resources. Do not shut it down twice.
        re = nullptr;
        Sys_UnloadDll(rendererLib);
        rendererLib = nullptr;
        WIN_Shutdown();
        for (const auto &saved : settings) {
            Cvar_Set(saved.name.c_str(), saved.value.c_str());
            if (saved.latched) Cvar_SetSafe(saved.name.c_str(), saved.pending.c_str());
        }
        memset(&cls.glconfig, 0, sizeof(cls.glconfig));
        stForcedRenderer = ST_FallbackRenderer();
        ST_RendererFailure(error, stForcedRenderer.c_str());
        CL_InitRef();
        stForcedRenderer.clear();
    }
    re->BeginRegistration(&cls.glconfig);
    if (ST_IsOpenGLRenderer(stActiveRenderer.c_str()))
        Cvar_Set("st_lastGoodRenderer", stActiveRenderer.c_str());
}
