static cvar_t *ssFogPreview;
static bool ssHasLivePreview;
static void SS_PublishEffectPreview(const char *key) {
    static cvar_t *name=Cvar_Get("st_wxPreviewKey","",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
    static cvar_t *value=Cvar_Get("st_wxPreviewValue","0",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
    static cvar_t *settings=Cvar_Get("st_wxDraftSettings","",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
    char changes[MAX_INFO_STRING]={};
    if (ssOpened && key && key[0] && (Key_GetCatcher()&KEYCATCH_UI)) {
        for (const auto &s:ssSettings) {
            if (!setupSections::among(s.group,{"Dynamic weather","Atmospheric effects","Environment effects","Lens effects"})) continue;
            const auto saved=stc::lower(s.name);
            const auto draft=stc::get(ssDraft.value.vars,saved);
            if (draft!=stc::get(ssDraft.base.vars,saved)) Info_SetValueForKey(changes,s.name,draft.c_str());
        }
    }
    if (strcmp(changes,settings->string)) Cvar_Set(settings->name,changes);
    const int i=(ssOpened && key && (Key_GetCatcher()&KEYCATCH_UI))?SS_Index(key):-1;
    const bool active=i>=0 && ssSettings[i].kind==3 && setupSections::worldSlider(ssSettings[i].name);
    const std::string draft=active?SS_Get(ssSettings[i].name):"0";
    if (draft!=value->string) Cvar_Set(value->name,draft.c_str());
    key=active?ssSettings[i].name:"";
    if (strcmp(name->string,key)) Cvar_Set(name->name,key);
}

static void SS_PublishWorldPreview(bool enabled) {
    static struct {
        const char *name, *preview;
        cvar_t *transport;
    } values[] = {
        {"r_stSunMode","st_setupSunModePreview"}, {"r_stSunHour","st_setupSunHourPreview"},
        {"r_stShadowStrength","st_setupShadowStrengthPreview"}, {"r_stDust","st_setupDustPreview"},
        {"r_stLampLights","st_setupLampLightsPreview"}, {"r_stLampReach","st_setupLampReachPreview"},
        {"r_stLampShadows","st_setupLampShadowsPreview"}, {"r_stModelPixelLight","st_setupModelPixelLightPreview"},
        {"r_stRayBounce","st_setupRayBouncePreview"},
        {"r_stBouncedLight","st_setupBouncedLightPreview"}, {"r_stIndirectLight","st_setupIndirectLightPreview"},
        {"r_stSunBrightness","st_setupSunBrightnessPreview"}, {"r_stAmbientFill","st_setupAmbientFillPreview"},
        {"r_stEmissionLight","st_setupEmissionLightPreview"}, {"r_stShadowSoftness","st_setupShadowSoftnessPreview"},
        {"r_stShadowDistance","st_setupShadowDistancePreview"}, {"r_stActorSunShadows","st_setupActorSunShadowsPreview"},
        {"r_stWorldSunShadows","st_setupWorldSunShadowsPreview"}
    };
    enabled=enabled && ssOpened && (Key_GetCatcher() & KEYCATCH_UI);
    const bool rend2=!Q_stricmp(Cvar_VariableString("st_activeRenderer"),"rd-rend2");
    if (enabled && Q_stricmp(SS_Get("cl_renderer").c_str(),Cvar_VariableString("st_activeRenderer"))) enabled=false;
    for (auto &field:values) {
        if (!field.transport) field.transport=Cvar_Get(field.preview,"-1",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
        const char *name=rend2 && !strcmp(field.name,"r_stWorldSunShadows") ? "r_sunShadows" : field.name;
        const std::string value=enabled?SS_Get(name):"-1";
        if (value!=field.transport->string) Cvar_Set(field.preview,value.c_str());
    }
}

static void SS_PublishFogPreview(bool enabled) {
    if (!ssFogPreview)
        ssFogPreview=Cvar_Get("st_setupFogPreview","-1",CVAR_ROM|CVAR_TEMP|CVAR_INTERNAL);
    const std::string density=enabled && ssOpened && (Key_GetCatcher() & KEYCATCH_UI)
        ? SS_Get("r_stFogDensity") : "-1";
    if (density!=ssFogPreview->string) Cvar_Set(ssFogPreview->name,density.c_str());
}

static void SS_ClearLivePreview() {
    SS_PublishEffectPreview(nullptr);
    SS_PublishFogPreview(false);
    SS_PublishWorldPreview(false);
    SS_PublishCameraPreview(false);
    ssHasLivePreview=false;
}
