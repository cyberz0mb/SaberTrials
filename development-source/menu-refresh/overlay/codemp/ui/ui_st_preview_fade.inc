// The window keeps its input focus throughout the fade. Only drawing by this
// UI module is modulated; the game's 3D scene and other modules use their own imports.
namespace setupPaint {
static float opacity = 1.f;
static uiImport_t original, wrapped;
// A page that has just opened glides into place. Pictures that fill the
// screen and the 3D fighter stay where they are, so only the content moves.
static float slideX = 0, slideY = 0, arrived = 1;
static vec4_t wanted = {1,1,1,1};
static void place(float x, float y, float amount) { slideX = x; slideY = y; arrived = amount; }

static void color(const float *rgba) {
    if (opacity == 1.f && arrived == 1.f) { original.R_SetColor(rgba); return; }
    vec4_t result = {1,1,1,1};
    if (rgba) memcpy(result,rgba,sizeof(result));
    memcpy(wanted,result,sizeof(wanted));
    result[3] *= opacity * arrived;
    original.R_SetColor(result);
}

static void picture(float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t shader) {
    if (arrived == 1.f) { original.R_DrawStretchPic(x,y,w,h,s1,t1,s2,t2,shader); return; }
    if (w >= 630) {
        vec4_t steady;
        memcpy(steady,wanted,sizeof(steady));
        steady[3] *= opacity;
        original.R_SetColor(steady);
        original.R_DrawStretchPic(x,y,w,h,s1,t1,s2,t2,shader);
        steady[3] *= arrived;
        original.R_SetColor(steady);
        return;
    }
    original.R_DrawStretchPic(x+slideX,y+slideY,w,h,s1,t1,s2,t2,shader);
}

static void text(int x, int y, const char *value, const float *rgba,
                 int font, int limit, float scale) {
    if (opacity == 1.f && arrived == 1.f) { original.R_Font_DrawString(x,y,value,rgba,font,limit,scale); return; }
    vec4_t result = {1,1,1,1};
    if (rgba) memcpy(result,rgba,sizeof(result));
    result[3] *= opacity * arrived;
    original.R_Font_DrawString(int(x+slideX),int(y+slideY),value,result,font,limit,scale);
    color(nullptr);
}

static uiImport_t *install(uiImport_t *imports) {
    original = wrapped = *imports;
    wrapped.R_SetColor = color;
    wrapped.R_DrawStretchPic = picture;
    wrapped.R_Font_DrawString = text;
    return &wrapped;
}

struct Layer {
    explicit Layer(float value) {
        opacity = value;
        if (opacity < 1.f) color(nullptr);
    }
    ~Layer() {
        if (opacity < 1.f) original.R_SetColor(nullptr);
        opacity = 1.f;
    }
};
}
