// The window keeps its input focus throughout the fade. Only drawing by this
// UI module is modulated; the game's 3D scene and other modules use their own imports.
namespace setupPaint {
static float opacity = 1.f;
static uiImport_t original, wrapped;

static void color(const float *rgba) {
    if (opacity == 1.f) { original.R_SetColor(rgba); return; }
    vec4_t result = {1,1,1,1};
    if (rgba) memcpy(result,rgba,sizeof(result));
    result[3] *= opacity;
    original.R_SetColor(result);
}

static void text(int x, int y, const char *value, const float *rgba,
                 int font, int limit, float scale) {
    if (opacity == 1.f) { original.R_Font_DrawString(x,y,value,rgba,font,limit,scale); return; }
    vec4_t result = {1,1,1,1};
    if (rgba) memcpy(result,rgba,sizeof(result));
    result[3] *= opacity;
    original.R_Font_DrawString(x,y,value,result,font,limit,scale);
    color(nullptr);
}

static uiImport_t *install(uiImport_t *imports) {
    original = wrapped = *imports;
    wrapped.R_SetColor = color;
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
