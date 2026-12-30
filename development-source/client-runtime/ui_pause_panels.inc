// These pages own the screen and its input while open, even though their
// menu definitions use a smaller rectangle to let the game show around them.
static qboolean ST_PausePanel(const menuDef_t *menu) {
    if (!menu || !menu->window.name) return qfalse;
    const char *name = menu->window.name;
    return !Q_stricmp(name, "ingame_callvote") || !Q_stricmp(name, "ingame_vote") ||
           !Q_stricmp(name, "ingame_about") || !Q_stricmp(name, "st_pause_vote") ||
           !Q_stricmp(name, "st_pause_about") ? qtrue : qfalse;
}
