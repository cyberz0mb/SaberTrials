// Slider values belong to the existing Setup draft. The connected game and the
// disconnected preview room both consume that draft until Apply or Cancel.
namespace setupPreview {
enum class Kind { None, Fog, Camera, Interface, World };
static Kind kind;
static float amount;
static int lastTime, started, heldKey;
static bool held, startedFocused, padFocus, manual;

static Kind forSetting(int i) {
    if (i<0 || i>=SS_COUNT || ssSettings[i].kind!=3) return Kind::None;
    const char *name=ssSettings[i].name;
    if (setupSections::worldSlider(name)) {
        char active[32];
        trap->Cvar_VariableStringBuffer("st_activeRenderer",active,sizeof(active));
        // Render the exact backend the player is editing; switching takes effect at Apply.
        for (int j=0;j<SS_COUNT;++j) if (!strcmp(ssSettings[j].name,"cl_renderer")) {
            if (Q_stricmp(active,SSUI_Call(101,j).text)) return Kind::None;
            break;
        }
        return !strcmp(name,"r_stFogDensity") ? Kind::Fog : Kind::World;
    }
    if (ssSettings[i].tab==2) return Kind::Interface;
    return ssSettings[i].tab==SSUI_CameraTab ? Kind::Camera : Kind::None;
}

static void begin(int setting, int key=A_MOUSE1) {
    const Kind next=forSetting(setting);
    if (next==Kind::None) return;
    if (!held) started=uiInfo.uiDC.realTime;
    kind=next;
    held=true;
    heldKey=key;
    startedFocused=trap->Cvar_VariableValue("com_unfocused")==0;
    lastTime=uiInfo.uiDC.realTime;
}

static void release() { held=false; manual=false; }
static void inspect() {
    kind=Kind::World;
    manual=held=true;
    heldKey=0;
    started=lastTime=uiInfo.uiDC.realTime;
    startedFocused=trap->Cvar_VariableValue("com_unfocused")==0;
}

static void reset() {
    amount=0.f;
    if (kind!=Kind::None) ssui.drag=0;
    manual=held=false;
    heldKey=0;
    kind=Kind::None;
}

static bool showGameHud() {
    if (kind!=Kind::Interface || ssui.setting<0) return false;
    const char *group=ssSettings[ssui.setting].group;
    return !strcmp(group,"HUD") || !strcmp(group,"Portraits");
}

static bool directional(int key) {
    return key==A_CURSOR_LEFT || key==A_CURSOR_RIGHT || key==A_JOY13 || key==A_JOY14;
}

static float frame(int now) {
    if (!ssui.active || !SSUI_IsMenu() || ssui.manager || ssui.modal ||
        trap->Key_GetCatcher()!=KEYCATCH_UI) {
        if (kind!=Kind::None) SSUI_Call(115);
        reset();
        return 1.f;
    }
    if (held && startedFocused && trap->Cvar_VariableValue("com_unfocused")!=0) {
        ssui.drag=0;
        release();
    }
    if (kind!=Kind::None) {
        const float dt=Com_Clamp(0,200,now-lastTime);
        amount=Com_Clamp(0.f,1.f,amount+(held ? dt/180.f : -dt/180.f));
        if (!held && amount==0.f) kind=Kind::None;
    }
    lastTime=now;
    const bool camera=SSUI_CameraView();
    const bool typed=camera && ssui.field==1 && ssui.setting>=0;
    int perspective=0;
    if (kind==Kind::Camera && ssui.setting>=0) {
        const auto &s=ssSettings[ssui.setting];
        if (!strcmp(s.name,"cg_fovViewmodel")) perspective=2;
        else if (strcmp(s.group,"Perspective")) perspective=1;
    }
    const int preview=kind==Kind::World?3:kind==Kind::Interface?2:kind==Kind::Fog?1:0;
    const char *field=manual ? "*" : (typed || (preview==3 && ssui.setting>=0)) ? ssSettings[ssui.setting].name : nullptr;
    SSUI_Call(115,camera,preview,perspective,field,typed?ssui.edit:nullptr);
    return 1.f-amount*amount*(3.f-2.f*amount);
}

static void draw() {
    if (manual)
        SCUI_Centered(205,447,230,22,.56f,"Click or press Esc to return",scuText);
    if(kind==Kind::Interface && ssui.setting>=0)
        SSUI_Call(118,ssui.setting,std::max(0,uiInfo.uiDC.realTime-started));
}
}
