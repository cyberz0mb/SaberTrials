// A Ladder snapshot is a pair of client slots with their round wins in this series.
qboolean ST_LadderHudActive(void) {
    if (cgs.gametype != GT_DUEL) return qfalse;
    return atoi(Info_ValueForKey(CG_ConfigString(CS_SERVERINFO), "st_gameFormat")) == 2 ? qtrue : qfalse;
}

static float ST_DrawLadderScore(float y) {
    if (!cg_drawScores.integer || cg.showScores) return y;
    int slot[2], wins[2];
    char extra;
    const char *snapshot = CG_ConfigString(CS_ST_LADDER_SERIES);
    const qboolean valid = sscanf(snapshot, "%d %d %d %d %c", &slot[0], &wins[0], &slot[1], &wins[1], &extra) == 4
        && slot[0] >= 0 && slot[0] < cgs.maxclients && slot[0] < MAX_CLIENTS
        && slot[1] >= 0 && slot[1] < cgs.maxclients && slot[1] < MAX_CLIENTS && slot[0] != slot[1]
        && wins[0] >= 0 && wins[0] <= 10 && wins[1] >= 0 && wins[1] <= 10 ? qtrue : qfalse;
    const float scale = ST_HudScale(), aspect = ST_HudAspect();
    y += 5 * scale;
    const float width = 164 * scale, right = 640 / aspect - 7 * scale;
    const float left = right - width, height = (valid ? 58 : 41) * scale;
    const vec4_t glass = {.012f, .035f, .045f, ST_HudClamp(st_hudOpacity.value, 0, 100) * .009f};
    ST_HudRect(left, y, width, height, glass);
    ST_HudRect(left, y, width, scale, st_hudCyan);
    ST_HudRect(left, y, scale, height, st_hudCyan);
    ST_HudRect(left, y + height - scale, 32 * scale, scale, st_hudGold);
    ST_HudText(left + 9*scale, y + 6*scale, 8*scale, "LADDER / FIRST TO 10", st_hudCyan);
    if (!valid) {
        ST_HudText(right - width + 15*scale, y + 20*scale, 8*scale, "AWAITING SCORE", st_hudWhite);
        return y + height + 4*scale;
    }
    const int first = slot[1] == cg.snap->ps.clientNum ? 1 : 0;
    for (int row = 0; row < 2; ++row) {
        int index = row ^ first, client = slot[index];
        const char *name = client == cg.clientNum ? "YOU" :
            (!cgs.clientinfo[client].infoValid || (st_streamerMode.integer && !st_streamerPlayerNames.integer))
            ? va("Player %d", client+1) : cgs.clientinfo[client].name;
        char label[MAX_NAME_LENGTH];
        Q_strncpyz(label, name, sizeof(label));
        Q_CleanStr(label);
        float font = .67f * scale;
        float measured = CG_Text_Width(label, font, FONT_SMALL2);
        float available = (width - 54*scale) * aspect;
        if (measured > available) font *= available / measured;
        float line = y + (21+17*row)*scale;
        CG_Text_Paint((left+9*scale)*aspect, line, font, colorWhite, label, 0, 0, ITEM_TEXTSTYLE_SHADOWED, FONT_SMALL2);
        ST_HudCenteredText(right-23*scale, line, 10*scale, 19*scale, va("%d", wins[index]), st_hudWhite);
    }
    return y + height + 4*scale;
}
