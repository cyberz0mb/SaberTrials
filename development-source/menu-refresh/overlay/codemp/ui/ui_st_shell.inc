// The page every refreshed menu stands on: the arena behind it, a small brand
// line, one large title, quiet navigation links and shared button shapes.
static void SMUI_Icon(const char* name,float cx,float y,float height,const float* color);
namespace shell {
using refresh::cyan;using refresh::gold;using refresh::ink;using refresh::muted;using refresh::text;using refresh::panel;

// English capitals from older menus read calmer as a sentence. Translated
// strings keep the form their catalog gives them.
static std::string calm(const char *source) {
    std::string s=source?source:"";
    const char *translated=STML_Translate(source?source:"");
    if (s!=translated) return translated;
    int upper=0,lower=0;
    for (char c:s) { upper+=c>='A'&&c<='Z'; lower+=c>='a'&&c<='z'; }
    if (upper<4 || lower>1) return s;
    static const char *keep[]={"PUG","JKA","FFA","CTF","RCON","DLC","HUD","GIF","NPC","FOV","FPS","TFFA","SABER TRIALS"};
    bool first=true;
    for (size_t i=0;i<s.size();) {
        if (!isupper((unsigned char)s[i])) { ++i; continue; }
        bool kept=false;
        for (const char *word:keep) {
            const size_t n=strlen(word);
            if (!s.compare(i,n,word) && (i+n>=s.size() || !isalpha((unsigned char)s[i+n]))) { i+=n; kept=true; break; }
        }
        if (kept) { first=false; continue; }
        for (bool head=first;i<s.size() && (isalpha((unsigned char)s[i])||s[i]=='\'');++i) {
            if (!head) s[i]=(char)tolower((unsigned char)s[i]);
            head=false;
        }
        first=false;
    }
    return s;
}
static void mix(const float *from,const float *to,float t,float *out,float alpha=1) {
    for (int i=0;i<3;++i) out[i]=from[i]+(to[i]-from[i])*t;
    out[3]=alpha;
}
static void backdrop(float strength=.76f) {
    if (RUI_Connected()) {
        // The match stays visible, quietly, behind every in-game page.
        refresh::fill(0,0,640,480,ink,.80f);
        refresh::image("shade_bottom",0,330,640,150,ink,.80f);
        return;
    }
    refresh::backdrop(strength);
    refresh::shades(420);
    refresh::motes(NULL);
}
static void header(const char *title,const char *crumb=NULL,float y=44) {
    RUI_Text(25,21,.80f,"SABER TRIALS",muted);
    if (crumb && *crumb) {
        const float x=25+RUI_Width("SABER TRIALS",.80f)+9;
        RUI_Text(x,21,.80f,"/",cyan);
        RUI_Text(x+11,21,.80f,crumb,muted);
    }
    if (title && *title) {
        const float width=RUI_Width(title,1.32f), scale=width>560?1.32f*560/width:1.32f;
        RUI_Text(24,y,scale,title,text);
    }
}
static void page(const char *title,const char *crumb=NULL) { backdrop(); header(title,crumb); }

// Quiet text links with a blade under the active or focused one.
static void link(float x,float y,float w,float h,const char *caption,bool selected,bool focus,float scale=.66f,int align=ITEM_ALIGN_CENTER) {
    const float on=refresh::ease(refresh::key(x,y,21),selected,180), lit=refresh::ease(refresh::key(x,y,22),focus);
    refresh::fill(x,y,w,h,cyan,.09f*lit);
    vec4_t color;mix(muted,text,std::max(on,lit),color);
    RUI_ButtonLabel(x,y,w,h,scale,caption,color,align,4);
    const float line=std::min(w-6,RUI_Width(caption,scale)+10);
    const float left=align==ITEM_ALIGN_LEFT?x+1:align==ITEM_ALIGN_RIGHT?x+w-line-1:x+(w-line)/2;
    refresh::blade(left,y+h-1,line,cyan,std::max(on,.7f*lit),1,1.2f);
}
// A button as wide as its caption needs, inside the space it was given.
static rectDef_t fit(float x,float y,float w,float h,const char *caption,float scale,int align,float extra=30) {
    rectDef_t r={x,y,w,h};
    r.w=std::min(w,std::max(54.f,RUI_Width(caption,scale)+extra));
    if (align==ITEM_ALIGN_CENTER) r.x+=(w-r.w)/2;
    else if (align==ITEM_ALIGN_RIGHT) r.x+=w-r.w;
    return r;
}
static void button(const rectDef_t &r,const char *caption,bool focus,bool primary=false,bool selected=false,bool enabled=true,float scale=.70f,const char *icon=NULL) {
    const float lit=refresh::ease(refresh::key(r.x,r.y,23),focus&&enabled);
    if (primary && enabled) refresh::button(r.x,r.y,r.w,r.h,lit,true);
    else {
        refresh::button(r.x,r.y,r.w,r.h,std::max(lit,selected?.55f:0.f));
        if (selected) refresh::blade(r.x+4,r.y+r.h-1,r.w-8,cyan,1,.8f,1.2f);
    }
    vec4_t color;
    if (primary && enabled) memcpy(color,ink,sizeof(color));
    else if (!enabled) mix(muted,ink,.45f,color);
    else mix(selected?text:muted,text,std::max(lit,.72f),color);
    float inset=0;
    if (icon) {
        const float size=std::min(15.f,r.h*.58f);
        SMUI_Icon(icon,r.x+9+size*refresh::aspect()*.5f,r.y+(r.h-size)/2,size,color);
        inset=9+size*refresh::aspect();
    }
    RUI_ButtonLabel(r.x+inset,r.y,r.w-inset,r.h,scale,caption,color);
}
// One line of a list or side menu: text first, with light under it on focus.
static void row(float x,float y,float w,float h,const char *caption,bool selected,bool focus,float scale=.66f,const char *icon=NULL,bool right=false,const float *accent=cyan) {
    const float on=refresh::ease(refresh::key(x,y,24),selected,180), lit=refresh::ease(refresh::key(x,y,25),focus,140);
    const float glow=std::max(on,lit), shift=(right?-4:4)*glow;
    if (right) {
        trap->R_SetColor(NULL);
        const qhandle_t shader=refresh::art("plate");
        if (shader) { refresh::tint(accent,.30f*on+.34f*lit); trap->R_DrawStretchPic(x,y,w,h,1,0,0,1,shader); trap->R_SetColor(NULL); }
    } else refresh::image("plate",x,y,w,h,accent,.30f*on+.34f*lit);
    refresh::blade(x+2,y+h-.8f,w-8,accent,glow,1,1.4f);
    vec4_t color;mix(muted,text,glow,color);
    float inset=8;
    if (icon) {
        const float size=std::min(15.f,h*.58f), sx=refresh::aspect();
        SMUI_Icon(icon,right?x+w-10-size*sx/2+shift:x+10+size*sx/2+shift,y+(h-size)/2,size,color);
        inset=16+size*sx;
    }
    if (right) RUI_ButtonLabel(x+shift,y,w-inset+8,h,scale,caption,color,ITEM_ALIGN_RIGHT,8);
    else RUI_ButtonLabel(x+inset-8+shift,y,w-inset+8,h,scale,caption,color,ITEM_ALIGN_LEFT,8);
}
// A quiet surface: dark glass with a hairline of light along its top.
static void card(float x,float y,float w,float h,float strength=.62f) {
    refresh::fill(x,y,w,h,ink,strength);
    refresh::fill(x,y,w,.7f,cyan,.24f);
}
// A large choice: icon, name and one line about it. It lights up from below.
static void tile(float x,float y,float w,float h,const char *name,const char *about,const char *icon,bool focus,const float *accent=cyan) {
    const float lit=refresh::ease(refresh::key(x,y,28),focus,170), sx=refresh::aspect();
    refresh::fill(x,y,w,h,ink,.58f);
    refresh::fill(x,y,w,h,panel,.30f+.45f*lit);
    refresh::image("shade_bottom",x,y+h*.35f,w,h*.65f,accent,.30f*lit);
    refresh::fill(x,y,w,.7f,accent,.24f+.40f*lit);
    refresh::blade(x+1,y+h-.6f,w-2,accent,lit,1,1.7f);
    vec4_t color;mix(muted,text,lit,color);
    const float size=17+3*lit, bottom=y+h-2.5f*lit;
    char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/%s",icon);
    SMUI_Icon(path,x+11+size*sx/2,y+14-size*.1f,size,lit>.5f?accent:color);
    RUI_ButtonLabel(x+4,bottom-49,w-8,20,.84f,name,text,ITEM_ALIGN_LEFT,7);
    // One or two short lines, broken at the last space that fits.
    std::string first=STML_Translate(about),second;
    while (RUI_Width(first.c_str(),.56f)>w-20) {
        const size_t space=first.rfind(' ');if (space==std::string::npos) break;
        second=first.substr(space+1)+(second.empty()?"":" ")+second;first.resize(space);
    }
    RUI_ButtonLabel(x+4,bottom-30,w-8,17,.56f,first.c_str(),color,ITEM_ALIGN_LEFT,7);
    if (!second.empty()) RUI_ButtonLabel(x+4,bottom-19,w-8,17,.56f,second.c_str(),color,ITEM_ALIGN_LEFT,7);
}
// A dialog over a page, brightest along its top edge.
static void dialog(float x,float y,float w,float h,float in=1) {
    refresh::fill(x,y,w,h,ink,.95f);
    refresh::fill(x,y,w,h,panel,.35f);
    refresh::blade(x,y,w,cyan,in);
}
static void scrollbar(float x,float y,float w,float h,float at,float size,bool focus) {
    const float mid=x+w/2;
    refresh::fill(mid-.6f,y,1.2f,h,cyan,.16f);
    refresh::fill(mid-1.4f,y+(h-size)*at,2.8f,size,cyan,focus?.95f:.62f);
}
// An on/off switch whose knob slides and lights up.
static void toggle(float x,float y,bool on,bool focus,float w=26,float h=9) {
    const float set=refresh::ease(refresh::key(x,y,26),on,160), k=h*.92f*refresh::aspect();
    refresh::fill(x,y,w,h,ink,.80f);
    refresh::fill(x,y,w,h,cyan,.14f+.42f*set+(focus?.14f:0));
    vec4_t color;mix(muted,text,set,color);
    refresh::fill(x+1+(w-2-k)*set,y+1,k,h-2,color);
    if (set>0) refresh::blade(x+1,y+h,w-2,cyan,set,.8f,1);
}
// A lit slider line with a handle at t.
static void track(float x,float y,float w,float t,bool focus,const float *color=cyan) {
    const float lit=refresh::ease(refresh::key(x,y,27),focus), sx=refresh::aspect();
    refresh::fill(x,y-.8f,w,1.6f,color,.24f);
    refresh::blade(x,y,w*t,color,1,.75f+.25f*lit,1.5f);
    const float k=(3.2f+1.2f*lit)*sx, h=9+2.5f*lit;
    refresh::fill(x+w*t-k/2,y-h/2,k,h,text);
}
// The four places a player moves between, on every front-end page.
static const char *const places[]={"Play","Profile","Controls","Setup"};
static rectDef_t place(int i) { return {344.f+i*68,14,64,26}; }
}
