static std::string SSUI_Lower(std::string s){for(char& c:s)c=tolower((unsigned char)c);return s;}
static void SSUI_Field(float x,float y,float w,const char* text,int id,int field,int setting=-1){
 UI_FillRect(x,y,w,23,scuPanel);SCUI_Border(x,y,w,23,ssui.field==field&&(field!=1||ssui.setting==setting)?scuCyan:scuLine);
 qboolean editing=ssui.field==field&&(field!=1||ssui.setting==setting);
 if(editing||field!=2){STML_Raw raw;SCUI_Fit(x+5,y+5,w-10,.56f,editing?ssui.edit:text,scuText);}else SCUI_Fit(x+5,y+5,w-10,.56f,text,scuText);SCUI_Hit(x,y,w,23,id,setting,0);
 if(editing&&((uiInfo.uiDC.realTime/400)&1)){char caret[2048];Q_strncpyz(caret,ssui.edit,sizeof(caret));caret[ssui.caret]=0;float cx=x+5+RUI_Width(caret,.56f);if(cx<x+w-5)UI_FillRect(cx,y+4,1,14,scuCyan);}
}
static std::string SSUI_Value(int i,stcReply_t r){
 if(!strcmp(ssSettings[i].name,"r_mode"))return stvideo::label(stvideo::current(r.text));
 char choices[4096];SSUI_Choices(i,choices,sizeof(choices));char* p=choices;
 while(*p){char* end=strchr(p,'|');if(end)*end=0;char* eq=strchr(p,'=');if(eq){*eq=0;if(!strcmp(p,r.text))return eq+1;}if(!end)break;p=end+1;}
 return r.text;
}
#include "ui_st_chat_preview.inc"

static void SSUI_Scrollbar(float top=183,float bottom=410,float x=611){
 if(ssui.maxScroll<=0)return;const float w=12,c=x+w/2,button=22,gap=4,trackY=top+button+gap,trackH=bottom-button-gap-trackY;
 float visible=bottom-top,thumb=std::max(24.f,trackH*visible/(visible+ssui.maxScroll));
 for(int i=0;i<2;++i){float y=i?bottom-button:top;const char* a=i?"v":"^";vec4_t color;MSUI_Color(color,false,SCUI_Over(x,y,w,button)||(!scui.pointerMode&&ssui.focus==2800+i));SCUI_Text(c-RUI_Width(a,.5f)/2,y+6,.5f,a,color);SCUI_Hit(x,y,w,button,2800+i,0,0);}
 stmenu::configure(ssui.scrollbar,x,trackY,w,trackH,visible,ssui.maxScroll);
 if(themeClassic){UI_FillRect(c-2,trackY,4,trackH,scuLine);UI_FillRect(c-3,trackY+(trackH-thumb)*ssui.scroll/ssui.maxScroll,6,thumb,scuCyan);}
 else{UI_FillRect(c-.5f,trackY,1,trackH,scuLine);UI_FillRect(c-1.5f,trackY+(trackH-thumb)*ssui.scroll/ssui.maxScroll,3,thumb,scuCyan);}
}
#include "ui_st_section_draw.inc"
static void SSUI_DrawConfigs(){
 SSUI_Field(20,151,272,ssui.filename,2102,3);SCUI_Text(298,156,.55f,".cfg",scuMuted);SCUI_Button(450,151,170,23,"Save current settings",3100,0,0,qfalse);
 auto path=SSUI_Call(STC_STATE);SCUI_Fit(20,182,600,.43f,path.text,scuMuted);
 auto r=SSUI_Call(STC_ROWS,STC_CONFIGS,-1);int count=r.count;ssui.maxScroll=std::max(0,(count-12)*21);ssui.scroll=std::min(ssui.scroll,ssui.maxScroll);
 int start=ssui.scroll/21;
 for(int i=0;i<12&&start+i<count;++i){r=SSUI_Call(STC_ROWS,STC_CONFIGS,start+i);float x=20+(i/6)*302,y=207+(i%6)*29;SCUI_Fit(x+4,y+5,225,.56f,r.label,scuText);SCUI_Button(x+237,y,49,24,"Load",3000+i,i,0,qfalse);}
 if(!count)SCUI_Text(24,218,.6f,"No saved personal configs.",scuMuted);SSUI_Scrollbar(207,405);
}
static void SSUI_DrawModal(){
 if(!ssui.modal)return;scui.hitsCount=0;ssui.scrollbar.dragging=false;
 if(ssui.modal==stvideo::modal){stvideo::draw();return;}
 // Questions that fit in a line or two get a small window.
 const bool compact=!themeClassic&&(ssui.modal<=4||ssui.modal==9);const float actionY=compact?242:373;
 if(themeClassic)UI_FillRect(45,135,550,288,scuInk);
 else{
  refresh::fill(0,0,640,480,refresh::ink,.72f);
  refresh::fill(45,135,550,compact?146:288,scuInk);
  refresh::blade(45,135,550,refresh::cyan,refresh::ease(refresh::key(45,135,ssui.modal),true,220));
 }
 const char* title=ssui.modal==1?"Discard pending changes?":ssui.modal==2?"Reset this section?":ssui.modal==3?"Replace saved config?":ssui.modal==4?"Replace pending config edits?":ssui.modal==6?"Keep display changes?":ssui.modal==7?"Installed mods":ssui.modal==9?"Switch mod?":"Driver information";
 SCUI_Text(65,152,.78f,title,themeClassic?scuCyan:scuText);
 if(ssui.modal==6){auto state=SSUI_Call(106);char msg[100];Com_sprintf(msg,sizeof(msg),"Reverting in %d seconds.",state.a);SCUI_Text(65,192,.62f,msg,scuText);SCUI_Button(65,373,130,26,"Revert",3202,0,0,qfalse);SCUI_Button(425,373,150,26,"Keep changes",3201,0,0,qtrue);return;}
 if(ssui.modal==7){
  if(!uiInfo.modCount)UI_LoadMods();int n=std::min(8,uiInfo.modCount);ssui.modalScroll=std::min(ssui.modalScroll,std::max(0,uiInfo.modCount-8));for(int i=0;i<n;++i){int index=ssui.modalScroll+i;SCUI_Button(65,187+i*23,510,21,uiInfo.modList[index].modDescr,3400+i,index,0,qfalse);}
  SCUI_Button(65,389,100,23,"Close",3200,0,0,qfalse);if(uiInfo.modCount>8){SCUI_Button(365,389,100,23,"Previous",3600,0,0,qfalse);SCUI_Button(475,389,100,23,"Next",3601,0,0,qfalse);}return;
 }
 if(ssui.modal==9){SCUI_Fit(65,195,510,.64f,uiInfo.modList[ssui.modIndex].modDescr,scuText);SCUI_Text(65,230,.55f,"This restarts the game client.",scuMuted);SCUI_Button(65,actionY,120,26,"Cancel",3200,0,0,qfalse);SCUI_Button(425,actionY,150,26,"Switch mod",3500,0,0,qtrue);return;}
 if(ssui.modal==8){glconfig_t config;trap->GetGlconfig(&config);SCUI_Fit(65,192,510,.55f,config.renderer_string,scuText);SCUI_Fit(65,223,510,.55f,config.vendor_string,scuText);SCUI_Fit(65,254,510,.55f,config.version_string,scuText);SCUI_Button(65,373,120,26,"Close",3200,0,0,qfalse);return;}
 SCUI_Fit(65,195,510,.61f,ssui.modal==2?setupSections::pages[setupNav::current()].label:ssui.modal==3?ssui.filename:ssui.modal==4?ssui.loadname:"Return to editing to keep your pending changes.",scuText);
 SCUI_Button(65,actionY,120,26,"Cancel",3200,0,0,qfalse);SCUI_Button(425,actionY,150,26,ssui.modal==1?"Discard":ssui.modal==2?"Stage defaults":"Confirm",3201,0,0,qtrue);
}
static void SSUI_Draw(){
 auto display=SSUI_Call(106);
 if((display.b||display.number)&&!SSUI_IsMenu()){
  if(display.c)UI_LoadMenus("ui/jampingame.txt",qtrue);
  Menus_ActivateByName(display.c?"ingame_setup":"setup_menu");trap->Key_SetCatcher(KEYCATCH_UI);ssui.active=0;
 }
 if(!SSUI_IsMenu()){if(ssui.active)SSUI_End();return;}
 if(!ssui.active||Q_stricmp(ssui.menu,Menu_GetFocused()->window.name))SSUI_Start();
 if(display.b)ssui.modal=6;else if(ssui.modal==6)ssui.modal=0;
 scui.hitsCount=0;scui.focus=ssui.focus;ssui.scrollbar.visible=false;RUI_Shell();
 if(!SSUI_Ingame()){const char* nav[]={"Play","Profile","Controls","Setup"};for(int i=0;i<4;++i){
  if(!themeClassic){const auto r=shell::place(i);shell::link(r.x,r.y,r.w,r.h,nav[i],i==3,i!=3&&((scui.pointerMode&&SCUI_Over(r.x,r.y,r.w,r.h))||(!scui.pointerMode&&ssui.focus==3300+i)),.67f);if(i!=3)SCUI_Hit(r.x,r.y,r.w,r.h,3300+i,i,0);continue;}
  float x=211+i*67;vec4_t color;bool focus=SCUI_Over(x,17,64,26)||(!scui.pointerMode&&ssui.focus==3300+i);if(themeClassic)RUI_ClassicControl(x,17,64,26,i==3||focus);MSUI_Color(color,i==3,focus);SCUI_Text(x+4,23,.67f,nav[i],color);if(i!=3)SCUI_Hit(x,17,64,26,3300+i,i,0);else RUI_Control(x,42,62,2,"tab",true,false);}}
 SCUI_Text(25,71,1.12f,ssui.manager?"Saved Configs":"Setup",scuText);
 setupNav::hint[0]=0;
 if(!ssui.manager){
  setupNav::refreshRenderer();
  SSUI_Field(348,70,267,ssui.search[0]?ssui.search:"Search settings",2100,2);
  setupDraw::tabs();
  if(ssui.search[0])setupDraw::search();else setupDraw::settings();
 }else SSUI_DrawConfigs();
 RUI_Divider(22,433,596);
 SCUI_Label(25,415,585,.51f,ssui.status[0]?ssui.status:setupNav::hint[0]?setupNav::hint:SSUI_Dirty()?"Unsaved changes":"",ssui.status[0]||SSUI_Dirty()?scuGold:scuMuted);
 SCUI_Button(22,443,56,22,"Back",2900,0,0,qfalse);
 if(!ssui.manager){
  SCUI_Button(85,443,96,22,"Reset section",2903,0,0,qfalse);
  SCUI_Button(188,443,96,22,"Saved Configs",2904,0,0,qfalse);
  if (ssui.tab==0 && RUI_Connected() && setupNav::activeRenderer())
      SCUI_Button(291,443,111,22,"Live preview",4863,0,0,qfalse);
 }
 SCUI_Button(409,443,99,22,"Cancel changes",2901,0,0,qfalse);
 SCUI_Button(514,443,103,22,"Apply changes",2902,0,0,qtrue);
 if(!themeClassic){
  // Applying changes sends one blade of light across the page.
  const float t=(uiInfo.uiDC.realTime-ssAppliedAt)/650.f;
  if(refresh::motion()&&t>=0&&t<1)refresh::blade(22,433,596,refresh::gold,refresh::easeOut(t*1.6f),1-t*t);
 }
 SSUI_DrawModal();
 int under=ssui.focus;
 if(scui.pointerMode){under=0;for(int i=scui.hitsCount-1;i>=0&&!under;--i)if(SCUI_Over(scui.hits[i].x,scui.hits[i].y,scui.hits[i].w,scui.hits[i].h))under=scui.hits[i].id;}
 if(!ssui.drag&&!ssui.scrollbar.dragging)refresh::track(3+100*ssui.modal,under);
}
