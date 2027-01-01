#include "st_trail_draw.h"
#include "st_blade_fx.h"

namespace trailMenu {
struct Pose { int time; vec3_t base,tip; };
struct Blade { Pose samples[80]; int count,head; };
struct Hit { rectDef_t rect; int id; };
enum Action { Page=100, Legacy=104, Orbit, Zoom, Back, Reset, Apply, Live };
static struct {
    bool open,collect,viewDrag,keyboard,live,beganFocused;
    int page,focus,drag,lastTime,legacy,personal;
    float orbit,zoom,mouseX,mouseY;
    stTrail::Parameters values;
    Blade blades[2][MAX_BLADES];
    std::vector<Hit> hits;
} editor;
static const char *const labels[]={"Style","Match saber color","Primary red","Primary green","Primary blue",
    "Secondary red","Secondary green","Secondary blue","Gradient blend","Length","Width","Opacity",
    "Persistence","Glow","Particle density","Animation speed","Quality","Water flow","Water color"};
static const char *const flows[]={"Flowing","Splashing","Surging"};
static const char *const waterColors[]={"Aqua","Deep blue","Teal","Purple","Green","Gold","White foam","Saber color","Custom"};
static const char *const quality[]={"Low","Medium","High","Ultra"};
static bool isSlider(int id) {return id>=stTrail::PrimaryROption && id<=stTrail::SpeedOption;}
static void leaveLive() {
    editor.live=false;
    trap->Cvar_Set("st_trailPreview","");
}
static bool liveView() {
    if (!editor.live) return false;
    if (!RUI_Connected() || !SWI_Menu(Menu_GetFocused()) ||
        trap->Key_GetCatcher()!=KEYCATCH_UI ||
        (editor.beganFocused && trap->Cvar_VariableValue("com_unfocused"))) {
        leaveLive(); return false;
    }
    RUI_ButtonLabel(205,447,230,22,.56f,"Click or press Esc to return",ruWhite);
    return true;
}
static void start() {
    trap->Cvar_Register(NULL,"st_trailPreview","",CVAR_TEMP);
    leaveLive();
    editor={}; editor.open=true; editor.drag=-1; editor.zoom=100;
    for (int i=0;i<stTrail::Count;++i) {
        const auto &c=stTrail::controls[i];
        trap->Cvar_Register(NULL,c.name,va("%d",c.initial),CVAR_ARCHIVE);
        editor.values.set(i,trap->Cvar_VariableValue(c.name));
    }
    trap->Cvar_Register(NULL,"st_trailMode","-1",CVAR_ARCHIVE);
    editor.personal=Com_Clamp(-1,2,trap->Cvar_VariableValue("st_trailMode"));
    editor.legacy=editor.personal<0 ? (int)Com_Clamp(0,2,trap->Cvar_VariableValue("cg_saberTrail")) : editor.personal;
}
static void sampleBlade(int slot,int blade,const vec3_t org,const vec3_t dir,float length,int crystal,int color) {
    if (!editor.collect || slot<0 || slot>=2 || blade<0 || blade>=MAX_BLADES || !editor.legacy) return;
    static const int rgb[][3]={{255,0,0},{255,64,0},{255,255,0},{0,255,0},{0,64,255},{220,0,255}};
    const int now=uiInfo.uiDC.realTime;
    Blade &b=editor.blades[slot][blade];
    if (b.count && (now<b.samples[b.head].time || now-b.samples[b.head].time>120)) b={};
    if (!b.count || now-b.samples[b.head].time>=8) {
        b.head=(b.head+1)%80; if (b.count<80) ++b.count;
        Pose &pose=b.samples[b.head]; pose.time=now;
        VectorCopy(org,pose.base); VectorMA(org,length,dir,pose.tip);
    }
    auto p=editor.values;
    if (p.data[stTrail::StyleOption]==stTrail::Classic) {
        p=stTrail::Parameters(); p.data[stTrail::GradientOption]=0; p.data[stTrail::OpacityOption]=100;
    }
    const int life=p.data[stTrail::StyleOption]?stTrail::lifetime(p,56):editor.legacy==2?230:56;
    const int style=p.data[stTrail::StyleOption];
    int material=trap->R_RegisterShaderNoMip(style==stTrail::Classic?"gfx/effects/sabers/saberBlur":
        "gfx/st_crystals/rgbGlow");
    if (!material) material=trap->R_RegisterShaderNoMip("gfx/effects/whiteGlow");
    if (!material) material=trap->R_RegisterShaderNoMip("gfx/effects/white_fire1");
    static int fluidTime=-1,fluidQuads=0;
    if (fluidTime!=now) {fluidTime=now;fluidQuads=0;}
    const bool fluid=style==stTrail::Water || style==stTrail::Flame;
    stTrail::Sweep s;
    color=(int)Com_Clamp(0,5,color);
    for (int c=0;c<3;++c) s.bladeRGB[c]=crystal>=0?(float)ST_CrystalChannel(crystal,c):(float)rgb[color][c];
    for (int i=0;i+1<b.count;++i) {
        const Pose &newer=b.samples[(b.head+80-i)%80], &older=b.samples[(b.head+79-i)%80];
        if (now-newer.time>=life) break;
        VectorCopy(older.base,s.base[0]); VectorCopy(older.tip,s.tip[0]);
        VectorCopy(newer.base,s.base[1]); VectorCopy(newer.tip,s.tip[1]);
        stTrail::draw(s,p,now-newer.time,life,newer.time,newer.time-older.time,100,material,0,
            [fluid](int shader,const polyVert_t *q){
                if (fluid && fluidQuads>=312) return;
                if (fluid) ++fluidQuads;
                trap->R_AddPolysToScene(shader,4,q,1);
            });
    }
}
static const rectDef_t viewport={317,132,299,215};
static void preview(menuDef_t *menu) {
    const vec4_t backdrop={.018f,.036f,.052f,1};
    UI_FillRect(viewport.x,viewport.y,viewport.w,viewport.h,backdrop);
    refdef_t view={};
    view.x=(int)(viewport.x*uiInfo.uiDC.xscale); view.y=(int)(viewport.y*uiInfo.uiDC.yscale);
    view.width=(int)(viewport.w*uiInfo.uiDC.xscale); view.height=(int)(viewport.h*uiInfo.uiDC.yscale);
    if (!view.height || !view.width) return;
    view.time=uiInfo.uiDC.realTime; view.rdflags=RDF_NOWORLDMODEL; view.fov_y=40;
    view.fov_x=RAD2DEG(2.f*atanf(tanf(DEG2RAD(20.f))*view.width/view.height));
    AxisClear(view.viewaxis);
    const float t=(view.time%1000000)*.0044f*editor.values.pct(stTrail::SpeedOption), handed=trap->Cvar_VariableValue("ui_saberHand")==1?-1.f:1.f;
    const int family=SWB_FamilyIndex();
    const float distance=16000.f/editor.zoom;
    trap->R_ClearScene();
    vec3_t light={distance-36,-22,35}; trap->R_AddLightToScene(light,140,.95f,.94f,1.f);
    editor.collect=true;
    for (int slot=0;slot<(family==1?2:1);++slot) {
        itemDef_t *item=Menu_FindItemByName(menu,slot?"saber2":"saber");
        if (!item || !item->ghoul2 || !item->typeData.model) continue;
        const float swing=t+slot*1.35f;
        vec3_t angles={-8.f+16.f*sinf(swing),editor.orbit+handed*28.f*sinf(swing),90.f+handed*64.f*sinf(swing)};
        refEntity_t hilt={}; hilt.ghoul2=item->ghoul2; hilt.hModel=item->asset;
        hilt.customSkin=item->typeData.model->g2skin; hilt.radius=128; hilt.renderfx=RF_NOSHADOW|RF_MINLIGHT;
        AnglesToAxis(angles,hilt.axis); VectorCopy(item->typeData.model->g2scale,hilt.modelScale); UI_ScaleModelAxis(&hilt);
        VectorSet(hilt.origin,distance,(family==1?(slot?-13.f:13.f):0.f)+handed*5.f*cosf(swing),
                  (family==2?0.f:-6.f)+4.f*sinf(swing));
        VectorCopy(hilt.origin,hilt.oldorigin); trap->R_AddRefEntityToScene(&hilt);
        UI_SaberDrawBlades(item,hilt.origin,angles);
    }
    editor.collect=false; trap->R_RenderScene(&view);
}
static bool track(const rectDef_t &r,int id) {
    editor.hits.push_back({r,id});
    return editor.keyboard ? editor.focus==(int)editor.hits.size()-1 : SWI_Hover(r);
}
static void button(const rectDef_t &r,int id,const char *text,bool selected=false) {
    const bool hot=track(r,id);
    if (!themeClassic) {
        if (id>=Page && id<Page+3) shell::link(r.x,r.y,r.w,r.h,text,selected,hot,.68f);
        else if (id==Apply) shell::button(r,text,hot,true,false,true,.70f);
        else if (id==Back || id==Reset || id==Live) shell::button(r,text,hot,false,false,true,.64f);
        else {
            const float lit=refresh::ease(refresh::key(r.x,r.y,47),hot);
            refresh::blade(r.x+14,r.y+r.h-1,r.w-28,refresh::cyan,lit,1,1.2f);
            RUI_ButtonLabel(r.x,r.y,14,r.h,.62f,"<",hot?refresh::cyan:refresh::muted);
            RUI_ButtonLabel(r.x+r.w-14,r.y,14,r.h,.62f,">",hot?refresh::cyan:refresh::muted);
            RUI_ButtonLabel(r.x+14,r.y,r.w-28,r.h,.62f,text,hot?refresh::text:refresh::cyan);
        }
        return;
    }
    RUI_Control(r.x,r.y,r.w,r.h,"button",selected,hot);
    RUI_ButtonLabel(r.x,r.y,r.w,r.h,.62f,text,selected||hot?ruCyan:ruWhite);
}
static void row(int id,float y) {
    const rectDef_t r={24,y,273,25};
    if (!isSlider(id)) {
        const char *value=id==Legacy?(editor.personal<0?"Use setup":editor.legacy==2?"Stencil":editor.legacy?"On":"Off"):
            id==stTrail::StyleOption?stTrail::names[editor.values.data[id]]:
            id==stTrail::WaterFlowOption?flows[editor.values.data[id]]:
            id==stTrail::WaterColorOption?waterColors[editor.values.data[id]]:
            id==stTrail::SyncOption?(editor.values.data[id]?"On":"Off"):quality[editor.values.data[id]];
        SWB_Text({r.x,y,124,23},id==Legacy?"My trails":labels[id],.59f,ruWhite);
        button({147,y,150,23},id,value);
        return;
    }
    const bool hot=track(r,id); const auto &c=stTrail::controls[id];
    SWB_Text({r.x,y,111,23},labels[id],.59f,hot?ruCyan:ruWhite);
    SWB_DrawSlider(137,y+12,93,(editor.values.data[id]-c.low)/(float)(c.high-c.low),ruCyan,hot);
    const char *unit=id>=stTrail::PrimaryROption && id<=stTrail::SecondaryBOption?"":id==stTrail::PersistenceOption?"ms":"%";
    SWB_Text({235,y,62,23},va("%d%s",editor.values.data[id],unit),.58f,ruWhite,true);
}
static void cameraRow(int id,float y) {
    const bool rotate=id==Orbit;
    const bool hot=track({317,y,299,20},id);
    const float value=rotate?editor.orbit:editor.zoom;
    SWB_Text({317,y,60,20},rotate?"Orbit":"Zoom",.57f,hot?ruCyan:ruWhite);
    SWB_DrawSlider(386,y+10,161,rotate?value/360.f:(value-70.f)/60.f,ruCyan,hot);
    SWB_Text({552,y,64,20},rotate?va("%d deg",(int)value):va("%d%%",(int)value),.56f,ruWhite,true);
}
static void paint(menuDef_t *menu) {
    editor.hits.clear();
    if (themeClassic) {
        RUI_ClassicPanel(0,0,640,480);
        SWB_Text({165,28,310,32},"Saber trails",1.13f,ruCyan,true);
        button({24,33,110,24},Back,"< Workbench");
    } else {
        refresh::fill(0,0,640,480,refresh::ink,RUI_Connected()?0.f:1.f);
        shell::page("Saber trails","Saber workbench");
        button({24,446,66,24},Back,"Back");
    }
    const char *groups[]={"Appearance","Colors","Motion"};
    for (int n=0;n<3;++n) button({24.f+96*n,85,91,23},Page+n,groups[n],editor.page==n);
    if (themeClassic) RUI_Divider(23,115,594);
    const bool water=editor.values.data[stTrail::StyleOption]==stTrail::Water;
    const int general[]={Legacy,stTrail::StyleOption,water?stTrail::WaterColorOption:stTrail::SyncOption,
                         stTrail::GradientOption,stTrail::GlowOption,stTrail::QualityOption,stTrail::WaterFlowOption};
    const int motion[]={stTrail::LengthOption,stTrail::WidthOption,stTrail::OpacityOption,stTrail::PersistenceOption,
                        stTrail::DensityOption,stTrail::SpeedOption};
    for (int i=0;i<(water && editor.page==0?7:6);++i) row(editor.page==0?general[i]:editor.page==1?stTrail::PrimaryROption+i:motion[i],137.f+i*31);
    if (editor.page==1) {
        if (water) row(stTrail::WaterColorOption,364);
        for (int group=0;group<2;++group) {
            vec4_t color={0,0,0,1}; for (int c=0;c<3;++c) color[c]=editor.values.data[stTrail::PrimaryROption+3*group+c]/255.f;
            UI_FillRect(27+group*139,336,22,13,color);
            SWB_Text({50.f+group*139,330,105,24},group?"Secondary":"Primary",.56f,ruWhite);
        }
    }
    preview(menu);
    cameraRow(Orbit,351);
    cameraRow(Zoom,374);
    if (themeClassic) RUI_Divider(23,409,594);
    const float y=themeClassic?431.f:446.f,h=themeClassic?25.f:24.f;
    button({themeClassic?24.f:98.f,y,themeClassic?119.f:96.f,h},Reset,"Reset trails");
    if (RUI_Connected()) button({258,y,themeClassic?124.f:98.f,h},Live,"Live preview");
    button({themeClassic?494.f:540.f,y,themeClassic?122.f:76.f,h},Apply,"Apply");
}
static void adjust(int id,int step) {
    if (id==Orbit || id==Zoom) {
        if (id==Orbit) editor.orbit=Com_Clamp(0,360,editor.orbit+step*5.f);
        else editor.zoom=Com_Clamp(70,130,editor.zoom+step*2.f);
        memset(editor.blades,0,sizeof(editor.blades)); return;
    }
    if (id==Legacy) {
        editor.personal=(editor.personal+5+step)%4-1;
        editor.legacy=editor.personal<0 ? (int)Com_Clamp(0,2,trap->Cvar_VariableValue("cg_saberTrail")) : editor.personal;
        return;
    }
    if (id<0 || id>=stTrail::Count) return;
    const auto &c=stTrail::controls[id];
    if (!isSlider(id)) editor.values.data[id]=(editor.values.data[id]+c.high+1+step)%(c.high+1);
    else {
        if (editor.values.data[stTrail::StyleOption]==stTrail::Water &&
            id>=stTrail::PrimaryROption && id<=stTrail::SecondaryBOption)
            editor.values.data[stTrail::WaterColorOption]=8;
        editor.values.set(id,editor.values.data[id]+step*(c.high>100?5:1));
    }
}
static void activate(int id) {
    if (id>=Page && id<Page+3) editor.page=id-Page;
    else if (id==Live && RUI_Connected()) {
        std::string values;
        for (int n:editor.values.data) values+=va("%d ",n);
        trap->Cvar_Set("st_trailPreview",values.c_str());
        editor.live=true; editor.drag=-1; editor.viewDrag=false;
        editor.beganFocused=trap->Cvar_VariableValue("com_unfocused")==0;
    }
    else if (id==Apply || id==Back) {
        if (id==Apply) {
            for (int i=0;i<stTrail::Count;++i) trap->Cvar_Set(stTrail::controls[i].name,va("%d",editor.values.data[i]));
            trap->Cvar_Set("st_trailMode",va("%d",editor.personal));
        }
        editor.open=false;
    } else if (id==Reset) {editor.values=stTrail::Parameters();editor.personal=editor.legacy=1;}
    else adjust(id,1);
}
static bool mouse() {
    editor.keyboard=false;
    if (editor.viewDrag) {
        editor.orbit=fmodf(editor.orbit+.7f*(uiInfo.uiDC.cursorx-editor.mouseX)+360.f,360.f);
        editor.zoom=Com_Clamp(70,130,editor.zoom-.4f*(uiInfo.uiDC.cursory-editor.mouseY));
        editor.mouseX=uiInfo.uiDC.cursorx; editor.mouseY=uiInfo.uiDC.cursory;
        memset(editor.blades,0,sizeof(editor.blades));
    } else if (editor.drag==Orbit || editor.drag==Zoom) {
        const float t=Com_Clamp(0,1,(uiInfo.uiDC.cursorx-386)/161.f);
        if (editor.drag==Orbit) editor.orbit=360.f*t;
        else editor.zoom=70.f+60.f*t;
        memset(editor.blades,0,sizeof(editor.blades));
    } else if (editor.drag>=0) {
        const auto &c=stTrail::controls[editor.drag];
        if (editor.values.data[stTrail::StyleOption]==stTrail::Water &&
            editor.drag>=stTrail::PrimaryROption && editor.drag<=stTrail::SecondaryBOption)
            editor.values.data[stTrail::WaterColorOption]=8;
        editor.values.set(editor.drag,floorf(.5f+c.low+(c.high-c.low)*Com_Clamp(0,1,(uiInfo.uiDC.cursorx-137)/93.f)));
    }
    return true;
}
static bool key(int key,qboolean down) {
    if (editor.live) {
        if (down && (key==A_ESCAPE || key==A_MOUSE1 || key==A_ENTER || key==A_JOY0 || key==A_JOY1)) leaveLive();
        return true;
    }
    if (!down) {if(key==A_MOUSE1) {editor.viewDrag=false;editor.drag=-1;} return true;}
    editor.keyboard=key!=A_MOUSE1 && key!=A_MWHEELUP && key!=A_MWHEELDOWN;
    if (key==A_ESCAPE || key==A_JOY1) {activate(Back);return true;}
    if (key==A_MWHEELUP || key==A_MWHEELDOWN) {adjust(Zoom,key==A_MWHEELUP?1:-1);return true;}
    if (key==A_MOUSE1 && SWI_Hover(viewport)) {
        editor.viewDrag=true;editor.mouseX=uiInfo.uiDC.cursorx;editor.mouseY=uiInfo.uiDC.cursory;return true;
    }
    const int count=(int)editor.hits.size(); if (!count) return true;
    if (key==A_TAB || key==A_CURSOR_UP || key==A_CURSOR_DOWN || key==A_JOY11 || key==A_JOY12) {
        const bool back=key==A_CURSOR_UP || key==A_JOY11 || (key==A_TAB&&trap->Key_IsDown(A_SHIFT));
        editor.focus=(editor.focus+count+(back?-1:1))%count;
    } else if (key==A_MOUSE1) {
        for (int n=0;n<count;++n) if (SWI_Hover(editor.hits[n].rect)) {
            const int id=editor.hits[n].id; editor.focus=n;
            if (isSlider(id) || id==Orbit || id==Zoom) {editor.drag=id;mouse();} else activate(id); break;
        }
    } else if (editor.focus>=0 && editor.focus<count) {
        const int id=editor.hits[editor.focus].id;
        if (key==A_ENTER || key==A_JOY0) activate(id);
        if (key==A_CURSOR_LEFT || key==A_JOY13) adjust(id,-1);
        if (key==A_CURSOR_RIGHT || key==A_JOY14) adjust(id,1);
    }
    return true;
}
}
void ST_PreviewTrailBlade(int slot,int blade,const vec3_t org,const vec3_t dir,float length,
                          int crystal,int color,float radius,int glow) {
    using namespace trailMenu;
    sampleBlade(slot,blade,org,dir,length,crystal,color);
    if (!glow || slot<0 || slot>=2 || blade<0 || blade>=MAX_BLADES) return;
    if (editor.collect) {
        if (!editor.legacy || !STB_Active(editor.values.data[stTrail::StyleOption])) return;
    } else {
        if (!STB_Active((int)trap->Cvar_VariableValue("st_trailStyle"))) return;
        trap->Cvar_Register(NULL,"st_trailMode","-1",CVAR_ARCHIVE);
        const int mode=(int)trap->Cvar_VariableValue("st_trailMode");
        if (mode==0 || (mode<0 && !trap->Cvar_VariableValue("cg_saberTrail"))) return;
    }
    stBladeLook_t look;
#define STB_READ(field,name,def,lo,hi) look.p##field=editor.collect?editor.values.data[stTrail::field##Option]:(int)trap->Cvar_VariableValue(#name);
    ST_TRAIL_CONTROLS(STB_READ)
#undef STB_READ
    const int now=uiInfo.uiDC.realTime;
    static int stamp=-1,remaining=0;
    if (stamp!=now) {stamp=now;remaining=2*STB_MAX_QUADS;}
    if (remaining<=0) return;
    int material=trap->R_RegisterShaderNoMip("gfx/st_crystals/rgbGlow");
    if (!material) material=trap->R_RegisterShaderNoMip("gfx/effects/whiteGlow");
    if (!material) return;
    vec3_t rgb,eye={0,0,0};
    STB_Color(crystal,color,rgb);
    float motion=0;
    if (editor.collect) {
        const Blade &b=editor.blades[slot][blade];
        if (b.count>1) {
            const Pose &n=b.samples[b.head], &o=b.samples[(b.head+79)%80];
            if (n.time>o.time) motion=2.f*Distance(n.tip,o.tip)/(n.time-o.time);
        }
    }
    stBladeBatch_t batch;
    STB_Build(&batch,&look,org,dir,eye,rgb,length,length,radius,now,slot*MAX_BLADES+blade,motion,0,glow);
    if (batch.count>remaining) batch.count=remaining;
    if (batch.count) {
        trap->R_AddPolysToScene(material,4,batch.verts,batch.count);
        remaining-=batch.count;
    }
}
