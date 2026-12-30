#ifndef ST_HUD_LAYOUT_H
#define ST_HUD_LAYOUT_H

/* The game modules and engine draw on the same stretched 640 x 480 canvas.
 * Multiply horizontal distances by aspect to keep squares and text proportional. */
enum {
    ST_HUD_INSET = 5, ST_HUD_GRAPH_WIDTH = 48, ST_HUD_GRAPH_HEIGHT = 24,
    ST_HUD_SPEED_HEIGHT = 7, ST_HUD_GAP = 3,
    ST_HUD_KEY_SIZE = 25, ST_HUD_KEY_PITCH = 24
};

static inline float ST_HudGraphBottom(int style, float scale) {
    if (style != 1) return 358.f; /* Space above the original circular HUD. */
    if (!(scale >= .75f)) scale = .75f;
    if (scale > 1.25f) scale = 1.25f;
    return 467.f - 53.f * scale - 6.f;
}

/* Individual score, optional team rows, then the weapon panel, all on one edge. */
static inline float ST_HudScoreTop(float scale, int teams) {
    const int teamHeight = teams > 2 ? 16 + 12 * ((teams + 1) / 2) : teams == 2 ? 33 : 0;
    return 467.f - (55 + 33 + teamHeight) * scale;
}

static inline int ST_HudRosterRows(int count) {
    return count > 12 ? (count + 1) / 2 : count;
}
static inline int ST_HudRosterHeight(int count) {
    return 5 + 12 * ST_HudRosterRows(count);
}

static inline float ST_HudPortraitSize(float setting) {
    if (!(setting >= 48.f)) setting = 48.f;
    if (setting > 144.f) setting = 144.f;
    return setting > 101.f ? setting + (setting - 101.f) * (21.6f / 43.f) : setting;
}

typedef struct {
    float graphX, graphY, graphWidth, speedY, keysX, keysY, snapY, leftTop;
} stHudTrainingLayout_t;

static inline stHudTrainingLayout_t ST_HudTrainingLayout(float aspect, int style, float scale,
        int graph, int speed, int keys, int bottomPortrait, float portraitSize, int duel) {
    stHudTrainingLayout_t p;
    const float bottom = ST_HudGraphBottom(style, scale);
    const float keyWidth = 2 * ST_HUD_KEY_PITCH + ST_HUD_KEY_SIZE;
    p.graphX = ST_HUD_INSET * aspect;
    p.graphWidth = ST_HUD_GRAPH_WIDTH * aspect;
    p.graphY = bottom - ST_HUD_GRAPH_HEIGHT;
    p.leftTop = graph ? p.graphY : 480.f;
    p.speedY = (graph ? p.graphY - ST_HUD_GAP : bottom) - ST_HUD_SPEED_HEIGHT;
    if (speed) p.leftTop = p.speedY;
    p.keysX = 320.f - .5f * keyWidth * aspect;
    p.keysY = 415.f;
    p.snapY = 380.f;
    if (bottomPortrait) {
        /* Keep the projected angle guide centered, clear of the portrait,
         * its two labels, and the possible duel score / opponent health. */
        const float portraitTop = 446.f - (duel ? 23.f : 0.f) - ST_HudPortraitSize(portraitSize);
        if (p.snapY + 6.f > portraitTop - ST_HUD_GAP)
            p.snapY = portraitTop - ST_HUD_GAP - 6.f;
        p.keysX = (ST_HUD_INSET + ST_HUD_GRAPH_WIDTH + 6.f) * aspect;
        p.keysY = bottom - ST_HUD_KEY_SIZE - ST_HUD_KEY_PITCH;
        if (keys && p.keysY < p.leftTop) p.leftTop = p.keysY;
    }
    return p;
}

#endif
