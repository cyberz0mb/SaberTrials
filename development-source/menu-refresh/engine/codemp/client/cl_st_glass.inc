// The refreshed menu look for what the client draws over a match: dark glass,
// lit blades and the menu lettering. One sheet holds every shape (hud_sheet.py).
#include <cmath>
#include "st_refresh_type.h"
namespace glass {
static const vec4_t ink={.008f,.026f,.044f,1}, panel={.032f,.082f,.104f,1}, cyan={.03f,.80f,1,1},
    gold={1,.75f,.22f,1}, text={.89f,.96f,1,1}, muted={.65f,.78f,.81f,1};

static bool motion() { return Cvar_VariableIntegerValue("st_menuMotion")!=0; }
// Horizontal units per vertical unit, so shapes keep their form on wide screens.
static float aspect() {
    return (cls.glconfig.vidHeight/480.f)/(std::max(1,cls.glconfig.vidWidth)/640.f);
}
static float easeOut(float t) { t=1-Com_Clamp(0,1,t); return 1-t*t*t; }
static float since(int start,int delay,int duration) {
    return motion() ? Com_Clamp(0,1,(cls.realtime-start-delay)/(float)duration) : 1.f;
}
static void sheet(float x,float y,float w,float h,float u,float v,float s,float t,const float *color,float alpha) {
    // Two renderers keep opacity in a byte, where a value above 1 wraps to nearly clear.
    const vec4_t tint={color[0],color[1],color[2],Com_Clamp(0,1,color[3]*alpha)};
    if (tint[3]>0) foreignChat::picture(x,y,w,h,u/1024,v/1024,s/1024,t/1024,CL_PersonalArt("glass_sheet"),tint);
}
static void fill(float x,float y,float w,float h,const float *color,float alpha) {
    const vec4_t tint={color[0],color[1],color[2],Com_Clamp(0,1,color[3]*alpha)};
    if (tint[3]>0 && w>0 && h>0) SCR_FillRect(x,y,w,h,tint);
}
static void fade(float x,float y,float w,float h,const float *color,float alpha,bool left=false) {
    sheet(x,y,w,h,left?254:2,790,left?2:254,794,color,alpha);
}
static void glow(float x,float y,float size,const float *color,float alpha) {
    const float w=size*aspect();
    sheet(x-w,y-size,w*2,size*2,416,784,480,848,color,alpha);
}
// A lit blade from x to x+w, ignited from the hilt by amount. y is its centre.
static void blade(float x,float y,float w,const float *color,float amount,float alpha,float thickness=1.2f) {
    w*=amount;
    if (w<.5f || alpha<=0) return;
    static const vec4_t white={1,1,1,1};
    for (int layer=0;layer<2;++layer) {
        const float h=layer?thickness:thickness*9, v=layer?592.f:512.f;
        const float cap=std::min(w*.5f,(layer?thickness*2:thickness*5)*aspect());
        const float xs[]={x,x+cap,x+w-cap,x+w}, us[]={512,576,960,1024};
        for (int i=0;i<3;++i) sheet(xs[i],y-h/2,xs[i+1]-xs[i],h,us[i],v,us[i+1],v+64,layer?white:color,alpha);
    }
}
// The menu button: one cut corner top left and one bottom right.
static void button(float x,float y,float w,float h,const float *color,float fillAlpha,float edgeAlpha) {
    const float cy=h*.27f, cx=cy*aspect();
    const float xs[]={x,x+cx,x+w-cx,x+w}, ys[]={y,y+cy,y+h-cy,y+h}, us[]={0,36,220,256}, vs[]={0,36,92,128};
    for (int r=0;r<3;++r) for (int c=0;c<3;++c) {
        sheet(xs[c],ys[r],xs[c+1]-xs[c],ys[r+1]-ys[r],512+us[c],672+vs[r],512+us[c+1],672+vs[r+1],color,fillAlpha);
        sheet(xs[c],ys[r],xs[c+1]-xs[c],ys[r+1]-ys[r],768+us[c],672+vs[r],768+us[c+1],672+vs[r+1],color,edgeAlpha);
    }
}

static bool plain(const char *s) {
    for (;*s;++s) if ((unsigned char)*s<32 || (unsigned char)*s>126) return false;
    return true;
}
static bool colored(const char *s) { return *s=='^' && s[1]>='0' && s[1]<='9'; }
static constexpr float unit=.43f, otherScript=1.3f;
static float advance(char c) { return refreshType::advance[c-32]*unit*aspect(); }
static float width(const char *s,float scale) {
    s=STML_Translate(s);
    if (!plain(s)) return CL_PersonalText(s,scale*otherScript,0,0,nullptr,false);
    float w=0;
    for (;*s;++s) { if (colored(s)) { ++s; continue; } w+=advance(*s); }
    return w*scale;
}
static void letter(char c,float x,float y,float scale,const float *color,float alpha,float squash=1) {
    const int i=c-32;
    const float k=scale*unit, w=64*k*aspect()*squash, u=(i%16)*64.f, v=(i/16)*80.f;
    sheet(x-6*k*aspect()*squash,y-3*k,w,80*k,u,v,u+64,v+80,color,alpha);
}
// y is the top of the letters. Capitals are 14 units high at scale 1.
static float words(const char *s,float scale,float x,float y,const float *color,float alpha=1,int align=0) {
    s=STML_Translate(s);
    const float w=width(s,scale);
    x-=align==1?w/2:align==2?w:0;
    if (!plain(s)) {
        const vec4_t tint={color[0],color[1],color[2],Com_Clamp(0,1,alpha)};
        CL_PersonalText(s,scale*otherScript,x,y-1.5f*scale,tint,false);
        return w;
    }
    vec4_t c={color[0],color[1],color[2],1};
    for (;*s;++s) {
        if (colored(s)) {
            const float *named=g_color_table[ColorIndex(s[1])];
            c[0]=named[0];c[1]=named[1];c[2]=named[2];++s;continue;
        }
        letter(*s,x,y,scale,c,alpha);
        x+=advance(*s)*scale;
    }
    return w;
}
static float fit(const char *s,float scale,float room) {
    const float w=width(s,scale);
    return w>room && w>0 ? scale*room/w : scale;
}
// An Aurebesh letter centred on x, y.
static void aurebesh(char c,float x,float y,float size,const float *color,float alpha,float squash=1) {
    const int i=toupper((unsigned char)c)-'A';
    if (i<0 || i>25) return;
    const float w=size*aspect()*squash, u=(i%8)*64.f, v=512+(i/8)*64.f;
    sheet(x-w/2,y-size/2,w,size,u,v,u+64,v+64,color,alpha);
}
static void plane(float x,float y,float size,const float *color,float alpha) {
    const float w=size*aspect();
    sheet(x-w/2,y-size/2,w,size,272,784,336,848,color,alpha);
}
static void chevron(float x,float y,float size,bool right,const float *color,float alpha) {
    const float w=size*aspect();
    sheet(x-w/2,y-size/2,w,size,right?408:344,784,right?344:408,848,color,alpha);
}
static void mix(const float *from,const float *to,float t,float *out) {
    for (int i=0;i<4;++i) out[i]=from[i]+(to[i]-from[i])*t;
}
}
