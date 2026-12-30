// Optional JKA movement readouts, inspired by TaystJK's movement HUD.
// Use the local player's observed motion. Nothing here writes user commands.
#include "qcommon/st_hud_layout.h"
#include "st_setup_interface.h"
bool CL_ModLagometer(float &x, float &y, float &width);
bool CL_HudScoreHeld();
bool CL_HasBundledTeamOverlay();

static float ST_TrainingAspect() {
    return cls.glconfig.vidWidth > 0 && cls.glconfig.vidHeight > 0
        ? (640.f * cls.glconfig.vidHeight) / (480.f * cls.glconfig.vidWidth) : 1.f;
}

static float ST_TrainingValue(const char *name, bool preview) {
    const float saved = Cvar_VariableValue(name);
    return preview ? interfacePreview::number(name, saved) : saved;
}

static stHudTrainingLayout_t ST_MovementLayout(bool preview, bool &graph, bool &speed, bool &keys) {
    const bool trials = cls.state != CA_ACTIVE || CL_TrialsGame();
    const int style = (int)ST_TrainingValue(trials ? "st_hudStyle" : "st_personalHud", preview);
    const bool portrait = (trials || style == 1) && ST_TrainingValue("st_portraitPosition", preview) == 1 &&
        ST_TrainingValue("st_portraitMode", preview) > 0 &&
        (cls.state != CA_ACTIVE || Cvar_VariableIntegerValue("cg_drawEnemyInfo") != 0);
    const bool duel = cls.state == CA_ACTIVE &&
        atoi(Info_ValueForKey(cl.gameState.stringData + cl.gameState.stringOffsets[CS_SERVERINFO], "g_gametype")) == GT_DUEL;
    graph = ST_TrainingValue("cg_lagometer", preview) != 0 && (trials || !com_sv_running->integer);
    speed = ST_TrainingValue("st_trainSpeed", preview) != 0;
    keys = ST_TrainingValue("st_trainKeys", preview) != 0;
    auto layout = ST_HudTrainingLayout(ST_TrainingAspect(), style, ST_TrainingValue("st_hudScale", preview)*.01f,
        graph, speed, keys, portrait, ST_TrainingValue("st_portraitSize", preview), duel);
    if (!trials && CL_ModLagometer(layout.graphX, layout.graphY, layout.graphWidth)) {
        graph = true;
        layout.speedY = Q_max(0.f, layout.graphY - ST_HUD_GAP - ST_HUD_SPEED_HEIGHT);
        layout.leftTop = layout.graphX < 54.f ? (speed ? layout.speedY : layout.graphY) : 480.f;
        if (portrait && keys) layout.leftTop = Q_min(layout.leftTop, layout.keysY);
    }
    return layout;
}

float interfacePreview::chatBottom(float requested, bool preview) {
    if (!preview && (!cl.snap.valid || CL_HudScoreHeld())) return requested;
    bool graph, speed, keys;
    const auto layout = ST_MovementLayout(preview, graph, speed, keys);
    float bottom = Q_min(requested, layout.leftTop - ST_HUD_GAP);
    if (cls.state == CA_ACTIVE && cl.snap.valid && CL_HasBundledTeamOverlay() &&
        ST_TrainingValue("cg_drawTeamOverlay", preview) == 3) {
        const int team = cl.snap.ps.persistant[PERS_TEAM];
        if (team != TEAM_FREE && team != TEAM_SPECTATOR) {
            int teammates = 0;
            for (int i = 0; i < MAX_CLIENTS && teammates < TEAM_MAXOVERLAY; ++i) {
                const char *info = cl.gameState.stringData + cl.gameState.stringOffsets[CS_PLAYERS+i];
                if (i != cl.snap.ps.clientNum && *info && atoi(Info_ValueForKey(info,"t")) == team) ++teammates;
            }
            if (teammates) {
                const int rosterBottom = (int)Q_min(330.f, layout.leftTop - ST_HUD_GAP);
                bottom = Q_min(bottom, rosterBottom - ST_HudRosterHeight(teammates) - ST_HUD_GAP);
            }
        }
    }
    return bottom;
}

static void ST_DrawSpeed(float pace, const stHudTrainingLayout_t &layout) {
    const char *text = va("%d u/s", (int)(pace + .5f));
    const int length = (int)strlen(text);
    const float advance = Q_min(5.5f * ST_TrainingAspect(), layout.graphWidth / length);
    const float x = layout.graphX + (layout.graphWidth - length * advance) * .5f;
    const vec4_t shadow = {0, 0, 0, .9f}, cyan = {.32f, .92f, 1.f, 1.f};
    for (int pass = 0; pass < 2; ++pass) {
        const float offset = pass ? 0.f : .75f;
        re->SetColor(pass ? cyan : shadow);
        for (int i = 0; i < length; ++i)
            SCR_DrawChar(x + i*advance + offset*ST_TrainingAspect(), layout.speedY + offset,
                         ST_HUD_SPEED_HEIGHT, text[i], advance);
    }
    re->SetColor(nullptr);
}

static void ST_DrawMovementKeys(const usercmd_t &cmd, const stHudTrainingLayout_t &layout) {
    constexpr float keySize = ST_HUD_KEY_SIZE;
    constexpr float pitch = ST_HUD_KEY_PITCH;
    constexpr float idleOpacity = .72f;
    const float aspect = ST_TrainingAspect();
    const bool pressed[] = {
        cmd.upmove > 0, cmd.forwardmove > 0, cmd.upmove < 0,
        cmd.rightmove < 0, cmd.forwardmove < 0, cmd.rightmove > 0,
    };
    const auto art = CL_PersonalArt("movement_keycaps");
    const vec4_t idleTint = {1.f, 1.f, 1.f, idleOpacity};
    for (int i = 0; i < ARRAY_LEN(pressed); ++i) {
        const float x = layout.keysX + (i % 3) * pitch * aspect;
        const float y = layout.keysY + i / 3 * pitch;
        if (art) {
            // The first row of the atlas is idle, the second is pressed.
            const float u = i / 8.f;
            const float v = pressed[i] ? .5f : 0.f;
            re->SetColor(pressed[i] ? nullptr : idleTint);
            re->DrawStretchPic(x, y, keySize * aspect, keySize,
                               u, v, u + .125f, v + .5f, art);
        } else {
            vec4_t dark = {.09f, .14f, .18f, pressed[i] ? .8f : .8f * idleOpacity};
            vec4_t light = {.9f, .98f, 1.f, pressed[i] ? 1.f : idleOpacity};
            const char *symbols[] = {"^_", "^", "v_", "<", "v", ">"};
            const auto *label = symbols[i];
            SCR_FillRect(x + 2.f * aspect, y + 2.f, (keySize - 4.f) * aspect, keySize - 4.f,
                         pressed[i] ? light : dark);
            SCR_DrawStringExt(static_cast<int>(x + (keySize - strlen(label) * 7.f) * .5f * aspect),
                              static_cast<int>(y + (keySize - 7.f) * .5f), 7, label,
                              pressed[i] ? dark : light, qtrue, qfalse);
        }
    }
    re->SetColor(nullptr);
}

static void ST_DrawTrainingHud() {
    static cvar_t *strafe=Cvar_Get("st_trainStrafe","0",CVAR_ARCHIVE);
    static cvar_t *snap=Cvar_Get("st_trainSnap","0",CVAR_ARCHIVE);
    static cvar_t *pitch=Cvar_Get("st_trainPitch","0",CVAR_ARCHIVE);
    static cvar_t *speed=Cvar_Get("st_trainSpeed","0",CVAR_ARCHIVE);
    static cvar_t *keys=Cvar_Get("st_trainKeys","0",CVAR_ARCHIVE);
    const auto part = interfacePreview::current();
    const bool preview = part == interfacePreview::Part::Hud || part == interfacePreview::Part::Portrait;
    if (!preview && !(strafe->integer || snap->integer || pitch->integer || speed->integer || keys->integer)) return;
    if (!cl.snap.valid || clc.demoplaying || CL_HudScoreHeld() || (Key_GetCatcher() && !preview) ||
        !Cvar_VariableIntegerValue("cg_draw2D") || Cvar_VariableIntegerValue("st_photoMode")) return;
    const playerState_t &ps=cl.snap.ps;
    if (ps.clientNum!=clc.clientNum || ps.pm_type!=PM_NORMAL || ps.m_iVehicleNum ||
        ps.persistant[PERS_TEAM]==TEAM_SPECTATOR || ps.stats[STAT_HEALTH]<=0) return;
    const usercmd_t &cmd=cl.cmds[cl.cmdNumber & CMD_MASK];
    const usercmd_t &prev=cl.cmds[(cl.cmdNumber-1) & CMD_MASK];
    const float pace=sqrtf(ps.velocity[0]*ps.velocity[0]+ps.velocity[1]*ps.velocity[1]);
    const int fixed=Cvar_VariableIntegerValue("pmove_fixed");
    const float dt=Com_Clampi(1,32,fixed?Cvar_VariableIntegerValue("pmove_msec"):cmd.serverTime-prev.serverTime)*.001f;
    const float wish=ps.speed;
    const float yaw=SHORT2ANGLE(cmd.angles[YAW]+ps.delta_angles[YAW]);
    const float viewPitch=AngleNormalize180(SHORT2ANGLE(cmd.angles[PITCH]+ps.delta_angles[PITCH]));
    vec4_t cyan={.32f,.92f,1.f,1.f}, muted={.22f,.38f,.44f,.9f}, gold={1.f,.76f,.31f,1.f};
    bool showGraph, showSpeed, showKeys;
    const auto layout = ST_MovementLayout(preview, showGraph, showSpeed, showKeys);
    if (showSpeed) ST_DrawSpeed(pace, layout);
    if (showKeys) ST_DrawMovementKeys(cmd, layout);
    if (pitch->integer) {
        SCR_FillRect(366,239,10,1,muted);
        SCR_FillRect(370,239+Com_Clamp(-40.f,40.f,viewPitch),8,2,gold);
        SCR_DrawStringExt(382,237,7,va("%.0f",viewPitch),cyan,qtrue,qtrue);
    }
    const float wishOffset=RAD2DEG(atan2f(-(float)cmd.rightmove,(float)cmd.forwardmove));
    if (snap->integer && wish>0) {
        // Each half-integer boundary changes a rounded horizontal velocity component.
        const float step=wish*dt;
        int start=0,last=-1;
        for(int x=0;x<=128;++x) {
            int zone=-1;
            if(x<128){
                const float radians=DEG2RAD(yaw+wishOffset+(64-x)*.7f);
                zone=((int)floorf(fabsf(step*cosf(radians))+.5f)+(int)floorf(fabsf(step*sinf(radians))+.5f))&1;
            }
            if(zone!=last){
                if(x>start) SCR_FillRect(256+start,layout.snapY,x-start,4,last?cyan:muted);
                start=x;last=zone;
            }
        }
        SCR_FillRect(319,layout.snapY-2,2,8,gold);
    }
    if(strafe->integer && pace>1 && wish>0 && (cmd.forwardmove || cmd.rightmove)) {
        const bool ground=ps.groundEntityNum!=ENTITYNUM_NONE;
        const float afterFriction=ground?Q_max(1.f,pace-Q_max(100.f,pace)*6.f*dt):pace;
        const float target=RAD2DEG(acosf(Com_Clamp(-1.f,1.f,wish*(1.f-(ground?10.f:1.f)*dt)/afterFriction)));
        const float heading=RAD2DEG(atan2f(ps.velocity[1],ps.velocity[0]));
        const float fov=Com_Clamp(10.f,160.f,Cvar_VariableValue("cg_fov"));
        for(int side=-1;side<=1;side+=2) {
            const float delta=AngleNormalize180(heading+side*target-wishOffset-yaw);
            if(fabsf(delta)>=fov*.5f) continue;
            const float x=320.f-320.f*tanf(DEG2RAD(delta))/tanf(DEG2RAD(fov*.5f));
            SCR_FillRect(x-1,260,2,12,cyan);
        }
    }
}

void interfacePreview::drawSampleTraining() {
    bool graph, speed, keys;
    const auto layout = ST_MovementLayout(true, graph, speed, keys);
    if (graph) {
        const vec4_t background = {.025f,.05f,.065f,.77f}, timing = {.2f,.5f,.9f,1}, ping = {0,1,0,1};
        SCR_FillRect(layout.graphX,layout.graphY,layout.graphWidth,ST_HUD_GRAPH_HEIGHT,background);
        const float column = layout.graphWidth / ST_HUD_GRAPH_WIDTH;
        for (int i = 0; i < ST_HUD_GRAPH_WIDTH; ++i) {
            const float height = 1.f + ((i*7)%9)*.28f;
            SCR_FillRect(layout.graphX+i*column,layout.graphY+8,column,height,timing);
            SCR_FillRect(layout.graphX+i*column,layout.graphY+ST_HUD_GRAPH_HEIGHT-height,column,height,ping);
        }
    }
    if (speed) ST_DrawSpeed(320.f, layout);
    if (keys) {
        usercmd_t sample = {};
        sample.forwardmove = 127;
        ST_DrawMovementKeys(sample, layout);
    }
}
