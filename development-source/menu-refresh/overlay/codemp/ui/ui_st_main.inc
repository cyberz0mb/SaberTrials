/* Approved main-menu shell; native actions/input and cinematic playback remain native. */
#include "st_main_core.h"
#include "st_main_geometry.h"
#include "ui_st_brand.inc"
static const vec4_t smWhite={.89f,.96f,1,1},smCyan={.03f,.80f,1,1},smGold={1,.75f,.22f,1};
static struct {int heads;stmain::Point first;bool motion;char focus[32];} smFrame;
static bool SMUI_IsRoot(menuDef_t* m){return m&&(!Q_stricmp(m->window.name,"main")||!Q_stricmp(m->window.name,"mainMenu"));}
static void SMUI_Image(const char* name,float x,float y,float w,float h,const float* color=NULL){
 int shader=trap->R_RegisterShaderNoMip(name);if(!shader)return;trap->R_SetColor(color);UI_DrawHandlePic(x,y,w,h,shader);trap->R_SetColor(NULL);
}
static void SMUI_Text(float x,float y,float width,float scale,const char* text,const float* color,int font=FONT_SMALL2,bool center=false){
 vec4_t c;memcpy(c,color,sizeof(c));float length=Text_Width(text,scale,font);if(length>width){scale*=width/length;length=width;}
 Text_Paint(center?x+(width-length)/2:x,y,scale,c,text,0,0,ITEM_TEXTSTYLE_NORMAL,font);
}
static void SMUI_Icon(const char* name,float cx,float y,float height,const float* color=smWhite){
 float width=height*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;SMUI_Image(name,cx-width/2,y,width,height,color);
}
static void SMUI_Beam(const std::vector<stmain::Point>& path,float phase,float tail,float size,const float* color){
 float total=stmain::length(path,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);if(total<=0)return;
 float fraction=tail*uiInfo.uiDC.xscale/total;
 for(int i=23;i>=0;--i){float t=i/23.f;auto p=stmain::sample(path,phase-t*fraction,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);
  vec4_t c={color[0],color[1],color[2],.20f*(1-t)*(1-t)};
  float w=size*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;SMUI_Image("ui/assets/sabertrials/main/glow",p.x-w/2,p.y-size/2,w,size,c);
  c[0]=1+(color[0]-1)*t;c[1]=1+(color[1]-1)*t;c[2]=1+(color[2]-1)*t;c[3]=.40f*(1-t)*(1-t);
  float core=size*.38f;w=core*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;SMUI_Image("ui/assets/sabertrials/main/glow",p.x-w/2,p.y-core/2,w,core,c);
  if(i==0){if(!smFrame.heads)smFrame.first=p;++smFrame.heads;c[0]=c[1]=c[2]=1;c[3]=.9f;auto next=stmain::sample(path,phase+.002f,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);bool horizontal=fabs((next.x-p.x)*uiInfo.uiDC.xscale)>=fabs((next.y-p.y)*uiInfo.uiDC.yscale);float h=horizontal?3.f:24.f;w=(horizontal?24.f:3.f)*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;SMUI_Image("ui/assets/sabertrials/main/glow",p.x-w/2,p.y-h/2,w,h,c);}
 }
}
static bool SMUI_Focus(menuDef_t* root,const char* name){
 itemDef_t* item=Menu_FindItemByName(root,name);const bool focus=Menu_GetFocused()==root&&item&&(item->window.flags&WINDOW_HASFOCUS);
 if(focus)Q_strncpyz(smFrame.focus,name,sizeof(smFrame.focus));
 return focus;
}
static void SMUI_Link(menuDef_t* root,const char* name,const char* label,float right,float y){
 const float lit=refresh::ease(refresh::key(right,y,11),SMUI_Focus(root,name)),width=RUI_Width(label,.66f);
 vec4_t color;for(int i=0;i<4;++i)color[i]=refresh::muted[i]+(refresh::text[i]-refresh::muted[i])*lit;
 RUI_Text(right-width,y,.66f,label,color);refresh::blade(right-width,y+17,width,refresh::cyan,lit,1,1.2f);
}
static void SMUI_Draw(menuDef_t* root){
 static int opened=-1000,painted=-1000;
 const int time=uiInfo.uiDC.realTime;if(time<painted||time-painted>250)opened=time;painted=time;
 smFrame.motion=refresh::motion();smFrame.focus[0]=0;
 const float sx=refresh::aspect();
 refresh::fill(0,0,640,480,refresh::ink,.14f);refresh::shades(400);
 smFrame.heads=refresh::motes(&smFrame.first);
 const float stage=refresh::arrive(opened,3,420);
 refresh::image("hologram",400,58,232,356,refresh::cyan,.20f*stage);
 ST_ProfileStageOpen(404,84,224,340);
 ST_DrawMenuTitle();
 const struct {const char *label,*about;} text[]={
  {"Play","Servers, quick match, solo and tournaments"},{"Profile","Your fighter, saber and name"},
  {"Controls","Keys, mouse and gamepad"},{"Setup","Graphics, audio, interface and camera"},
  {"Community","Everything outside the arena"},{"Exit","Leave the game"}};
 static_assert(ARRAY_LEN(text)==ARRAY_LEN(smButtons),"main menu text");
 const char* about=NULL;
 for(int i=0;i<(int)ARRAY_LEN(smButtons);++i){
  const auto& button=smButtons[i];
  const bool focus=SMUI_Focus(root,button.name);
  const float lit=refresh::ease(refresh::key(0,button.y,10),focus,150),in=refresh::arrive(opened,i,260,38);
  if(focus)about=text[i].about;
  if(in<=0)continue;
  // Gold marks the one main action; every other focused item is cyan.
  const float* accent=i?refresh::cyan:refresh::gold;
  const float x=31+(in-1)*22+9*lit;
  refresh::image("plate",10,button.y+1,186,37,accent,.46f*lit);
  refresh::blade(x-1,button.y+38,198-x,accent,lit,1,2.3f);
  vec4_t color;for(int n=0;n<3;++n)color[n]=refresh::muted[n]+(1-refresh::muted[n])*lit;color[3]=in;
  char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/%s",button.icon);
  SMUI_Icon(path,x+9*sx/.75f,button.y+11,17,color);
  const float scale=std::min(1.02f+.05f*lit,(1.02f+.05f*lit)*140/std::max(1.f,RUI_Width(text[i].label,1.02f+.05f*lit)));
  RUI_Text(x+25,button.y+20-10.8f*scale,scale,text[i].label,color);
 }
 if(about)RUI_Text(32,442,.62f,about,refresh::muted);
 SMUI_Link(root,"account_link","Account / Log in",616,31);
 char motion[80];trap->Cvar_VariableStringBuffer("st_uiMenuMotionLabel",motion,sizeof(motion));
 SMUI_Link(root,"motion",motion,616,442);
}
// The exit question, drawn here so it matches the page behind it. Its buttons
// are still the script's own items, which keeps their actions and focus.
static void SMUI_Exit(menuDef_t* menu){
 static int opened=-1000,painted=-1000;
 const int time=uiInfo.uiDC.realTime;if(time<painted||time-painted>250)opened=time;painted=time;
 const float in=refresh::arrive(opened,0,220),y=168+(1-in)*8;
 refresh::fill(0,0,640,480,refresh::ink,.66f*in);
 refresh::fill(190,y,260,130,refresh::ink,.94f*in);
 refresh::blade(190,y,260,refresh::cyan,in);
 RUI_Text(208,y+17,.98f,"Exit Saber Trials?",refresh::text);
 RUI_ButtonLabel(207,y+43,230,22,.64f,"You will return to your desktop.",refresh::muted,ITEM_ALIGN_LEFT,1);
 const struct {const char *name,*label;float x;} buttons[]={{"back","Stay",208},{"confirm","Quit game",325}};
 for(const auto& button:buttons){
  itemDef_t* item=Menu_FindItemByName(menu,button.name);if(!item)continue;
  item->window.rect.x=button.x;item->window.rect.y=252;item->window.rect.w=107;item->window.rect.h=28;
  const float lit=refresh::ease(refresh::key(button.x,252,12),(item->window.flags&WINDOW_HASFOCUS)!=0);
  refresh::button(button.x,252+(1-in)*8,107,28,lit);
  if(lit>0)refresh::blade(button.x+3,280,101,refresh::cyan,lit);
  RUI_ButtonLabel(button.x,252+(1-in)*8,107,28,.72f,button.label,refresh::text);
 }
}
static bool SMUI_Paint(){
 menuDef_t* top=Menu_GetFocused();if(!top)return false;menuDef_t* root=SMUI_IsRoot(top)?top:NULL;
 if(!root&&(!Q_stricmp(top->window.name,"st_main_exit")||!Q_stricmp(top->window.name,"st_main_account"))){
  for(const char* name:{"main","mainMenu"}){menuDef_t* m=Menus_FindByName(name);if(m&&(m->window.flags&WINDOW_VISIBLE)){root=m;break;}}
 }
 if(!root)return false;Menu_Paint(root,qtrue);SMUI_Draw(root);
 if(top!=root){
  if(!Q_stricmp(top->window.name,"st_main_exit"))SMUI_Exit(top);
  else {refresh::fill(0,0,640,480,refresh::ink,.66f);Menu_Paint(top,qtrue);}
 }
 return true;
}
// The legacy setfocus script leaves cursorItem stale on reopening. Synchronize
// it before native navigation; translate the same gamepad keys as the other pages.
static qboolean SMUI_Key(int key,qboolean down){
 menuDef_t* m=Menu_GetFocused();if(!SMUI_IsRoot(m)&&(!m||(Q_stricmp(m->window.name,"st_main_exit")&&Q_stricmp(m->window.name,"st_main_account"))))return qfalse;
 if(down&&(key==A_ESCAPE||key==A_JOY1))refresh::play(SMUI_IsRoot(m)?refresh::Sound::Open:refresh::Sound::Back);
 int translated=key;
 if(key==A_JOY0)translated=A_ENTER;else if(key==A_JOY1)translated=A_ESCAPE;
 else if(key==A_JOY11)translated=A_CURSOR_UP;else if(key==A_JOY12)translated=A_CURSOR_DOWN;
 else if(key!=A_CURSOR_UP&&key!=A_CURSOR_DOWN&&key!=A_TAB&&key!=A_ENTER&&key!=A_KP_ENTER)return qfalse;
 for(int i=0;i<m->itemCount;++i)if(m->items[i]->window.flags&WINDOW_HASFOCUS){m->cursorItem=i;break;}
 Menu_HandleKey(m,translated,down);return qtrue;
}
#ifdef ST_CONTROLS_QA
static const char* SMUI_Arg(int n){static char a[4][256];trap->Cmd_Argv(n,a[n%4],sizeof(a[0]));return a[n%4];}
qboolean ST_MainQA(){
 if(Q_stricmp(SMUI_Arg(0),"st_mainqa"))return qfalse;const char* op=SMUI_Arg(1);const char* a=SMUI_Arg(2);
 auto fail=[](const char* why){Com_Printf("ST_MAIN_FAIL %s\n",why);};menuDef_t* m=Menu_GetFocused();
 if(!strcmp(op,"click")||!strcmp(op,"focus")){
  itemDef_t* item=m?Menu_FindItemByName(m,a):NULL;if(!item)fail("native target missing");
  else{uiInfo.uiDC.cursorx=item->window.rect.x+item->window.rect.w*.4f;uiInfo.uiDC.cursory=item->window.rect.y+item->window.rect.h/2;
   Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);if(!strcmp(op,"click")){Menu_HandleKey(m,A_MOUSE1,qtrue);Menu_HandleKey(m,A_MOUSE1,qfalse);}}
 }else if(!strcmp(op,"next")){if(m)SMUI_Key(A_CURSOR_DOWN,qtrue);else fail("keyboard menu missing");}
 else if(!strcmp(op,"controller")){if(m)SMUI_Key(A_JOY0,qtrue);else fail("controller menu missing");}
 else if(!strcmp(op,"assertmenu")){if(!m||Q_stricmp(a,m->window.name))fail("native destination mismatch");}
 else if(!strcmp(op,"assertroot")){if(!SMUI_IsRoot(m))fail("main-menu alias missing");}
 else if(!strcmp(op,"assertmotion")){if(smFrame.motion!=(atoi(a)!=0))fail("motion state mismatch");if(smFrame.motion?smFrame.heads<6:smFrame.heads!=0)fail("moving lights ignore motion preference");}
 else if(!strcmp(op,"sample"))Com_Printf("ST_MAIN_ANIM motion=%d heads=%d x=%.3f y=%.3f focus=%s\n",smFrame.motion,smFrame.heads,smFrame.first.x,smFrame.first.y,smFrame.focus);
 else if(!strcmp(op,"assertfocus")){if(strcmp(a,smFrame.focus))fail("hover does not light native button");}
 else fail("unknown QA operation");return qtrue;
}
#endif
