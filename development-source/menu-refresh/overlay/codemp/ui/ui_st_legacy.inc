/* Presentation bridge for the remaining native multiplayer menus. */
static struct {menuDef_t* top;itemDef_t* item;bool connected,bypass;qhandle_t focusArt[3];} lui;
#ifdef ST_CONTROLS_QA
static char luiLastTheme[64];
#endif

#include "ui_pause_panels.inc"
static bool LUI_Name(const char* a,const char* b){return a&&Q_stricmp(a,b)==0;}
static bool LUI_Menu(const menuDef_t* m){
 if(!m||!m->window.name||!m->window.name[0])return false;
 const char* n=m->window.name;
 return !LUI_Name(n,"main")&&!LUI_Name(n,"mainMenu")&&!LUI_Name(n,"playerMenu")&&!LUI_Name(n,"ingame_player")&&
  !LUI_Name(n,"controlsMenu")&&!LUI_Name(n,"ingame_controls")&&!LUI_Name(n,"setup_menu")&&!LUI_Name(n,"ingame_setup");
}
static bool LUI_Rail(const menuDef_t* m){return LUI_Name(m->window.name,"multiplayermenu")||LUI_Name(m->window.name,"ingame");}
static bool LUI_Full(const menuDef_t* m){
 // The refreshed look gives these in-game panels the whole screen.
 if(!themeClassic&&(LUI_Name(m->window.name,"ingame_player2")||LUI_Name(m->window.name,"ingame_playerforce")||LUI_Name(m->window.name,"videowarningMenu")))return true;
 return m->fullScreen||(m->window.rect.w>=630&&m->window.rect.h>=470&&!(m->window.flags&WINDOW_POPUP));}
static bool LUI_OwnsScreen(const menuDef_t* m){return !LUI_Menu(m)||LUI_Rail(m)||LUI_Full(m);}
static bool LUI_MainModal(const menuDef_t* m){return LUI_Name(m->window.name,"st_main_account")||LUI_Name(m->window.name,"st_main_exit");}
static bool LUI_BesidePause(const char* n){
 for(const char* name:{"ingame_join","st_join_choices","ingame_addbot","ingame_vote","st_pause_vote","st_pause_about","st_pause_tools",
  "st_pause_exit","st_pause_respawn","st_pause_disconnect","st_pause_quit"})if(LUI_Name(n,name))return true;
 return false;
}
// The pause list stays in view, dimmed, while one of its panels is open next to it.
menuDef_t* ST_PauseBeneath(){
 if(themeClassic||!lui.top||!RUI_Connected()||!LUI_BesidePause(lui.top->window.name))return NULL;
 menuDef_t* pause=Menus_FindByName("ingame");
 return pause&&pause!=lui.top&&(pause->window.flags&WINDOW_VISIBLE)?pause:NULL;
}
static void LUI_BeginFrame(menuDef_t* forced=NULL){
 if(ST_ClassicLayout()){lui.top=NULL;lui.item=NULL;return;}
 lui.top=forced?forced:Menu_GetFocused();lui.item=NULL;lui.connected=RUI_Connected();lui.bypass=false;
 if(!LUI_Menu(lui.top)||LUI_MainModal(lui.top))return;
 lui.focusArt[0]=trap->R_RegisterShaderNoMip("ui/assets/sabertrials/focus");
 lui.focusArt[1]=trap->R_RegisterShaderNoMip("ui/assets/sabertrials/pause_focus");
 lui.focusArt[2]=trap->R_RegisterShaderNoMip("ui/assets/sabertrials/profile_name_glow");
 if(!themeClassic){
  const menuDef_t* pause=Menus_FindByName("ingame");
  const bool besidePause=ST_PauseBeneath()||lui.connected&&!LUI_Full(lui.top)&&pause&&(pause->window.flags&WINDOW_VISIBLE)&&!ST_PausePanel(lui.top);
  if(LUI_Name(lui.top->window.name,"ingame")||besidePause){
   refresh::fill(0,0,640,480,refresh::ink,.50f);
   refresh::image("shade_left",0,0,360,480,refresh::ink,.92f);
   refresh::image("shade_bottom",0,330,640,150,refresh::ink,.70f);
  }else shell::backdrop();
  return;
 }
 const vec4_t plain={.023f,.055f,.078f,1},shade={.002f,.012f,.019f,.72f};
 if(!lui.connected||!LUI_Name(lui.top->window.name,"multiplayermenu"))UI_FillRect(0,0,640,480,lui.connected?shade:plain);
}
static void LUI_EndFrame(){lui.top=NULL;lui.item=NULL;}
static qboolean LUI_IsFullscreen(){
 if(identityMenu::page==identityMenu::LivePlate)return qfalse;
#ifdef ST_CONTROLS_QA
 if(uiInfo.inGameLoad && trap->Cvar_VariableValue("ui_stOfflinePauseFixture"))return qtrue;
#endif
 if(ST_ClassicLayout())return Menus_AnyFullScreenVisible();
 menuDef_t* m=Menu_GetFocused();if(LUI_Menu(m))return RUI_Connected()?qfalse:qtrue;
 return RUI_IsFullscreen();
}
qboolean ST_LegacyShouldPaint(menuDef_t* m){
 if(const menuDef_t* pause=ST_PauseBeneath())return m==pause||m==lui.top?qtrue:qfalse;
 if(!LUI_Menu(lui.top)||m==lui.top||(lui.top->window.flags&WINDOW_POPUP))return qtrue;
 // The focused full page owns the canvas; legacy full pages sometimes leave
 // their parent visible. Keep underlying layers for actual popups.
 return !LUI_Full(lui.top)?qtrue:qfalse;
}
static void LUI_Panel(float x,float y,float w,float h,bool gold=false){
 if(w<=0||h<=0)return;
 if(!themeClassic){shell::card(x,y,w,h,.56f);return;}
 const vec4_t panel={.008f,.032f,.048f,.98f};
 UI_FillRect(x+1,y+1,w-2,h-2,themeClassic?classicInk:panel);
 RUI_FieldArt(gold?"panel_idle":"field_idle",x,y,w,h);
}
static void LUI_Frame(){
 if(themeClassic){
  UI_DrawHandlePic(0,0,640,28,trap->R_RegisterShaderNoMip("gfx/menus/menu_blendbox"));
  return;
 }
}
#include "ui_st_about_server.inc"
namespace places{static bool row(const itemDef_t*);static void rowBack(const itemDef_t*);static rectDef_t rowField(const itemDef_t*);}
static void LUI_BeginMenu(menuDef_t*);
static void LUI_EndMenu(menuDef_t*);

qboolean ST_LegacyMenuBegin(menuDef_t* m){
 if(!lui.top||!LUI_Menu(m))return qfalse;
 const auto& r=m->window.rect;
 if(!themeClassic){LUI_BeginMenu(m);return qtrue;}
 if(LUI_Name(m->window.name,"multiplayermenu")){
  SMUI_Image("ui/assets/sabertrials/arena.tga",0,0,640,480);
  const vec4_t shade={.002f,.012f,.019f,.57f};UI_FillRect(0,0,640,480,shade);
  RUI_Image("logo",180,28,280,85);
 }else if(LUI_Name(m->window.name,"ingame")){
  if(trap->Cvar_VariableValue("st_uiPauseShell")!=0)RUI_Image("wordmark",30,63,153,15);
 }else if(LUI_Name(m->window.name,"joinserver")){
  RUI_Image("wordmark",18,10,132,13);
  SCUI_Label(162,10,90,.70f,"Find a Server",ruWhite);
 }else if(LUI_Name(m->window.name,"Connect")){
  ST_DrawBrand(105, 24, 153, 111, .62f);
 }else if(!LUI_Full(m)&&r.w>40&&r.h>26&&r.w<628){
  LUI_Panel(r.x,r.y,r.w,r.h,true);
  if(LUI_Name(m->window.name,"ingame_about"))LUI_AboutServer(r);
  if(LUI_Name(m->window.name,"ingame_playerforce"))for(int j=0;j<m->itemCount;++j){
   const auto* i=m->items[j];if(i->window.ownerDraw!=UI_FORCE_RANK_LEVITATION||i->text)continue;
   for(int rank=1;rank<=3;++rank){char label[2]={char('0'+rank),0};float cx=i->window.rect.x+i->textalignx+8+(rank-1)*20;RUI_Text(cx-RUI_Width(label,.64f)/2,r.y+112,.64f,label,ruCyan);}break;
  }
 }
 return qtrue;
}
void ST_LegacyMenuEnd(menuDef_t* m){
 if(!lui.top||!LUI_Menu(m))return;
 if(!themeClassic)LUI_EndMenu(m);
 if(m==ST_PauseBeneath())refresh::fill(0,0,640,480,refresh::ink,.50f);
#ifdef ST_CONTROLS_QA
 if(m==lui.top)Q_strncpyz(luiLastTheme,m->window.name,sizeof(luiLastTheme));
#endif
 if (m == lui.top && ST_PausePanel(m)) {
  const menuDef_t *pause = Menus_FindByName("ingame");
  if (pause && (pause->window.flags & WINDOW_VISIBLE)) LUI_Frame();
 } else if((m==lui.top||LUI_Rail(m))&&(LUI_Full(m)||LUI_Rail(m))&&!LUI_MainModal(m))LUI_Frame();
}
static bool LUI_EndWith(const char* s,const char* suffix){size_t n=s?strlen(s):0,k=strlen(suffix);return n>=k&&!Q_stricmp(s+n-k,suffix);}
static bool LUI_Ghost(const itemDef_t* i,const menuDef_t* m){
 if(!(i->window.flags&WINDOW_DECORATION))return false;
 if(i->window.background)for(qhandle_t shader:lui.focusArt)if(i->window.background==shader)return true;
 const char* n=i->window.name;if(!n)return false;
 if(LUI_EndWith(n,"_glow")||!Q_stricmpn(n,"mainhighlight",13)||LUI_Name(n,"button_glow2")||LUI_Name(n,"applyjoinbutton"))return true;
 if(LUI_Name(n,"st_editor_arena")||LUI_Name(n,"st_editor_shade")||LUI_Name(n,"st_editor_edge")||LUI_Name(n,"st_editor_cardedge")||LUI_Name(n,"arena")||LUI_Name(n,"shade"))return true;
 const bool rules = !Q_stricmpn(m->window.name, "rulesMenu", 9);
 if (rules && LUI_Name(n, "st_editor_ruledetails")) return true;
 if (LUI_Name(m->window.name, "rulesMenu_games") && LUI_Name(n, "setup_background")) return true;
 if(LUI_Name(n,"background_pic"))return i->window.rect.w>=m->window.rect.w-3&&i->window.rect.h>=m->window.rect.h-3;
 if(LUI_Rail(m))return LUI_EndWith(n,"_icon")||LUI_EndWith(n,"_line")||LUI_Name(n,"rail")||LUI_Name(n,"rail_edge")||LUI_Name(n,"brand")||LUI_Name(n,"starwars")||LUI_Name(n,"multiplayer")||LUI_Name(n,"section")||LUI_Name(n,"subtitle")||LUI_Name(n,"rank_note");
 if(LUI_Name(m->window.name,"joinserver")&&LUI_Name(n,"join_title"))return true;
 if(LUI_Name(m->window.name,"Connect")&&LUI_Name(n,"miniFrame"))return true;
 // The two Force title items share a name; retain the title and omit the old instruction.
 if(LUI_Name(m->window.name,"ingame_playerforce")&&(LUI_Name(n,"forceranktitle2")||(LUI_Name(n,"playerconfigtitle")&&i->text&&LUI_Name(i->text,"@MENUS_SPEND_YOUR_POINTS_BY"))))return true;
 return false;
}
static const char* LUI_RailIcon(const char* n){
 struct Icon {const char* id;const char* art;};static const Icon icons[]={
  {"joinserver_button","join"},{"startserver_button","settings"},{"quickserver_button","play"},{"playdemo_button","camera"},{"ranked","rank"},{"tournament","trophy"},{"rules_button","info"},
  {"about","info"},{"join","join"},{"find_server","stream"},{"player","player"},{"vote","vote"},{"controls","controls"},{"setup","settings"},{"photo","camera"},{"respawn","refresh"},{"exit","exit"},{"account_link","player"},{"server_menu","info"},{"st_music","play"},{"rcon_admin","rank"},{"resume","play"},{"pugqueue","join"}};
 for(const auto& e:icons)if(LUI_Name(n,e.id))return e.art;return NULL;
}
static bool LUI_RightRail(const itemDef_t* i){
 const auto *menu = static_cast<const menuDef_t *>(i->parent);
 return LUI_Name(menu->window.name,"ingame") && i->window.rectClient.x >= menu->window.rect.w * .5f;
}
static bool LUI_Button(const itemDef_t* i){
 return !(i->window.flags&WINDOW_DECORATION)&&i->window.foreColor[3]>.05f&&i->text&&i->text[0]&&i->window.rect.w>=20&&i->window.rect.h>=13&&
  (i->type==ITEM_TYPE_BUTTON||(i->type==ITEM_TYPE_TEXT&&i->action));
}
static bool LUI_Value(const itemDef_t* i){return i->type==ITEM_TYPE_EDITFIELD||i->type==ITEM_TYPE_NUMERICFIELD||i->type==ITEM_TYPE_MULTI||i->type==ITEM_TYPE_YESNO||i->type==ITEM_TYPE_BIND;}
static bool LUI_Focus(const itemDef_t* i){return i->parent==lui.top&&(i->window.flags&WINDOW_HASFOCUS);}
static bool LUI_CenterAction(const char* name){
 return LUI_Name(name,"back")||LUI_Name(name,"apply")||LUI_Name(name,"cancel")||LUI_Name(name,"done")||
  LUI_Name(name,"yes")||LUI_Name(name,"no")||LUI_Name(name,"previous")||LUI_Name(name,"next");
}
static bool LUI_Selected(const itemDef_t* item){
 if(item->window.foreColor[0]<=.95f)return false;
 const char* group=item->window.group;
 const char* name=item->window.name;
 return LUI_EndWith(group,"_submenu")||LUI_Name(group,"grpbutton")||LUI_Name(group,"grpTabs")||
  (name&&!Q_stricmpn(name,"typebut_",8));
}
static bool LUI_Primary(const char* name){
 return LUI_Name(name,"applyjoin")||LUI_Name(name,"applycurrent")||LUI_Name(name,"newgame_begin")||
  LUI_Name(name,"join_button")||LUI_Name(name,"accept")||LUI_Name(name,"apply")||
  (!themeClassic&&(LUI_Name(name,"begin")||LUI_Name(name,"next_button")));
}
#include "ui_st_selection.inc"
extern qboolean Item_EnableShowViaCvar(itemDef_t*,int);
#include "ui_st_legacy_layout.inc"

int ST_LegacyItemWindow(itemDef_t* i){
 auto* m=(menuDef_t*)i->parent;if(!lui.top||!LUI_Menu(m))return 0;
 if(LUI_Ghost(i,m))return 2;
 if(!themeClassic&&(LUI_BrandItem(i)||LUI_HeaderTitle(i,m)||places::hidden(i,m)))return 2;
 const auto& r=i->window.rect;bool focus=LUI_Focus(i);const char* n=i->window.name;
 if(r.w<4||r.h<4)return 0;
 if(ST_SelectionSlotWindow(i))return 1;
 if((i->window.flags&WINDOW_DECORATION)&&(LUI_Name(n,"brand")||LUI_Name(n,"st_editor_brand"))&&i->text){
  std::string wordmark;for(const char* p=i->text;*p;++p)if(*p!=' ')wordmark+=*p;
  if(LUI_Name(wordmark.c_str(),"SABERTRIALS")){RUI_Image("wordmark",r.x,r.y+2,std::min(153.f,r.w),16);return 2;}
 }
 if(LUI_Name(m->window.name,"ingame_playerforce")&&(LUI_Name(n,"forcedivlight")||LUI_Name(n,"forcedivdark"))){if(themeClassic)RUI_FieldArt("field_idle",r.x+7,r.y-5,r.w-14,r.h+5);else shell::card(r.x+7,r.y-5,r.w-14,r.h+5,.4f);return 1;}
 if(LUI_Button(i)&&!themeClassic&&!i->text2)return 1;
 if(LUI_Button(i)){
  if(LUI_Rail(m)||i->text2){
   RUI_Control(r.x+1,r.y+1,r.w-2,r.h-2,"action",LUI_Primary(n),focus,LUI_RightRail(i));
   if(LUI_Rail(m))if(const char* icon=LUI_RailIcon(n)){
    char path[MAX_QPATH];Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/%s",icon);
    float h=std::min(17.f,r.h-5);const float inset=18.f*std::min(1.f,r.w/148.f);SMUI_Icon(path,LUI_RightRail(i) ? r.x+r.w-inset : r.x+inset,r.y+(r.h-h)/2,h,focus?ruCyan:ruWhite);
   }
  }
  return 1;
 }
 if(places::row(i)){places::rowBack(i);return 1;}
 if(LUI_Value(i)&&!i->window.background)return 1;
 if(i->type==ITEM_TYPE_LISTBOX||i->type==ITEM_TYPE_TEXTSCROLL){LUI_Panel(r.x,r.y,r.w,r.h);return 1;}
 if((i->window.style==WINDOW_STYLE_FILLED||i->window.style==WINDOW_STYLE_GRADIENT)&&!i->window.background&&i->window.backColor[3]>.12f){
  if(r.w>=36&&r.h>=22&&i->window.backColor[0]<.20f&&i->window.backColor[1]<.29f){
   LUI_Panel(r.x,r.y,r.w,r.h,LUI_Name(n,"panel"));return 1;
  }
 }
 return 0;
}
itemDef_t* ST_LegacySetItem(itemDef_t* i){auto* prev=lui.item;lui.item=i;return prev;}
static bool LUI_UseItem(){return lui.top&&lui.item&&!lui.bypass&&LUI_Menu((menuDef_t*)lui.item->parent);}
static void LUI_Caption(float x, float y, float w, float h, float scale, const char* label,
 const float* color, int align = ITEM_ALIGN_CENTER, float padding = 0.f) {
 const bool bypass = lui.bypass;
 lui.bypass = true;
 RUI_ButtonLabel(x, y, w, h, scale, label, color, align, padding);
 lui.bypass = bypass;
}

// Use the same bounds for a field's plate, glyphs and caret.
static float LUI_FieldRight(const itemDef_t* item) {
 const auto& r = item->window.rect;
 return std::min(632.f, r.x + r.w - 2.f);
}

static float LUI_FieldSplit(const itemDef_t* item) {
 const auto* menu = static_cast<const menuDef_t*>(item->parent);
 const auto& r = item->window.rect;
 if (!item->text || !*item->text) return r.x + 3.f;
 if (LUI_Name(menu->window.name, "joinserver") &&
     (LUI_Name(item->window.name, "viewEmpty") || LUI_Name(item->window.name, "viewFull") ||
      LUI_Name(item->window.name, "datarate"))) return r.x + 91.f;
 return std::min(item->textRect.x + item->textRect.w + 5.f, LUI_FieldRight(item) - 25.f);
}

static void LUI_FieldLabel(itemDef_t* item, const char* label, float scale, const float* color) {
 const auto& r = item->window.rect;
 const float width = LUI_FieldSplit(item) - r.x - 3.f;
 LUI_Caption(r.x, r.y, width, r.h, scale, label, color, item->textalignment, 3.f);
}

static rectDef_t LUI_FieldRect(itemDef_t* item, const char* value, float scale, bool editing) {
 const auto& r = item->window.rect;
 const float left = LUI_FieldSplit(item);
 const float space = LUI_FieldRight(item) - left;
 const bool unlabelledEdit = item->type == ITEM_TYPE_EDITFIELD && (!item->text || !*item->text);
 const bool fill = editing || unlabelledEdit || LUI_Name(item->window.name, "server_search") ||
                   LUI_Name(item->cvar, "ui_stDirectAddress");
 const float minimum = item->type == ITEM_TYPE_EDITFIELD ? 49.f : 27.f;
 const float width = fill ? space : std::min(space, std::max(minimum, RUI_Width(value, scale) + 12.f));
 return {left, r.y + 1.f, width, r.h - 2.f};
}

qboolean ST_LegacyEditField(itemDef_t* item, const char* value, vec4_t color, bool editing, int cursor) {
 if (!LUI_UseItem() || item->window.background || item->window.rect.h < 12.f) return qfalse;
 const float scale = std::min(item->textscale, (item->window.rect.h - 7.f) / 22.f);
 STML_Raw raw;
 const auto box = places::row(item) ? places::rowField(item) : LUI_FieldRect(item, value, scale, editing);
 if (box.w < 12.f) return qfalse;
 RUI_FieldArt(LUI_Focus(item) ? "field_focus" : "field_idle", box.x, box.y, box.w, box.h);
 if (!editing) {
  LUI_Caption(box.x, box.y, box.w, box.h, scale, value, color, ITEM_ALIGN_LEFT, 5.f);
  return qtrue;
 }
 const float textWidth = RUI_Width(value, scale);
 const float paintScale = textWidth > box.w - 12.f ? scale * (box.w - 12.f) / textWidth : scale;
 const bool bypass = lui.bypass;
 lui.bypass = true;
 RUI_Text(box.x + 5.f, RUI_CaptionY(box.y, box.h, value, paintScale), paintScale, value, color);
 lui.bypass = bypass;
 if ((uiInfo.uiDC.realTime / 400) & 1) {
  char prefix[1024];
  Q_strncpyz(prefix, value, sizeof(prefix));
  prefix[std::min(std::max(0, cursor), (int)strlen(prefix))] = 0;
  const float caretX = box.x + 5.f + RUI_Width(prefix, paintScale);
  if (trap->Key_GetOverstrikeMode())
   UI_FillRect(caretX, box.y + box.h - 4.f, 3.f, 1.f, color);
  else
   UI_FillRect(caretX, box.y + 3.f, 1.f, box.h - 6.f, color);
 }
 return qtrue;
}
static void LUI_Fit(float x,float y,float w,float scale,const char* text,const float* color){
 if(w<=0||!text||!*text)return;
 bool saved=lui.bypass;lui.bypass=true;SCUI_Label(x,y,w,scale,text,color);lui.bypass=saved;
}
qboolean ST_LegacyText(float x,float y,float scale,vec4_t color,const char* text,int limit,int style,int font){
 if(!LUI_UseItem()||!text)return qfalse;
 auto* i=lui.item;auto* m=(menuDef_t*)i->parent;const auto& r=i->window.rect;
 if(LUI_Name(m->window.name,"ingame_callvote")&&LUI_Name(i->window.name,"error")&&LUI_Name(text,";"))return qtrue;
 if(!themeClassic&&LUI_ModernText(i,m,x,y,scale,color,text,style))return qtrue;
 if((!RUI_Ascii(text)&&!STML_UTF8(text))||style==ITEM_TEXTSTYLE_BLINK||style==ITEM_TEXTSTYLE_PULSE){
  if(LUI_Button(i)&&!LUI_Rail(m)&&!i->text2)
   RUI_Control(r.x+1,r.y+1,r.w-2,r.h-2,"action",LUI_Primary(i->window.name)||LUI_Selected(i),LUI_Focus(i));
  return qfalse;
 }
 if (i->type == ITEM_TYPE_LISTBOX || i->type == ITEM_TYPE_TEXTSCROLL) return qfalse;
 const bool edit = i->type == ITEM_TYPE_EDITFIELD || i->type == ITEM_TYPE_NUMERICFIELD;
 const bool choice = i->type == ITEM_TYPE_MULTI || i->type == ITEM_TYPE_YESNO;
 if ((edit || choice) && !i->window.background && r.h >= 12.f) {
  const bool hasLabel = i->text && *i->text;
  if (hasLabel && std::abs(x - i->textRect.x) < 1.f) {
   LUI_FieldLabel(i, text, std::min(scale, .86f), color);
   return qtrue;
  }
  if (edit) return qtrue;
  const float paintScale = std::min(scale, (r.h - 7.f) / 22.f);
  const auto box = LUI_FieldRect(i, text, paintScale, false);
  RUI_FieldArt(LUI_Focus(i) ? "field_focus" : "field_idle", box.x, box.y, box.w, box.h);
  LUI_Caption(box.x, box.y, box.w, box.h, paintScale, text, color, ITEM_ALIGN_LEFT, 5.f);
  return qtrue;
 }
 if (edit) return qfalse;
 if (LUI_Name(m->window.name, "joinserver") && i->type == ITEM_TYPE_OWNERDRAW &&
     (LUI_Name(i->window.name, "netsource") || LUI_Name(i->window.name, "netfilter") ||
      LUI_Name(i->window.name, "gametypefilter"))) {
  LUI_Caption(x, r.y, r.x + r.w - x, r.h, .72f, text, color, ITEM_ALIGN_LEFT, 0.1f);
  return qtrue;
 }
 float w=std::max(0.f,std::min(632.f,m->window.rect.x+m->window.rect.w-5)-x);
 if(LUI_Button(i)&&i->text2==NULL){
  const bool rules = !Q_stricmpn(m->window.name, "rulesMenu", 9);
  const bool host = LUI_Name(m->window.name, "createserver");
  const bool votes = LUI_Name(m->window.name, "ingame_callvote");
  const bool browserActions = LUI_Name(m->window.name, "joinserver") && r.y >= 398.f && r.y < 423.f;
  const bool rail = LUI_Rail(m);
  const bool railIcon = rail && LUI_RailIcon(i->window.name);
  const bool fixed = rules || host || votes || browserActions || LUI_Name(i->window.group, "toprow");
  const bool selected = LUI_Selected(i);
  const bool focus = LUI_Focus(i);
  vec4_t ink;
  MSUI_Color(ink, selected, focus, color[0] > .4f || color[1] > .4f);
  ink[3] = color[3];
  if (ST_IsPersonalFrontend() && (LUI_Name(i->window.name, "photo") ||
      LUI_Name(i->window.name, "account_link") || LUI_Name(i->window.name, "match_rules")))
   memcpy(ink, scuMuted, sizeof(ink));

  int align = i->textalignment;
  if (LUI_CenterAction(i->window.name) || LUI_Name(text, "Cancel") || browserActions) align = ITEM_ALIGN_CENTER;
  if ((host || votes || rules) && !LUI_Name(i->window.group, "game_submenu"))
   align = LUI_Name(i->window.group, "grpbutton") ? ITEM_ALIGN_RIGHT : ITEM_ALIGN_CENTER;
  const float paintScale = std::min(.83f, r.h / 33.f);
  rectDef_t box = {r.x + 1.f, r.y + 1.f, r.w - 2.f, r.h - 2.f};
  if (!fixed && !rail) {
   box.w = std::min(box.w, std::max(29.f, RUI_Width(text, paintScale) + 23.f));
   if (align == ITEM_ALIGN_CENTER) box.x = r.x + (r.w - box.w) * .5f;
   if (align == ITEM_ALIGN_RIGHT) box.x = r.x + r.w - box.w - 1.f;
  }
  if (!rail) RUI_Control(box.x, box.y, box.w, box.h, "action", LUI_Primary(i->window.name) || selected, focus);
  if (railIcon) {
   const float gutter=33.f*std::min(1.f,r.w/148.f);
   box.w -= gutter;
   if (LUI_RightRail(i)) align = ITEM_ALIGN_RIGHT;
   else box.x += gutter;
  }
  LUI_Caption(box.x, box.y, box.w, box.h, paintScale, text, ink, align);
  return qtrue;
 }
 if(limit>0&&limit<(int)strlen(text))return qfalse;
 if(LUI_Name(m->window.name,"ingame_playerforce")&&LUI_Name(i->window.name,"playerconfigtitle")&&i->text&&LUI_Name(i->text,"@MENUS_CHOOSE_YOUR_FORCE_TRAINING"))text="Force Training";
 if(LUI_Name(m->window.name,"ingame_playerforce")&&LUI_Name(i->window.name,"forceranktitle")){
  float tw=std::min(92.f,RUI_Width(text,.64f));LUI_Fit(m->window.rect.x+340-tw,m->window.rect.y+112,tw,.64f,text,ruCyan);return qtrue;
 }
 const char* prefix="SABER TRIALS  /  ";if(!Q_stricmpn(text,prefix,strlen(prefix)))text+=strlen(prefix);
 const char* shorter="SABER TRIALS / ";if(!Q_stricmpn(text,shorter,strlen(shorter)))text+=strlen(shorter);
 if(LUI_Full(m)&&y<12&&i->type==ITEM_TYPE_TEXT&&(i->window.flags&WINDOW_DECORATION)){
  LUI_Fit(23,12,210,std::min(.56f,scale),text,ruWhite);return qtrue;
 }
 if(r.w>8&&x>=r.x-1&&x<r.x+r.w)w=std::min(w,r.x+r.w-x-3);
 // Native anchors for owner draws can represent individual rank/cost labels.
 // Keep their footprint and their light/dark/disabled colors.
 if(i->type==ITEM_TYPE_OWNERDRAW&&LUI_Name(i->window.name,"humanbotfield")&&r.h>=12){
  scale=std::min(scale,(r.h-3.f)/17.f);
  y=r.y+(r.h-17.f*scale)*.5f;
 }
 if(i->type==ITEM_TYPE_OWNERDRAW||LUI_Value(i))w=std::min(w,float(Text_Width(text,scale,font)));
 else if(i->textalignment==ITEM_ALIGN_CENTER&&r.w>16){float rw=RUI_Width(text,scale);if(rw>r.w-8)scale*=float(r.w-8)/rw;x=r.x+(r.w-RUI_Width(text,scale))/2;w=r.w;}
 if(ST_SelectionSlotText(i,x,y,w,scale,text,color))return qtrue;
 if(!(i->window.flags&WINDOW_DECORATION)&&LUI_Focus(i)&&(LUI_Value(i)||i->type==ITEM_TYPE_OWNERDRAW)){
  vec4_t focusColor;MSUI_Color(focusColor,false,true);focusColor[3]=color[3];
  LUI_Fit(x,y,w,scale,text,focusColor);
 }else LUI_Fit(x,y,w,scale,text,color);
 return qtrue;
}
qboolean ST_LegacyListText(itemDef_t* i,float x,float y,float width,const char* s){
 return ST_SelectionListText(i,x,y,width,s);
}
qboolean ST_LegacyForceRanks(const rectDef_t* r,int power,int value,int max){
 if(!LUI_UseItem()||!LUI_Name(((menuDef_t*)lui.item->parent)->window.name,"ingame_playerforce"))return qfalse;
 bool disabled=uiForcePowersDisabled[power]!=0;
 for(int rank=1;rank<=max;++rank){
  float x=r->x+(rank-1)*20,y=r->y+6;bool selected=rank<=value;const vec4_t dim={.29f,.42f,.49f,1};
  RUI_FieldArt(selected&&!disabled?"field_focus":"field_idle",x,y,16,13);
  char cost[8];Com_sprintf(cost,sizeof(cost),"%d",bgForcePowerCost[power][rank]);
  RUI_Text(x+8-RUI_Width(cost,.50f)/2,y+1.2f,.50f,cost,disabled?dim:selected?ruCyan:ruWhite);
 }
 return qtrue;
}
static void LUI_DrawPic(float x,float y,float w,float h,qhandle_t shader){
 if(LUI_UseItem()&&shader>0&&!themeClassic){
  auto& a=uiInfo.uiDC.Assets;const bool vert=!(lui.item->window.flags&WINDOW_HORIZONTAL);
  if(shader==a.scrollBar){refresh::fill(vert?x+w*.5f-.6f:x,vert?y:y+h*.5f-.6f,vert?1.2f:w,vert?h:1.2f,refresh::cyan,.18f);return;}
  if(shader==a.scrollBarThumb){refresh::fill(vert?x+w*.5f-1.5f:x,vert?y:y+h*.5f-1.5f,vert?3:w,vert?h:3,refresh::cyan,LUI_Focus(lui.item)?.95f:.70f);return;}
 }
 if(LUI_UseItem()&&shader>0){
  auto& a=uiInfo.uiDC.Assets;
  if(shader==a.scrollBar){bool vert=h>w;const vec4_t c={.10f,.25f,.34f,1};UI_FillRect(vert?x+w*.45f:x,vert?y:y+h*.45f,vert?w*.10f:w,vert?h:h*.10f,c);return;}
  if(shader==a.scrollBarThumb){bool vert=lui.item->window.flags&WINDOW_HORIZONTAL?false:true;
   RUI_FieldArt("field_focus",vert?x+w*.26f:x,vert?y:y+h*.26f,vert?w*.48f:w,vert?h:h*.48f);return;}
  const char* label=shader==a.scrollBarArrowUp?"^":shader==a.scrollBarArrowDown?"v":shader==a.scrollBarArrowLeft?"<":shader==a.scrollBarArrowRight?">":NULL;
  if(label){RUI_Text(x+(w-RUI_Width(label,.55f))/2,y+(h-9)/2,.55f,label,themeClassic?ruCyan:refresh::muted);return;}
 }
 UI_DrawHandlePic(x,y,w,h,shader);
}
void ST_LegacyBrowserPanel(const char* info){
 const float x=themeClassic?458:468,room=themeClassic?154:142;
 if(themeClassic)LUI_Panel(446,134,178,241,true);else LUI_Panel(456,136,160,241);
 if(!info||!*info){SCUI_Label(x,149,room,.66f,"Select a server",scuMuted);return;}
 const int ping=atoi(Info_ValueForKey(info,"ping"));
 if(ping<=0){RUI_Text(x,149,.65f,"Awaiting reply",ruCyan);return;}
 SCUI_Fit(x,140,room,.59f,Info_ValueForKey(info,"hostname"),ruWhite);
 char map[MAX_QPATH];
 Q_strncpyz(map,Info_ValueForKey(info,"mapname"),sizeof(map));
 if(map[0]&&!strstr(map,"..")&&!strchr(map,'\\')&&!strchr(map,':')){
  const qhandle_t shot=trap->R_RegisterShaderNoMip(va("levelshots/%s",map));
  if(shot){
   float h=86,w=h*4/3*uiInfo.uiDC.yscale/uiInfo.uiDC.xscale;
   if(w>room){h*=room/w;w=room;}
   UI_DrawHandlePic(x+room/2-w/2,159,w,h,shot);
  }
  else RUI_Text(x,180,.53f,"Map preview unavailable",scuMuted);
 }
 RUI_Divider(x,248,room-2);
 const int password=atoi(Info_ValueForKey(info,"needpass"));
 RUI_Text(x,257,.55f,password>0?"Password required":password==0?"Open access":"Password unknown",ruWhite);
 const char *mod=Info_ValueForKey(info,"game");
 if(!*mod) mod="Not advertised";
 else if(!Q_stricmp(mod,"base")) mod="Base JKA";
 else if(!Q_stricmp(mod,"japlus")) mod="JA+";
 else if(!Q_stricmp(mod,"japro")) mod="JAPro";
 else if(!Q_stricmp(mod,"SaberTrials")) mod="Saber Trials";
 SCUI_Fit(x,276,room,.55f,va("Mod  %s",mod),ruWhite);
 const int combat=stb_number(Info_ValueForKey(info,"st_combatMode"),1);
 if(combat>=0)
  RUI_Text(x,295,.55f,combat==1?"Manual combat":"Classic combat",ruCyan);
 RUI_Text(x,319,.53f,atoi(Info_ValueForKey(info,"wdisable"))?"Weapons: restricted":"Weapons: unrestricted",scuMuted);
 RUI_Text(x,338,.53f,atoi(Info_ValueForKey(info,"fdisable"))?"Force: restricted":"Force: unrestricted",scuMuted);
}
#ifdef ST_CONTROLS_QA
extern void ST_LegacyInventory();
extern int Item_ListBox_ThumbPosition(itemDef_t* item);
extern void UI_KeyEvent(int key,qboolean down);
qboolean ST_LegacyQA(){
 if(Q_stricmp(SMUI_Arg(0),"st_legacyqa"))return qfalse;
 const char* op=SMUI_Arg(1);const char* a=SMUI_Arg(2);auto* m=Menu_GetFocused();
 auto fail=[](const char* why){Com_Printf("ST_LEGACY_FAIL %s\n",why);};
 if (LUI_Name(op, "refilter-host")) {
  auto* browser = Menus_FindByName("joinserver");
  auto* list = browser ? Menu_FindItemByName(browser, "serverlist") : nullptr;
  auto* slot = m ? Menu_FindItemByName(m, "tffaSlot3") : nullptr;
  if (!m || !LUI_Name(m->window.name, "createserver") || !slot ||
      slot->type != ITEM_TYPE_OWNERDRAW || slot->special != FEEDER_SERVERS ||
      !list || list->type != ITEM_TYPE_LISTBOX || list->special != FEEDER_SERVERS ||
      !list->typeData.listbox) {
   fail("browser refresh collision fixture missing");
   return qtrue;
  }
  const int slotCursor = slot->cursorPos;
  list->cursorPos = list->typeData.listbox->cursorPos = list->typeData.listbox->startPos = 1;
  Com_Printf("ST_FEEDER_REFRESH_HOST\n");
  UI_BuildServerDisplayList(qtrue);
  if (list->cursorPos || list->typeData.listbox->cursorPos || list->typeData.listbox->startPos)
   fail("browser refresh did not reset its list");
  Menu_SetFeederSelection(m, FEEDER_SERVERS, 0, nullptr);
  Menu_ScrollFeeder(m, FEEDER_SERVERS, qtrue);
  if (slot->cursorPos != slotCursor || Menu_GetFocused() != m)
   fail("browser refresh changed the host menu");
  Com_Printf("ST_FEEDER_REFRESH_DONE\n");
 } else if(LUI_Name(op,"load-pause")){
  trap->Cvar_Set("ui_stOfflinePauseFixture","1");uiInfo.inGameLoad=qtrue;UI_LoadPage("ingame");UI_SetActiveMenu(UIMENU_INGAME);
 } else if(LUI_Name(op,"layout")){
  if(ST_ClassicLayout() != !!atoi(a)) fail("unexpected cosmetic layout");
 }else if(LUI_Name(op,"pointer")){
  uiInfo.uiDC.cursorx=atoi(a);uiInfo.uiDC.cursory=atoi(SMUI_Arg(3));UI_MouseEvent(0,0);
  UI_KeyEvent(A_MOUSE1,qtrue);UI_KeyEvent(A_MOUSE1,qfalse);
 }else if(LUI_Name(op,"pad")){
  int key=LUI_Name(a,"up")?A_JOY11:LUI_Name(a,"down")?A_JOY12:LUI_Name(a,"back")?A_JOY1:A_JOY0;
  UI_KeyEvent(key,qtrue); UI_KeyEvent(key,qfalse);
 }else if(LUI_Name(op,"inventory")){Com_Printf("ST_LEGACY_INVENTORY %s\n",a);ST_LegacyInventory();}
 else if(LUI_Name(op,"child")) {
  if (!Menus_FindByName(a)) fail(va("missing Classic menu %s",a));
  else Menus_OpenByName(a);
 }
 else if(LUI_Name(op,"assertmenu")){if(!m||!LUI_Name(m->window.name,a))fail(va("expected %s got %s",a,m?m->window.name:"none"));}
 else if(LUI_Name(op,"assertpaint")){if(!m||!LUI_Name(m->window.name,a)||!LUI_Name(luiLastTheme,a))fail(va("theme did not paint %s",a));}
 else if(LUI_Name(op,"asserttournament")){
  auto* item=m?Menu_FindItemByName(m,"tournament_desc"):NULL;
  auto* ffa=m?Menu_FindItemByName(m,"ffa_desc"):NULL;
  if(!item||!ffa||!(item->window.flags&WINDOW_VISIBLE)||(ffa->window.flags&WINDOW_VISIBLE)){
   fail("Tournament rules did not replace the previous description");return qtrue;
  }
  auto* scroll=item->typeData.textscroll;bool individual=false,team=false,reconnects=false;
  for(int j=0;j<scroll->iLineCount;++j)if(const char* line=scroll->pLines[j]){
   individual|=LUI_Name(line,"1v1 TOURNAMENT");
   team|=LUI_Name(line,"TEAM TOURNAMENT");
   reconnects|=LUI_Name(line,"RECONNECTS AND RESERVES");
  }
  if(!individual||!team||!reconnects)fail("Tournament rules headings did not load as separate lines");
  if(LUI_Name(a,"scroll")){
   uiInfo.uiDC.cursorx=item->window.rect.x+item->window.rect.w/2;
   uiInfo.uiDC.cursory=item->window.rect.y+item->window.rect.h/2;
   Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);
   for(int j=0;j<6;++j)Menu_HandleKey(m,A_MWHEELDOWN,qtrue);
   if(scroll->startPos==0)fail("Tournament rules did not scroll");
  }
 }
 else if(LUI_Name(op,"click")||LUI_Name(op,"hover")){
  auto* item=m?Menu_FindItemByName(m,a):NULL;if(!item){fail(va("missing target %s",a));return qtrue;}
  uiInfo.uiDC.cursorx=item->window.rect.x+item->window.rect.w*.4f;uiInfo.uiDC.cursory=item->window.rect.y+item->window.rect.h*.5f;
  Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);
  if(LUI_Name(op,"click")){Menu_HandleKey(m,A_MOUSE1,qtrue);Menu_HandleKey(m,A_MOUSE1,qfalse);}
 }else if(LUI_Name(op,"escape")){UI_KeyEvent(A_ESCAPE,qtrue);UI_KeyEvent(A_ESCAPE,qfalse);}
 else if(LUI_Name(op,"pause"))UI_SetActiveMenu(UIMENU_INGAME);
 else if(LUI_Name(op,"connected")){if(RUI_Connected()!=(atoi(a)!=0))fail("unexpected connection state");}
 else if(LUI_Name(op,"force-rank")){
  itemDef_t* item=NULL;if(m&&LUI_Name(m->window.name,"ingame_playerforce"))for(int j=0;j<m->itemCount;++j)if(m->items[j]->window.ownerDraw==UI_FORCE_RANK_SPEED){item=m->items[j];break;}
  if(!item){fail("missing Speed rank picker");return qtrue;}
  int rank=uiForcePowersRank[FP_SPEED],available=uiForceAvailable;auto r=item->window.rect;
  uiInfo.uiDC.cursorx=r.x+item->textalignx+8;uiInfo.uiDC.cursory=r.y+r.h/2;Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);
  Menu_HandleKey(m,A_MOUSE1,qtrue);Menu_HandleKey(m,A_MOUSE1,qfalse);
  if(rank>=3||uiForcePowersRank[FP_SPEED]!=rank+1||uiForceAvailable!=available-bgForcePowerCost[FP_SPEED][rank+1])fail("native Force rank purchase changed");
 }
 else if(LUI_Name(op,"fixtures")){
  if(!m||!LUI_Name(m->window.name,"joinserver")||UI_SourceForLAN()!=AS_FAVORITES){fail("fixture requires private Favorites view");return qtrue;}
  for(int j=0;j<42;++j){char name[128],address[64];Com_sprintf(name,sizeof(name),j==0?"^3Saber Trials ^7Local Review":"^5Practice ^7Server %02d",j+1);Com_sprintf(address,sizeof(address),"127.0.0.1:%d",j==0&&atoi(a)>0?atoi(a):29100+j);trap->LAN_AddServer(AS_FAVORITES,name,address);}
  uiInfo.serverStatus.refreshActive=qfalse;uiInfo.serverStatus.numDisplayServers=std::min(42,trap->LAN_GetServerCount(AS_FAVORITES));uiInfo.serverStatus.currentServer=0;
  for(int j=0;j<uiInfo.serverStatus.numDisplayServers;++j)uiInfo.serverStatus.displayServers[j]=j;
  if(uiInfo.serverStatus.numDisplayServers<25)fail("not enough server fixtures");
 }else if(LUI_Name(op,"assertinfo")){
  char info[MAX_STRING_CHARS];trap->LAN_GetServerInfo(AS_FAVORITES,uiInfo.serverStatus.displayServers[0],info,sizeof(info));
  if(!LUI_Name(Info_ValueForKey(info,"mapname"),"mp/ffa3"))fail("local browser reply was not displayed");
 }else if(LUI_Name(op,"thumb")||LUI_Name(op,"drag")||LUI_Name(op,"release")||LUI_Name(op,"assertscrolled")){
  auto* item=m?Menu_FindItemByName(m,"serverlist"):NULL;if(!item||item->type!=ITEM_TYPE_LISTBOX){fail("missing server list");return qtrue;}
  auto r=item->window.rect;
  if(LUI_Name(op,"thumb")){
   uiInfo.uiDC.cursorx=r.x+r.w-SCROLLBAR_SIZE*.5f;uiInfo.uiDC.cursory=Item_ListBox_ThumbPosition(item)+SCROLLBAR_SIZE*.5f;
   Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);Menu_HandleKey(m,A_MOUSE1,qtrue);
  }else if(LUI_Name(op,"drag")){uiInfo.uiDC.cursory=r.y+r.h-2*SCROLLBAR_SIZE;Menu_HandleMouseMove(m,uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory);}
  else if(LUI_Name(op,"release"))Menu_HandleKey(m,A_MOUSE1,qfalse);
  else if(item->typeData.listbox->startPos<=0)fail("native scrollbar did not drag");
 }else fail("unknown QA operation");
 return qtrue;
}
#endif
