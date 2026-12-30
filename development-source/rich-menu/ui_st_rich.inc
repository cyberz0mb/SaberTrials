/* Original transparent UI artwork. Shared by the four approved menus. */
#include "st_rich_type.h"
#include "st_main_core.h"
static vec4_t ruWhite={.91f,.97f,1,1},ruCyan={.02f,.83f,1,1},ruGold={1,.76f,.24f,1};
// Retail menus use lavender text on indigo, with amber for the active choice.
static const vec4_t classicInk={.035f,.053f,.19f,1}, classicPanel={.08f,.11f,.31f,1},
    classicLine={.31f,.32f,.61f,1}, classicTitle={.58f,.85f,1,1},
    classicText={.70f,.71f,1,1}, classicMuted={.60f,.64f,.82f,1}, classicGold={1,.682f,0,1};
static void RUI_UsePalette(bool classic) {
    static int previous=-1;
    if(previous==int(classic))return;
    float *colors[]={scuInk,scuPanel,scuLine,scuCyan,scuText,scuMuted,scuGold,ruWhite,ruCyan,ruGold};
    const float *retail[]={classicInk,classicPanel,classicLine,classicTitle,classicText,classicMuted,classicGold,colorWhite,classicTitle,classicGold};
    static vec4_t modern[ARRAY_LEN(colors)];
    for(int i=0;i<ARRAY_LEN(colors);++i) {
        if(previous<0)memcpy(modern[i],colors[i],sizeof(vec4_t));
        memcpy(colors[i],classic?retail[i]:modern[i],sizeof(vec4_t));
    }
    previous=classic;
}
qhandle_t ST_ClassicShader(const char*,const char*);
static void RUI_ClassicPanel(float x,float y,float w,float h) {
    trap->R_SetColor(NULL);
    UI_DrawHandlePic(x,y,w,h,ST_ClassicShader("ui/st_classic/popup","gfx/menus/menu_box_ingame"));
}
static void RUI_ClassicControl(float x,float y,float w,float h,bool active) {
    if (active && h>=4) {
        trap->R_SetColor(NULL);
        UI_DrawHandlePic(x,y,w,h,trap->R_RegisterShaderNoMip("gfx/menus/menu_buttonback"));
    }
}
static bool RUI_Ascii(const char* s){for(;*s;++s)if((unsigned char)*s<32||(unsigned char)*s>126)return false;return true;}
static float RUI_Width(const char* s,float scale){
 s=STML_Translate(s);
 if(themeClassic && !STML_UTF8(s))return trap->R_Font_StrLenPixels(s,trap->R_RegisterFont("ergoec"),scale*1.17f);
 if(!RUI_Ascii(s))return Text_Width(s,scale,FONT_MEDIUM);
 float w=0;for(;*s;++s){if(Q_IsColorString(s)){++s;continue;}w+=richAdvance[*s-32];}
 return w*scale*.43f*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
}
static float RUI_WideScale() {
 const auto &screen = uiInfo.uiDC.glconfig;
 return screen.vidWidth > 0 ? std::min(1.f, (16.f/9.f)*screen.vidHeight/screen.vidWidth) : 1.f;
}
static void RUI_Image(const char* name,float x,float y,float w,float h,const float* color=NULL){
 if(!strcmp(name,"wordmark")) w *= RUI_WideScale();
 char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/rich/%s",name);
 int shader=trap->R_RegisterShaderNoMip(path);if(!shader)return;trap->R_SetColor(color);UI_DrawHandlePic(x,y,w,h,shader);trap->R_SetColor(NULL);
}
// Preserve bevel widths when the same field art spans short values or long searches.
static void RUI_FieldArt(const char* name,float x,float y,float w,float h){
 if(themeClassic){RUI_ClassicControl(x,y,w,h,strstr(name,"focus")!=NULL);return;}
 char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/rich/%s",name);int shader=trap->R_RegisterShaderNoMip(path);if(!shader)return;
 float edge=std::min(w*.2f,std::min(h,24.f)*.55f*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale),vertical=std::min(h*.24f,6.f);
 float xs[]={x,x+edge,x+w-edge,x+w},us[]={0,.13f,.87f,1};
 float ys[]={y,y+vertical,y+h-vertical,y+h},vs[]={0,.24f,.76f,1};
 trap->R_SetColor(NULL);for(int j=0;j<3;++j)for(int i=0;i<3;++i)trap->R_DrawStretchPic(xs[i],ys[j],xs[i+1]-xs[i],ys[j+1]-ys[j],us[i],vs[j],us[i+1],vs[j+1],shader);
}
static void RUI_Text(float x,float y,float scale,const char* s,const float* color){
 s=STML_Translate(s);
 if(STML_Draw(x,y,scale,s,color))return;
 if(themeClassic){
  trap->R_Font_DrawString(x,y,s,color,trap->R_RegisterFont("ergoec"),-1,scale*1.17f);
  return;
 }
 if(!RUI_Ascii(s)){vec4_t c;memcpy(c,color,sizeof(c));Text_Paint(x,y,scale,c,s,0,0,ITEM_TEXTSTYLE_NORMAL,FONT_MEDIUM);return;}
 int shader=trap->R_RegisterShaderNoMip("ui/assets/sabertrials/rich/type");
 if(!shader){vec4_t c;memcpy(c,color,sizeof(c));Text_Paint(x,y,scale,c,s,0,0,ITEM_TEXTSTYLE_NORMAL,FONT_MEDIUM);return;}
 float unit=scale*.43f,aspect=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;vec4_t c;memcpy(c,color,sizeof(c));trap->R_SetColor(c);
 for(;*s;++s){if(Q_IsColorString(s)){int n=ColorIndex(s[1]);c[0]=g_color_table[n][0];c[1]=g_color_table[n][1];c[2]=g_color_table[n][2];trap->R_SetColor(c);++s;continue;}
  int i=*s-32;float u=(i%16)*64.f/1024,v=(i/16)*80.f/1024;
  trap->R_DrawStretchPic(x-6*unit*aspect,y-3*unit,64*unit*aspect,80*unit,u,v,u+64.f/1024,v+80.f/1024,shader);
  x+=richAdvance[i]*unit*aspect;
 }trap->R_SetColor(NULL);
}
static float RUI_CaptionY(float y, float h, const char* text, float scale) {
 if(themeClassic)return y+(h-trap->R_Font_HeightPixels(trap->R_RegisterFont("ergoec"),scale*1.17f))*.5f-3.f*scale;
 // Ink bounds from the 64 x 80 cells in the shipped type atlas.
 static const unsigned char top[] = {
  80,9,9,9,7,9,9,9,9,9,9,13,36,27,36,9,9,9,9,9,9,9,9,9,9,9,18,18,13,18,13,9,
  9,9,9,8,9,9,9,8,9,9,9,9,9,9,9,8,9,8,9,8,9,9,9,9,9,9,9,9,9,9,8,47,
  8,17,9,17,9,17,9,17,9,9,9,9,9,17,17,17,17,17,17,17,10,18,18,18,18,18,18,9,9,9,21
 };
 static const unsigned char bottom[] = {
  0,41,20,41,45,41,41,20,50,50,24,36,48,32,41,41,41,41,41,41,41,41,41,41,41,41,41,48,37,33,37,41,
  51,41,41,42,41,41,41,42,41,41,42,41,41,41,41,42,41,46,41,42,41,42,41,41,41,41,41,50,41,50,25,50,
  13,41,41,41,41,41,41,50,41,41,50,41,41,41,41,41,50,50,41,41,41,41,41,41,41,50,41,50,51,50,29
 };
 static_assert(ARRAY_LEN(top) == 95 && ARRAY_LEN(bottom) == 95, "Saber Trials glyph count");
 text = STML_Translate(text);
 float center = 10.8f;
 if (RUI_Ascii(text)) {
  int first = 80, last = 0;
  for (; *text; ++text) {
   if (Q_IsColorString(text)) { ++text; continue; }
   const unsigned char glyph = *text - ' ';
   first = std::min(first, int(top[glyph]));
   last = std::max(last, int(bottom[glyph]));
  }
  if (last > first) center = (.5f * (first + last) - 3.f) * .43f;
 }
 return y + h * .5f - center * scale;
}

static void RUI_ButtonLabel(float x, float y, float w, float h, float scale,
                            const char* text, const float* color, int align = ITEM_ALIGN_CENTER,
                            float padding = 0.f) {
 if (w <= 2.f || h <= 5.f || !text || !*text) return;
 const float inset = std::min(w * .24f, padding > 0.f ? padding : std::min(12.f, w * .12f));
 const float available = w - 2 * inset;
 scale = std::min(scale, (h - 5.f) / 22.f);
 float width = RUI_Width(text, scale);
 if (width > available) {
  scale *= available / width;
  width = RUI_Width(text, scale);
 }
 const float left = align == ITEM_ALIGN_LEFT ? x + inset :
                    align == ITEM_ALIGN_RIGHT ? x + w - inset - width : x + (w - width) * .5f;
 RUI_Text(left, RUI_CaptionY(y, h, text, scale), scale, text, color);
}
static bool RUI_Motion(){return !themeClassic && trap->Cvar_VariableValue("st_menuMotion")!=0;}
static void RUI_Light(const std::vector<stmain::Point>& path,float phase,const float* color,float size=6){
 float total=stmain::length(path,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);if(total<=0)return;
 float aspect=uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
 for(int i=15;i>=0;--i){float t=i/15.f;auto p=stmain::sample(path,phase-t*22*uiInfo.uiDC.xscale/total,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);
  vec4_t c={color[0],color[1],color[2],.26f*(1-t)*(1-t)};RUI_Image("glow",p.x-size*aspect,p.y-size,size*2*aspect,size*2,c);
  c[0]=c[1]=c[2]=1;c[3]=.65f*(1-t)*(1-t);RUI_Image("glow",p.x-1.2f*aspect,p.y-1.2f,2.4f*aspect,2.4f,c);
  if(!i){auto next=stmain::sample(path,phase+.002f,uiInfo.uiDC.xscale,uiInfo.uiDC.yscale);bool horizontal=fabs((next.x-p.x)*uiInfo.uiDC.xscale)>=fabs((next.y-p.y)*uiInfo.uiDC.yscale);float w=(horizontal?20.f:3.f)*aspect,h=horizontal?3.f:20.f;c[3]=.85f;RUI_Image("glow",p.x-w/2,p.y-h/2,w,h,c);}
 }
}
static void RUI_Control(float x,float y,float w,float h,const char* kind,bool selected,bool focus,bool mirror=false){
 if(themeClassic){
  if(!strcmp(kind,"panel"))return; // Model previews share this area.
  else RUI_ClassicControl(x,y,w,h,selected||focus);
  return;
 }
 char art[32];Com_sprintf(art,sizeof(art),"%s_%s",kind,selected||focus?"focus":"idle");
 if(!strcmp(kind,"field")||!strcmp(kind,"panel"))RUI_FieldArt(art,x-1,y-1,w+2,h+2);
 else RUI_Image(art,x-1,y-1,mirror ? -(w+2) : w+2,h+2);
 if((focus||selected)&&RUI_Motion()){
  std::vector<stmain::Point> p={{x+2,y},{x+w-2,y},{x+w,y+h-5},{x+w-5,y+h},{x,y+h},{x,y+5},{x+2,y}};
  if (mirror) for (auto& point : p) point.x = 2*x+w-point.x;
  RUI_Light(p,stmain::phase(uiInfo.uiDC.realTime,true,2800),ruCyan,3.5f);
 }
}
static int RUI_Page(){menuDef_t* m=Menu_GetFocused();if(!m)return 0;const char* n=m->window.name;
 if(!Q_stricmp(n,"playerMenu")||!Q_stricmp(n,"ingame_player"))return 1;
 if(!Q_stricmp(n,"controlsMenu")||!Q_stricmp(n,"ingame_controls"))return 2;
 if(!Q_stricmp(n,"setup_menu")||!Q_stricmp(n,"ingame_setup"))return 3;return 0;
}
static bool RUI_Connected(){uiClientState_t s;trap->GetClientState(&s);return s.connState==CA_ACTIVE;}
static qboolean RUI_IsFullscreen(){if(RUI_Page())return RUI_Connected()?qfalse:qtrue;return Menus_AnyFullScreenVisible();}
static bool SSUI_CameraView();
static void RUI_Background(){
 if(!RUI_Page())return;menuDef_t* m=Menu_GetFocused();m->fullScreen=qfalse;m->window.style=0;m->window.background=0;m->window.backColor[3]=0;
 if(themeClassic) {
  const auto panel=trap->R_RegisterShaderNoMip("gfx/menus/menu_box_ingame");
  trap->R_SetColor(NULL);
  if(SSUI_CameraView()) {
   UI_DrawHandlePic(0,0,640,179,panel);
   UI_DrawHandlePic(0,179,274,254,panel);
   UI_DrawHandlePic(0,433,640,47,panel);
  }else if(RUI_Connected())UI_DrawHandlePic(0,0,640,480,panel);
  else RUI_ClassicPanel(0,0,640,480);
  return;
 }
 const vec4_t plain={.023f,.055f,.078f,1},body={.023f,.059f,.082f,.97f},shade={.002f,.012f,.019f,.72f};
 const bool camera=SSUI_CameraView();
 if(!RUI_Connected())UI_FillRect(0,0,640,480,plain);
 else{
  UI_FillRect(0,0,640,camera?179:480,shade);
  // Darken the header edge behind the native HUD without changing HUD settings.
  for(int i=0;i<40;++i){vec4_t fade={plain[0],plain[1],plain[2],i/39.f};UI_FillRect(450+i*2.5f,0,2.5f,147,fade);}
  UI_FillRect(550,0,90,147,plain);
 }
 vec4_t opaque={body[0],body[1],body[2],1};
 if(camera){
  const vec4_t preview={.002f,.012f,.019f,.15f};
  UI_FillRect(0,179,274,254,opaque);
  UI_FillRect(274,179,366,254,preview);
  UI_FillRect(0,433,640,47,opaque);
 }else UI_FillRect(0,147,640,333,opaque);
}
static void RUI_Shell(){
 if(themeClassic){
  UI_DrawHandlePic(0,0,640,46,trap->R_RegisterShaderNoMip("gfx/menus/menu_blendbox"));
  const int page=RUI_Page();
  const char* title=STML_Translate(page==1?"Profile":page==2?"Controls":page==3?"Setup":"Saber Trials");
  if(!STML_Draw(20,14,.85f,title,colorWhite))
   trap->R_Font_DrawString(20,14,title,colorWhite,MenuFontToHandle(3),-1,.85f);
  UI_FillRect(10,446,620,1,classicLine);
  return;
 }
 RUI_Image("page_frame",0,0,640,480);RUI_Image("wordmark",32,20,143,15);
 vec4_t glint={1,.74f,.22f,.8f};RUI_Image("glow",52,42,100,3,glint);
 if(RUI_Motion()){
  const std::vector<stmain::Point> p={{6,27},{19,9},{620,9},{634,27},{634,451},{620,468},{21,468},{6,451},{6,27}};
  for(int i=0;i<4;++i)RUI_Light(p,stmain::phase(uiInfo.uiDC.realTime,true,12000)+i*.25f,ruCyan);
 }
}
static void RUI_Divider(float x,float y,float w){const vec4_t c={.08f,.38f,.46f,.8f};UI_FillRect(x,y,w,.45f,themeClassic?classicLine:c);}
