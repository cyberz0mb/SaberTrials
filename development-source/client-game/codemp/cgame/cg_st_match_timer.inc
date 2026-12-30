/* The elapsed match clock has its own top-center anchor, independent of the right HUD stack. */
static qhandle_t stTimerFrame, stTimerFill, stTimerLetters;
static vmCvar_t stTimerScale, stTimerOpacity;

static void CG_RegisterMatchTimer(void)
{
    stTimerFrame = trap->R_RegisterShaderNoMip("gfx/sabertrials/hud_theme/team_frame");
    stTimerFill = trap->R_RegisterShaderNoMip("gfx/sabertrials/hud_theme/team_frame_fill");
    stTimerLetters = trap->R_RegisterShaderNoMip("gfx/sabertrials/hud_theme/letters");
    trap->Cvar_Register(&stTimerScale, "st_hudScale", "100", CVAR_ARCHIVE);
    trap->Cvar_Register(&stTimerOpacity, "st_hudOpacity", "55", CVAR_ARCHIVE);
}

static void CG_DrawMatchTimer(qboolean themed)
{
    const float center = SCREEN_WIDTH * .5f;
    int seconds = (cg.time - cgs.levelStartTime) / 1000;
    char clock[24];
    if (seconds < 0) seconds = 0;
    Com_sprintf(clock, sizeof(clock), "%d:%02d", seconds / 60, seconds % 60);

    if (!themed) {
        CG_DrawBigString((int)center - CG_DrawStrlen(clock) * BIGCHAR_WIDTH / 2, 3, clock, 1.f);
        return;
    }

    trap->Cvar_Update(&stTimerScale);
    trap->Cvar_Update(&stTimerOpacity);
    const float scale = Com_Clamp(.75f, 1.25f, stTimerScale.value * .01f);
    const float aspect = cgs.screenXScale > 0 ? cgs.screenYScale / cgs.screenXScale : 1.f;
    const float top = 2.f, height = 18.f * scale;
    // The visible bevel occupies the outer quarter on both edges. Center the
    // ink (rows 1..37 of the 44-row atlas crop) in the clear middle band.
    const float glyphHeight = 7.25f * scale, advance = glyphHeight * .66f * aspect;
    const float glyphTop = top + height * .5f - glyphHeight * (19.5f / 44.f);
    const float textWidth = strlen(clock) * advance;
    const float width = fmaxf(64.f * scale * aspect, textWidth + 20.f * scale * aspect);
    const vec4_t fill = {1.f, 1.f, 1.f, Com_Clamp(0.f, 1.f, stTimerOpacity.value * .01f)};
    trap->R_SetColor(fill);
    CG_DrawPic(center - width * .5f, top, width, height, stTimerFill);
    trap->R_SetColor(NULL);
    CG_DrawPic(center - width * .5f, top, width, height, stTimerFrame);
    // Bounded atlas quads keep both the numerals and colon within the beveled frame.
    float x = center - textWidth * .5f;
    for (const char *p = clock; *p; ++p, x += advance) {
        const int cell = *p == ':' ? 38 : *p - '0';
        const float u = ((cell % 16) * 32 + 4) / 512.f;
        const float v = ((cell / 16) * 64 + 10) / 256.f;
        trap->R_DrawStretchPic(x, glyphTop, advance, glyphHeight,
                              u, v, u + 24.f / 512.f, v + 44.f / 256.f, stTimerLetters);
    }
}
