// The refreshed menu look: lit saber blades, soft plates, eased focus and our
// own sounds. Everything falls back to plain fills when the art is missing,
// stands still when Menu motion is off, and is unused by the classic theme.
#include "st_refresh_type.h"
#include <unordered_map>
#include <string>
#include <vector>
namespace refresh {
static const vec4_t ink={.008f,.026f,.044f,1}, panel={.032f,.082f,.104f,1}, cyan={.03f,.80f,1,1},
    gold={1,.75f,.22f,1}, text={.89f,.96f,1,1}, muted={.65f,.78f,.81f,1};

static bool motion() { return !themeClassic && trap->Cvar_VariableValue("st_menuMotion")!=0; }
static int now() { return uiInfo.uiDC.realTime; }
// Horizontal units per vertical unit, so shapes keep their form on wide screens.
static float aspect() { return uiInfo.uiDC.yscale/uiInfo.uiDC.xscale; }
static float easeOut(float t) { t=1-Com_Clamp(0,1,t); return 1-t*t*t; }

static qhandle_t art(const char *name) {
    // Not va(): callers may still hold one of its buffers.
    char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/refresh/%s",name);
    return trap->R_RegisterShaderNoMip(path);
}
static void tint(const float *color,float alpha) {
    // Vulkan and Vanilla keep opacity in a byte, where a value above 1 wraps to nearly clear.
    const vec4_t c={color[0],color[1],color[2],Com_Clamp(0,1,color[3]*alpha)};
    trap->R_SetColor(c);
}
static void fill(float x,float y,float w,float h,const float *color,float alpha=1) {
    if (alpha<=0 || w<=0 || h<=0) return;
    const vec4_t c={color[0],color[1],color[2],color[3]*alpha};
    UI_FillRect(x,y,w,h,c);
}
static void image(const char *name,float x,float y,float w,float h,const float *color,float alpha=1) {
    const qhandle_t shader=art(name);
    if (!shader || alpha<=0) return;
    tint(color,alpha);
    trap->R_DrawStretchPic(x,y,w,h,0,0,1,1,shader);
    trap->R_SetColor(NULL);
}

// Focus eases in and out. A control that has not been drawn for a moment
// starts dark, so reopening a page lights its focused item again.
static float ease(unsigned key,bool on,int duration=120) {
    if (!motion()) return on ? 1.f : 0.f;
    struct State { float value; int seen; };
    static std::unordered_map<unsigned,State> states;
    const int time=now();
    auto &state=states[key];
    const int elapsed=time-state.seen;
    if (elapsed<0 || elapsed>400) state.value=0;
    else state.value=Com_Clamp(0,1,state.value+(on?1.f:-1.f)*elapsed/duration);
    state.seen=time;
    return easeOut(state.value);
}
static unsigned key(float x,float y,unsigned kind=0) {
    return (unsigned(int(x*4))&0xfff)<<18 ^ (unsigned(int(y*4))&0xfff)<<6 ^ kind;
}
// Rows arrive one after another. 0 is hidden and 1 is in place.
static float arrive(int start,int index,int duration=220,int step=24) {
    return motion() ? easeOut(float(now()-start-index*step)/duration) : 1.f;
}

// A lit blade from x to x+w, ignited from the hilt by amount. y is its centre.
static void blade(float x,float y,float w,const float *color,float amount=1,float alpha=1,float thickness=1.5f) {
    w*=amount;
    if (w<.5f || alpha<=0) return;
    const qhandle_t glow=art("blade_glow"), core=art("blade_core");
    if (!glow || !core) { fill(x,y-thickness/2,w,thickness,color,alpha); return; }
    const float shimmer=motion() ? 1.f+.05f*sinf(now()*.011f+x) : 1.f;
    for (int layer=0;layer<2;++layer) {
        const float h=layer ? thickness : thickness*9;
        const float cap=std::min(w*.5f,(layer ? thickness*2 : thickness*5)*aspect());
        const float xs[]={x,x+cap,x+w-cap,x+w}, us[]={0,.125f,.875f,1};
        if (layer) { const vec4_t white={1,1,1,alpha}; trap->R_SetColor(white); }
        else tint(color,alpha*shimmer);
        for (int i=0;i<3;++i)
            trap->R_DrawStretchPic(xs[i],y-h/2,xs[i+1]-xs[i],h,us[i],0,us[i+1],1,layer?core:glow);
    }
    trap->R_SetColor(NULL);
}
// Cut-corner button art with corners that keep their size.
static void cut(const char *name,float x,float y,float w,float h,const float *color,float alpha) {
    const qhandle_t shader=art(name);
    if (!shader || alpha<=0) return;
    const float edgeY=std::min(h*.36f,7.f), edgeX=std::min(w*.4f,edgeY*aspect());
    const float xs[]={x,x+edgeX,x+w-edgeX,x+w}, us[]={0,.15f,.85f,1};
    const float ys[]={y,y+edgeY,y+h-edgeY,y+h}, vs[]={0,.30f,.70f,1};
    tint(color,alpha);
    for (int j=0;j<3;++j) for (int i=0;i<3;++i)
        trap->R_DrawStretchPic(xs[i],ys[j],xs[i+1]-xs[i],ys[j+1]-ys[j],us[i],vs[j],us[i+1],vs[j+1],shader);
    trap->R_SetColor(NULL);
}
static void button(float x,float y,float w,float h,float lit,bool primary=false) {
    if (primary) {
        cut("button_fill",x,y,w,h,gold,.88f+.12f*lit);
        blade(x+2,y+h,w-4,gold,lit);
        return;
    }
    cut("button_fill",x,y,w,h,panel,.72f+.20f*lit);
    cut("button_fill",x,y,w,h,cyan,.16f*lit);
    cut("button_edge",x,y,w,h,cyan,.26f+.50f*lit);
}
static void field(float x,float y,float w,float h,float lit) {
    fill(x,y,w,h,ink,.62f);
    fill(x,y,w,h,cyan,.07f*lit);
    fill(x,y+h-.9f,w,.9f,cyan,.30f);
    blade(x,y+h-.4f,w,cyan,lit,1,1.1f);
}

// The arena stays visible behind every page, darkest where text is read.
static void backdrop(float strength) {
    trap->R_SetColor(NULL);
    trap->R_DrawStretchPic(0,0,640,480,0,0,1,1,trap->R_RegisterShaderNoMip("ui/assets/sabertrials/arena.tga"));
    fill(0,0,640,480,ink,strength);
}
static void shades(float left) {
    image("shade_left",0,0,left,480,ink,.94f);
    image("shade_bottom",0,330,640,150,ink,.90f);
}
// Slow dust in the arena light. Returns how many moving lights were drawn.
static int motes(stmain::Point *first) {
    if (!motion()) return 0;
    const int count=14;
    for (int i=0;i<count;++i) {
        const float seed=i*.618034f-floorf(i*.618034f), life=now()/(15000.f+i*900.f)+seed;
        const float t=life-floorf(life), size=1.6f+seed*2.6f;
        const float x=40+560*(i*.381966f-floorf(i*.381966f))+16*sinf(life*5+i), y=430-360*t;
        if (!i && first) { first->x=x; first->y=y; }
        image("mote",x-size*aspect(),y-size,size*2*aspect(),size*2,i%5?cyan:gold,.34f*sinf(t*float(M_PI)));
    }
    return count;
}

enum class Sound { Focus, Confirm, Back, Open, Complete };
static int lastAction=-1000;
static sfxHandle_t sample(Sound sound) {
    static const char *names[]={"focus","confirm","back","open","complete"};
    static sfxHandle_t handles[ARRAY_LEN(names)];
    static int checked;
    const int index=int(sound);
    if (!(checked&(1<<index))) {
        checked|=1<<index;
        const char *path=va("sound/st_ui/%s.wav",names[index]);
        fileHandle_t file=0;
        const int size=trap->FS_Open(path,&file,FS_READ);
        if (file) trap->FS_Close(file);
        if (size>0) handles[index]=trap->S_RegisterSound(path);
    }
    return handles[index];
}
// False when this sound is not ours to play, so the caller keeps the old one.
static bool play(Sound sound) {
    if (themeClassic) return false;
    const sfxHandle_t handle=sample(sound);
    if (!handle) return false;
    if (sound==Sound::Focus) {
        // One focus sound per step, and none on top of the press that caused it.
        static int lastFocus=-1000;
        const int time=trap->Milliseconds();
        if (time-lastAction<140 || time-lastFocus<45) return true;
        lastFocus=time;
        trap->S_StartLocalSound(handle,CHAN_LOCAL_SOUND);
        return true;
    }
    lastAction=trap->Milliseconds();
    trap->S_StartLocalSound(handle,CHAN_AUTO);
    return true;
}
// Pages that draw themselves report the control under the pointer or focus.
static void track(int page,int id) {
    static int lastPage=-1,lastId;
    if (page==lastPage && id==lastId) return;
    const bool moved=page==lastPage && id;
    lastPage=page; lastId=id;
    if (moved) play(Sound::Focus);
}

// Opening a page glides its content in from the side it lies on: deeper pages
// from the right, the page you came from back in from the left.
static int turned=-1000;
static float direction=1;
static void turn(float way) { turned=now(); direction=way; }
static float turning() { return motion() ? easeOut((now()-turned)/260.f) : 1.f; }
static void follow(const char *menu) {
    static std::vector<std::string> path;
    if (!path.empty() && !Q_stricmp(path.back().c_str(),menu)) return;
    for (size_t i=0;i+1<path.size();++i) if (!Q_stricmp(path[i].c_str(),menu)) {
        path.resize(i+1);
        turn(-1);
        return;
    }
    if (path.size()>12) path.erase(path.begin());
    path.push_back(menu);
    turn(1);
}
static void beginPage() {
    const float in=turning();
    if (in<1) setupPaint::place(direction*18*(1-in),0,in);
}
static void endPage() {
    if (setupPaint::arrived==1) return;
    setupPaint::place(0,0,1);
    trap->R_SetColor(NULL);
}
}
bool ST_MenuFocusSound() { return refresh::play(refresh::Sound::Focus); }
// Menu scripts name the old click. Choose ours from what the button does.
bool ST_MenuScriptSound(const char *sound,const char *item,const char *action) {
    if (Q_stricmpn(sound,"sound/interface/button1",23)) return false;
    using refresh::Sound;
    Sound kind=Sound::Confirm;
    if (item && (!Q_stricmpn(item,"back",4) || !Q_stricmpn(item,"cancel",6) || !Q_stricmpn(item,"close",5))) kind=Sound::Back;
    // Parsed menu scripts keep every word in quotes.
    else if (action && (strstr(action,"\"open\" \"st_main_exit\"") || strstr(action,"\"open\" \"st_main_account\""))) kind=Sound::Open;
    return refresh::play(kind);
}
