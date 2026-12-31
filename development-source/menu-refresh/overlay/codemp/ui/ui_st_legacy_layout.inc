// How the menu files that are not drawn natively sit on the shared page:
// one header, quiet navigation, buttons as wide as their words and dialogs
// that rise into place. Rectangles are moved together with what is drawn, so
// the pointer, keyboard and controller always agree with the picture.
static bool LUI_AnyName(const char* n,std::initializer_list<const char*> names){
 for(const char* name:names)if(LUI_Name(n,name))return true;
 return false;
}
static int LUI_PlaceIndex(const itemDef_t* i){
 static const char* const names[]={"newgamebutton","profilebutton","controlsbutton","setupbutton"};
 for(int k=0;k<4;++k)if(LUI_Name(i->window.name,names[k]))return k;
 if(LUI_Name(i->window.name,"playbutton"))return 0;
 return -1;
}
static bool LUI_BrandItem(const itemDef_t* i){
 return (i->window.flags&WINDOW_DECORATION)&&LUI_AnyName(i->window.name,{"brand","st_editor_brand"});
}
static bool LUI_TitleName(const char* n){
 return LUI_AnyName(n,{"title","heading","st_editor_section","st_editor_cardtitle","create_title","join_title","game_rulesheader","screenTitle",
  "playerconfigtitle","creation_title","objectivetitle","passwordTitle"});
}
static bool LUI_HeaderTitle(const itemDef_t* i,const menuDef_t* m){
 return LUI_Full(m)&&!LUI_Rail(m)&&i->text&&*i->text&&!i->action&&i->window.rect.y<62&&LUI_TitleName(i->window.name);
}
static bool LUI_Shown(const itemDef_t* i){
 return (i->window.flags&WINDOW_VISIBLE)&&!(i->cvarFlags&(CVAR_SHOW|CVAR_HIDE)&&!Item_EnableShowViaCvar(const_cast<itemDef_t*>(i),CVAR_SHOW));
}
static void LUI_Place(itemDef_t* i,float x,float y,float w,float h){
 i->window.rect.x=x;i->window.rect.y=y;i->window.rect.w=w;i->window.rect.h=h;
 const auto* m=(const menuDef_t*)i->parent;
 i->window.rectClient.x=x-m->window.rect.x;i->window.rectClient.y=y-m->window.rect.y;i->window.rectClient.w=w;i->window.rectClient.h=h;
}
// The last line of a page: the way back at the left edge, the main action at
// the right edge and anything else between them.
static void LUI_BottomLine(menuDef_t* m){
 itemDef_t* line[12];int count=0;
 for(int k=0;k<m->itemCount&&count<12;++k){
  auto* i=m->items[k];
  if(!LUI_Button(i)||i->text2||!LUI_Shown(i)||i->window.rect.y<(i->window.name&&!Q_stricmpn(i->window.name,"back",4)?380:426))continue;
  line[count++]=i;
 }
 if(!count)return;
 if(count==1){
  const char* n=line[0]->window.name;
  const float w=std::max(58.f,RUI_Width(shell::calm(line[0]->text).c_str(),.70f)+34);
  if(n&&(!Q_stricmpn(n,"back",4)||LUI_CenterAction(n)))LUI_Place(line[0],LUI_Primary(n)?616-w:24,446,w,24);
  return;
 }
 std::sort(line,line+count,[](const itemDef_t* a,const itemDef_t* b){return a->window.rect.x<b->window.rect.x;});
 const float y=446,h=24;
 std::vector<float> widths;float inner=0;
 for(int k=0;k<count;++k){
  const float w=std::max(58.f,RUI_Width(shell::calm(line[k]->text).c_str(),.70f)+34);
  widths.push_back(w);if(k&&k<count-1)inner+=w+8;
 }
 LUI_Place(line[0],24,y,widths[0],h);
 LUI_Place(line[count-1],616-widths[count-1],y,widths[count-1],h);
 float x=24+widths[0]+8;
 const float room=616-widths[count-1]-8-x;
 if(inner<room&&count>3)x+=(room-inner)*.5f;
 for(int k=1;k<count-1;++k){LUI_Place(line[k],x,y,widths[k],h);x+=widths[k]+8;}
}
#include "ui_st_places.inc"
static void LUI_Layout(menuDef_t* m){
 places::arrange(m);
 if(!LUI_Full(m)||LUI_Rail(m))return;
 for(int k=0;k<m->itemCount;++k){
  const int place=LUI_PlaceIndex(m->items[k]);if(place<0)continue;
  const auto r=shell::place(place);LUI_Place(m->items[k],r.x,r.y,r.w,r.h);
 }
 LUI_BottomLine(m);
}
static void LUI_Header(menuDef_t* m){
 if(places::heading(m))return;
 std::string title,crumb;float top=480;
 for(int k=0;k<m->itemCount;++k){
  auto* i=m->items[k];if(!LUI_Shown(i))continue;
  if(LUI_HeaderTitle(i,m)){if(title.empty())title=i->text[0]=='@'?i->text:i->text;continue;}
  if(LUI_BrandItem(i)||LUI_Ghost(i,m)||LUI_PlaceIndex(i)>=0)continue;
  if(i->window.rect.y>8&&i->window.rect.h<200&&i->window.rect.w>8)top=std::min(top,i->window.rect.y);
 }
 if(title.empty())return;
 // The last part of a path is the page; the parts before it lead to it.
 std::string part=title;const size_t slash=part.rfind(" / ") ;
 size_t cut=part.rfind('/');
 if(cut!=std::string::npos&&cut>0&&cut+1<part.size()&&!isdigit((unsigned char)part[cut+1])&&!(cut+2<part.size()&&isdigit((unsigned char)part[cut+2]))){
  crumb=part.substr(0,cut);part=part.substr(cut+1);
 }else if(cut!=std::string::npos){
  const size_t earlier=cut?part.rfind('/',cut-1):std::string::npos;
  if(earlier!=std::string::npos){crumb=part.substr(0,earlier);part=part.substr(earlier+1);}
 }
 (void)slash;
 auto trim=[](std::string s){while(!s.empty()&&isspace((unsigned char)s.front()))s.erase(0,1);while(!s.empty()&&isspace((unsigned char)s.back()))s.pop_back();
  for(size_t at;(at=s.find("  "))!=std::string::npos;)s.erase(at,1);return s;};
 part=trim(part);crumb=trim(crumb);
 if(!Q_stricmpn(crumb.c_str(),"SABER TRIALS",12))crumb=trim(crumb.size()>12?crumb.substr(crumb.find('/')==std::string::npos?12:crumb.find('/')+1):"");
 part=shell::calm(part.c_str());crumb=shell::calm(crumb.c_str());
 if(top<74&&!LUI_AnyName(m->window.name,{"joinserver","createserver","quickgame","quickgame2"}))RUI_Text(24,std::min(12.f,std::max(3.f,top-25)),1.04f,part.c_str(),refresh::text);
 else shell::header(part.c_str(),crumb.c_str(),44);
}
static void LUI_Pause(menuDef_t* m){
 char info[MAX_INFO_STRING]={0};trap->GetConfigString(CS_SERVERINFO,info,sizeof(info));
 std::string host=Info_ValueForKey(info,"sv_hostname"),map=Info_ValueForKey(info,"mapname");
 if(host.empty())host="Paused";
 RUI_Text(25,21,.80f,"SABER TRIALS",refresh::muted);
 {STML_Raw raw;SCUI_Fit(24,43,330,1.12f,ST_SelectionPlain(host.c_str()).c_str(),refresh::text);}
 int players=0;for(int c=0;c<MAX_CLIENTS;++c){char p[MAX_INFO_STRING];if(trap->GetConfigString(CS_PLAYERS+c,p,sizeof(p))&&*Info_ValueForKey(p,"n"))++players;}
 const char* mode=Info_ValueForKey(info,"g_gametype");
 const int gt=ST_DisplayMode(atoi(mode),atoi(Info_ValueForKey(info,"st_gameFormat")));
 std::string line=gt==GT_FFA?"Free For All":gt==GT_TEAM?"Team Free For All":gt>=0?STP_Mode(gt,0,0):"";
 if(!map.empty())line+=(line.empty()?"":"   ")+map;
 {char count[40];Com_sprintf(count,sizeof(count),"   %d / %s players",players,Info_ValueForKey(info,"sv_maxclients"));line+=count;}
 {STML_Raw raw;SCUI_Fit(25,72,330,.62f,line.c_str(),refresh::muted);}
 // The fighter keeps the right side company until a panel needs the room.
 if(m==lui.top&&!lui.bypass){
  static int opened=-1000,painted=-1000;const int time=uiInfo.uiDC.realTime;
  if(time<painted||time-painted>250)opened=time;painted=time;
  refresh::image("hologram",400,58,232,356,refresh::cyan,.20f*refresh::arrive(opened,3,420));
  ST_ProfileStageOpen(404,84,224,340);
 }
}
static struct {char name[64];int opened,painted;} luiDialog;
static void LUI_BeginMenu(menuDef_t* m){
 const char* name=m->window.name;const auto& r=m->window.rect;
 LUI_Layout(m);
 if(LUI_Name(name,"ingame")){if(!themeClassic)LUI_Pause(m);return;}
 if(LUI_Name(name,"multiplayermenu")){shell::header("Play");return;}
 if(LUI_Name(name,"Connect")){ST_DrawBrand(105,24,153,111,.62f);return;}
 if(LUI_Full(m)){LUI_Header(m);return;}
 if(LUI_Name(name,"st_photo")){places::heading(m);return;}
 if(r.w<=40||r.h<=26||r.w>=628)return;
 if(m==lui.top){
  const int time=uiInfo.uiDC.realTime;
  if(Q_stricmp(luiDialog.name,name)||time<luiDialog.painted||time-luiDialog.painted>250){Q_strncpyz(luiDialog.name,name,sizeof(luiDialog.name));luiDialog.opened=time;}
  luiDialog.painted=time;
  const float in=refresh::arrive(luiDialog.opened,0,210);
  if(!lui.connected||(ST_PausePanel(m)&&!ST_PauseBeneath()))refresh::fill(0,0,640,480,refresh::ink,.46f*in);
  setupPaint::place(0,9*(1-in),std::max(.02f,in));
  shell::dialog(r.x,r.y,r.w,r.h,in);
 }else shell::dialog(r.x,r.y,r.w,r.h);
 if(LUI_Name(name,"ingame_about"))LUI_AboutServer(r);
 if(LUI_Name(name,"st_join_choices"))RUI_Text(r.x+20,r.y+15,1.f,"Choose a team",refresh::text);
 if(LUI_Name(name,"ingame_playerforce"))for(int j=0;j<m->itemCount;++j){
  const auto* i=m->items[j];if(i->window.ownerDraw!=UI_FORCE_RANK_LEVITATION||i->text)continue;
  for(int rank=1;rank<=3;++rank){char label[2]={char('0'+rank),0};const float cx=i->window.rect.x+i->textalignx+8+(rank-1)*20;RUI_Text(cx-RUI_Width(label,.64f)/2,r.y+112,.64f,label,ruCyan);}
  break;
 }
}
static void LUI_EndMenu(menuDef_t* m){
 if(m==lui.top&&!LUI_OwnsScreen(m))refresh::endPage();
}
static bool LUI_RowItem(const itemDef_t* i,const menuDef_t* m){
 const char* group=i->window.group;const char* name=i->window.name;
 if(LUI_EndWith(group,"_submenu")||LUI_Name(group,"grpbutton")||LUI_Name(group,"grpTabs")||(name&&!Q_stricmpn(name,"typebut_",8)))return true;
 if(LUI_Name(m->window.name,"ingame_callvote"))return i->window.rect.w>=250;
 if(LUI_Name(m->window.name,"rulesMenu"))return i->window.rect.y>90&&i->window.rect.y<420;
 if(LUI_AnyName(m->window.name,{"ingame_join","st_join_choices","ingame_vote"}))return !LUI_Name(name,"back");
 if(LUI_AnyName(m->window.name,{"ingame_voicechat","st_staff_mode","st_staff_map"}))return !LUI_Name(name,"cancel");
 if(m->window.name&&!Q_stricmpn(m->window.name,"st_pause_",9))return !LUI_CenterAction(name)&&i->window.rect.w>=150;
 return false;
}
// True when this text has been drawn here.
static bool LUI_ModernText(itemDef_t* i,menuDef_t* m,float x,float y,float scale,vec4_t color,const char* text,int style){
 const auto& r=i->window.rect;const char* name=i->window.name;
 if((!RUI_Ascii(text)&&!STML_UTF8(text))||i->type==ITEM_TYPE_LISTBOX||i->type==ITEM_TYPE_TEXTSCROLL)return false;
 const bool saved=lui.bypass;
 if(places::row(i))return places::rowText(i,x,text,color);
 if(places::section(i,m)){places::sectionText(i,text);return true;}
 if(places::selector(i)){lui.bypass=true;places::selectorText(i,text);lui.bypass=saved;return true;}
 if(LUI_Button(i)&&!i->text2){
  std::string caption=shell::calm(text);
  if(caption=="MAP")caption="Map";
  const bool focus=LUI_Focus(i),selected=LUI_Selected(i),primary=LUI_Primary(name)&&!selected;
  bool enabled=color[0]>.4f||color[1]>.4f;
  if(ST_IsPersonalFrontend()&&LUI_AnyName(name,{"photo","account_link","match_rules"}))enabled=false;
  lui.bypass=true;
  const int place=LUI_PlaceIndex(i);
  if(LUI_AnyName(name,{"headbut","torsobut","legsbut"})&&places::editor(m))
   shell::link(r.x,r.y,r.w,r.h,caption.c_str(),places::shows(LUI_Name(name,"headbut")?"headlistbox":LUI_Name(name,"torsobut")?"torsolistbox":"lowerlistbox"),focus,.70f);
  else if(LUI_Name(m->window.name,"rulesMenu")&&LUI_Name(i->window.group,"default_submenu")){
   static const char* const about[][2]={{"Game types","How every match type is won"},{"Force powers","What each power does"},{"Weapons","Damage, range and use"},{"Items","Pickups and gear"},{"Moves","Saber moves and how to do them"}};
   static const char* const icons[]={"trophy","hologram","join","settings","play"};
   for(int k=0;k<5;++k)if(LUI_Name(i->text,about[k][0]))shell::tile(r.x,r.y,r.w,r.h,caption.c_str(),about[k][1],icons[k],focus);
  }
  else if(place>=0)shell::link(r.x,r.y,r.w,r.h,caption.c_str(),false,focus,.67f);
  else if(LUI_Rail(m)){
   char path[MAX_QPATH];const char* icon=LUI_RailIcon(name);if(icon)Com_sprintf(path,sizeof(path),"ui/assets/sabertrials/%s",icon);
   shell::row(r.x,r.y,r.w,r.h,caption.c_str(),false,focus,std::min(.80f,r.h/29),icon?path:NULL,LUI_RightRail(i),LUI_Name(name,"resume")?refresh::gold:refresh::cyan);
  }else if(LUI_RowItem(i,m))shell::row(r.x,r.y,r.w,r.h-1,caption.c_str(),selected,focus,std::min(.72f,r.h/27));
  else{
   const float size=std::min(.72f,r.h/31);
   int align=i->textalignment;
   if(LUI_CenterAction(name)||LUI_Name(text,"Cancel"))align=ITEM_ALIGN_CENTER;
   if(LUI_Full(m)&&r.y>=440)align=r.x<30?ITEM_ALIGN_LEFT:r.x+r.w>610?ITEM_ALIGN_RIGHT:ITEM_ALIGN_CENTER;
   rectDef_t box=shell::fit(r.x+1,r.y+1,r.w-2,r.h-2,caption.c_str(),size,align,LUI_Full(m)&&r.y>=440?32:24);
   if(LUI_Name(m->window.name,"joinserver")&&r.y>390&&r.y<430)box=r;
   shell::button(box,caption.c_str(),focus,primary,selected,enabled,size);
  }
  lui.bypass=saved;
  return true;
 }
 const bool deco=(i->window.flags&WINDOW_DECORATION)!=0;
 if(deco&&!LUI_Full(m)&&LUI_TitleName(name)&&!LUI_Name(m->window.name,"ingame_playerforce")){
  std::string title=text;const char* prefix="SABER TRIALS / ";if(!Q_stricmpn(text,prefix,(int)strlen(prefix)))title=text+strlen(prefix);
  title=shell::calm(title.c_str());
  const float size=std::max(.86f,std::min(1.f,scale));
  lui.bypass=true;
  const float room=std::max(20.f,r.x+r.w-x);
  if(i->textalignment==ITEM_ALIGN_CENTER)SCUI_Centered(r.x,r.y,r.w,r.h,size,title.c_str(),refresh::text);
  else SCUI_Label(x,y,room>60?room:m->window.rect.x+m->window.rect.w-x-10,size,title.c_str(),refresh::text);
  lui.bypass=saved;
  return true;
 }
 // Section names in the old blue and in capitals become one quiet style.
 if(deco&&i->type==ITEM_TYPE_TEXT){
  const std::string plain=shell::calm(text);
  if(plain!=STML_Translate(text)){
   lui.bypass=true;
   const float room=r.w>16?std::max(10.f,r.x+r.w-x):632-x;
   if(i->textalignment==ITEM_ALIGN_CENTER&&r.w>16)SCUI_Centered(r.x,y-1,r.w,17*scale+2,std::min(scale,.80f),plain.c_str(),color);
   else SCUI_Label(x,y,room,std::min(scale,.86f),plain.c_str(),color);
   lui.bypass=saved;
   return true;
  }
 }
 (void)style;
 return false;
}
