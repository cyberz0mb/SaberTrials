// The server's tinfo message supplies current vitals for the viewer's team.
#include "qcommon/st_hud_layout.h"
static const float *ST_VitalColor(int value) {
    static const vec4_t green  = {.30f,1.f,.40f,1.f};
    static const vec4_t yellow = {1.f,.89f,.18f,1.f};
    static const vec4_t orange = {1.f,.53f,.12f,1.f};
    static const vec4_t red    = {1.f,.18f,.16f,1.f};
    if (value > 75) return green;
    if (value > 50) return yellow;
    if (value > 25) return orange;
    return red;
}

static void ST_VitalLabel(int x,int y,int width,qboolean alignRight,const char* value,const float* tint) {
    float scale=.59f;
    int height=CG_Text_Height(value,scale,FONT_SMALL);
    if(height>11)scale*=11.f/height;
    int pixels=CG_Text_Width(value,scale,FONT_SMALL);
    if(pixels>width)scale*=(float)width/pixels;
    vec4_t color={tint[0],tint[1],tint[2],tint[3]};
    if(alignRight)x+=width-CG_Text_Width(value,scale,FONT_SMALL);
    CG_Text_Paint(x,y,scale,color,value,0,0,0,FONT_SMALL);
}

static float CG_DrawTeamOverlay(float y, qboolean right, qboolean upper) {
    if (!cg.snap || !cg_drawTeamOverlay.integer || cgs.gametype < GT_TEAM) return y;
    int team = cg.snap->ps.persistant[PERS_TEAM];
    if (team == TEAM_FREE || team == TEAM_SPECTATOR) return y;

    int roster[TEAM_MAXOVERLAY], count = 0;
    for (int i = 0; i < numSortedTeamPlayers && i < TEAM_MAXOVERLAY; ++i) {
        int id = sortedTeamPlayers[i];
        if (id < 0 || id >= MAX_CLIENTS || id == cg.snap->ps.clientNum) continue;
        const clientInfo_t *ci = &cgs.clientinfo[id];
        if (ci->infoValid && ci->team == team) roster[count++] = id;
    }
    if (!count) return y;

    if (!upper) {
#ifdef CS_TFFA_TEAMS
        const int style = st_hudStyle.integer;
        const int teams = cgs.tffaCount > 2 ? cgs.tffaCount : cgs.gametype != GT_SIEGE ? 2 : 0;
#else
        const int style = stCommunityHudStyle.integer;
        const int teams = 2;
#endif
        const float scale = Com_Clamp(.75f, 1.25f, st_hudScale.value * .01f);
        if (right && style == 1 && cg_drawScores.integer)
            y = fminf(y, ST_HudScoreTop(scale, teams) - ST_HUD_GAP);
        if (!right) {
            char speed[8], keys[8];
            trap->Cvar_VariableStringBuffer("st_trainSpeed", speed, sizeof(speed));
            trap->Cvar_VariableStringBuffer("st_trainKeys", keys, sizeof(keys));
            const stHudTrainingLayout_t p = ST_HudTrainingLayout(1.f, style, scale,
                cg_lagometer.integer, atoi(speed), atoi(keys),
                st_portraitMode.integer && st_portraitPosition.integer == 1, st_portraitSize.value, 0);
            y = fminf(y, p.leftTop - ST_HUD_GAP);
        }
    }

    const int colWidth = 155, rowHeight = 12;
    const int columns = count > 12 ? 2 : 1;
    const int rows = ST_HudRosterRows(count);
    const int width = colWidth * columns, height = ST_HudRosterHeight(count);
    int x = right ? 640 - width - 7 : 7;
    int top = upper ? (int)y + 5 : (int)y - height;
    const vec4_t panel = {.018f,.030f,.043f,.64f};
    const vec4_t border = {.12f,.69f,.82f,.80f};
    const vec4_t dead = {0,0,0,1};
    CG_FillRect(x,top,width,height,panel);
    CG_FillRect(x,top,width,1,border);
    for(int i=0;i<count;++i) {
        const clientInfo_t *ci=&cgs.clientinfo[roster[i]];
        int left=x+colWidth*(i/rows), line=top+3+(i%rows)*rowHeight;
        int hp=ci->health>0?ci->health:0, shield=hp>0 && ci->armor>0?ci->armor:0;
        ST_VitalLabel(left+5,line,88,qfalse,ci->name,colorWhite);
        ST_VitalLabel(left+97,line,21,qtrue,va("%d",hp),hp?ST_VitalColor(hp):dead);
        ST_VitalLabel(left+126,line,21,qtrue,va("%d",shield),hp?ST_VitalColor(shield):dead);
    }
    return upper ? top+height+2 : top-2;
}
