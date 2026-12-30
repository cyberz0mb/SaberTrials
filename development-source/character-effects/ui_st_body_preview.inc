#include "st_body_draw.inc"
namespace bodyPreview {
enum { Orbit=4860, Zoom, Replay };
static float orbit=0,zoom=100;
static int dragging=-1;
static float trackX,trackWidth;
static bool replay;
static stBody_t event;
static int began,previousStyle=-1,previousDuration,lastTime;
static unsigned serial;
static bool click(const stcHit_t &h) {
    if (h.id==Replay) { replay=true; return true; }
    if (h.id!=Orbit && h.id!=Zoom) return false;
    if (ssui.mouseActivation) { dragging=h.id; trackX=h.x; trackWidth=h.w; }
    return true;
}
static void move() {
    if (dragging<0 || trackWidth<=0) return;
    const float fraction=Com_Clamp(0,1,(uiInfo.uiDC.cursorx-trackX)/trackWidth);
    if (dragging==Orbit) orbit=360.f*fraction;
    else zoom=70.f+50.f*fraction;
}
static bool key(int key,qboolean down) {
    if (!down && key==A_MOUSE1) dragging=-1;
    if (!down || ssui.modal || ssui.field || (ssui.focus!=Orbit && ssui.focus!=Zoom)) return false;
    const int direction=(key==A_CURSOR_RIGHT || key==A_JOY14)?1:(key==A_CURSOR_LEFT || key==A_JOY13)?-1:0;
    if (!direction) return false;
    if (ssui.focus==Orbit) orbit=Com_Clamp(0,360,orbit+5*direction);
    else zoom=Com_Clamp(70,120,zoom+2*direction);
    return true;
}
static void cameraSlider(int id,float x,float y,float w) {
    const bool rotate=id==Orbit;
    const float t=rotate?orbit/360.f:(zoom-70.f)/50.f;
    const bool focused=ssui.focus==id || SCUI_Over(x,y+14,w,16);
    const float *accent=focused?scuGold:scuCyan;
    SCUI_Label(x,y,w-45,.58f,rotate?"Orbit":"Zoom",scuText);
    SCUI_Label(x+w-44,y,44,.54f,rotate?va("%d deg",(int)orbit):va("%d%%",(int)zoom),scuMuted);
    UI_FillRect(x,y+20,w,2,scuLine);
    UI_FillRect(x,y+20,w*t,2,accent);
    UI_FillRect(x+(w-3)*t,y+15,3,12,accent);
    SCUI_Hit(x,y+14,w,16,id,0,0);
}
static void draw(float x,float y,float w,float h) {
    char name[MAX_QPATH]; trap->Cvar_VariableStringBuffer("model",name,sizeof(name));
    setupRoom::load(setupRoom::player,name[0]?name:"kyle/default");
    const auto &player=setupRoom::player;
    if (!player.model) return;
    stBodyOptions_t o={};
#define ST_DRAFT(field,var,def,lo,hi) { const int index=setupNav::index(#var); o.field=index>=0?(int)Com_Clamp(lo,hi,SSUI_Call(101,index).number):def; }
    ST_BODY_CONTROLS(ST_DRAFT)
#undef ST_DRAFT
    const int now=uiInfo.uiDC.realTime;
    if (replay || previousStyle!=o.Style || previousDuration!=o.Duration || event.model!=player.model ||
        now<lastTime || now-lastTime>400 || now-began>1450+o.Duration+o.Persistence) {
        const int lastStyle=event.style;
        began=now; ST_BodyStart(&event,player.model,1,began+950,o.Style,++serial);
        if (o.Style==10 && event.style==lastStyle) event.style=1+event.style%9;
        replay=false;
    }
    previousStyle=o.Style;previousDuration=o.Duration;lastTime=now;
    const vec4_t background={.013f,.027f,.041f,1};
    UI_FillRect(x,y,w,h,background);
    refdef_t view={};
    view.x=(int)(x*uiInfo.uiDC.xscale); view.y=(int)(y*uiInfo.uiDC.yscale);
    view.width=(int)(w*uiInfo.uiDC.xscale); view.height=(int)(h*uiInfo.uiDC.yscale);
    if (!view.width || !view.height) return;
    view.rdflags=RDF_NOWORLDMODEL; view.time=now; view.fov_y=45;
    view.fov_x=RAD2DEG(2.f*atanf(tanf(DEG2RAD(22.5f))*view.width/view.height)); AxisClear(view.viewaxis);
    refEntity_t e={}; e.ghoul2=player.model; e.customSkin=player.skin; e.radius=160; e.renderfx=RF_NOSHADOW|RF_MINLIGHT;
    const float distance=8850.f/zoom;
    vec3_t angles={0,180.f+orbit,0}; AnglesToAxis(angles,e.axis); VectorSet(e.origin,distance,0,-5);
    for (int i=0;i<4;++i) e.shaderRGBA[i]=255;
    trap->R_ClearScene();
    vec3_t light={distance-36,-22,35},fill={distance-18,34,12};
    trap->R_AddLightToScene(light,160,1.f,.94f,.84f);
    trap->R_AddLightToScene(fill,90,.58f,.77f,1.f);
    if (now<event.start) trap->R_AddRefEntityToScene(&e);
    else if (!o.Style) {
        if (now-event.start<1500) {
            e.endTime=event.start; e.renderfx|=RF_DISINTEGRATE2; e.customShader=ST_BodyShader("gfx/effects/burn");
            trap->R_AddRefEntityToScene(&e);
            e.renderfx=(e.renderfx&~RF_DISINTEGRATE2)|RF_DISINTEGRATE1; e.customShader=0;
            trap->R_AddRefEntityToScene(&e);
        }
    } else {
        vec3_t wind={0,7,0},illumination={1,.92f,.85f};
        ST_BodyRender(&event,&o,&e,now,0,100,(int)trap->Cvar_VariableValue("st_bodySurfaceAPI"),wind,illumination,
                      view.viewaxis[1],view.viewaxis[2]);
    }
    trap->R_RenderScene(&view);
}
}
