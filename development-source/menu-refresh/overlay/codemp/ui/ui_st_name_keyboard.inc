/* Profile name entry using the same pointer as the native menus. */
#include "qcommon/st_keyboard_layout.h"
#include "qcommon/st_utf8.h"
#include "qcommon/st_emoji.h"
struct SPNameKey {float x,y,w; int action; const char* label;};
static bool SPUI_Over(float x,float y,float w,float h);
enum {SPN_Shift=0x110000,SPN_Symbols,SPN_Left,SPN_Right,SPN_Erase,SPN_Clear,SPN_Cancel,SPN_Done,SPN_Language,SPN_Color};
enum {SPN_Emojis=SPN_Color+10,SPN_EmojiPrev,SPN_EmojiNext,SPN_EmojiTile};
static struct {
 bool active,shift,symbols,focusNavigation,finder;
 size_t cursor;
 int focus;
 std::string text;
 std::string fieldTitle, fieldOwner;
 void (*finishField)(const char *);
 int fieldLimit;
 bool asciiField;
 bool emojis;
 int emojiPage;
 std::vector<SPNameKey> keys;
} spName;

static void SPN_Close(bool keep){
 if(!spName.active)return;
 auto finish=spName.finishField;
 if(keep&&!finish){
  if(spName.finder)trap->Cvar_Set("ui_stFindQuery",spName.text.c_str());
  else spui.draft.value.name=spName.text;
 }
 spName.finder=false;
 spName.active=false;
 spName.finishField=NULL;
 spui.field=0;
 trap->Cvar_Set("st_uiNameKeyboard","0");
 if(finish)finish(keep?spName.text.c_str():NULL);
}

static void SPN_Open(bool finder=false){
 trap->Cvar_Register(NULL,"st_keyboardLanguage","0",CVAR_ARCHIVE);
 spName={};
 spName.active=true;
 spName.focusNavigation=true;
 spName.focus=stkeys::columns;
 spName.finder=finder;
 spName.text=finder?UI_Cvar_VariableString("ui_stFindQuery"):spui.draft.value.name;
 spName.cursor=spName.text.size();
 spui.field=0;
 spui.scrollbar.dragging=false;
 trap->Cvar_Register(NULL,"st_uiNameKeyboard","0",CVAR_TEMP);
 trap->Cvar_Set("st_uiNameKeyboard","1");
}

static void SPN_OpenField(const char *value,void (*finish)(const char *),const char *title,int maxBytes,bool asciiOnly){
 SPN_Open(true);
 spName.finder=false;
 spName.finishField=finish;
 spName.fieldTitle=title;
 const auto menu=Menu_GetFocused();
 spName.fieldOwner=menu&&menu->window.name?menu->window.name:"";
 spName.fieldLimit=maxBytes;
 spName.asciiField=asciiOnly;
 spName.text=value?value:"";
 spName.cursor=spName.text.size();
}

static bool SPN_ColorToken(size_t at){
 return !spName.finishField&&at+1<spName.text.size()&&Q_IsColorString(spName.text.c_str()+at);
}
static int SPN_Layout(){
 return stkeys::index((int)trap->Cvar_VariableValue("st_keyboardLanguage"),(int)trap->Cvar_VariableValue("st_menuLanguage"));
}
static size_t SPN_Previous(){
 if(spName.cursor>=2&&SPN_ColorToken(spName.cursor-2))return spName.cursor-2;
 return stemoji::previous(spName.text.c_str(),(int)spName.cursor);
}
static bool SPN_HasName(){
 if(spName.finder||spName.finishField)return true;
 for(size_t i=0;i<spName.text.size();++i){
  if(SPN_ColorToken(i)){++i;continue;}
  if(spName.text[i]!=' ')return true;
 }
 return false;
}
static int SPN_CurrentColor(){
 int color=7;
 for(size_t i=0;i+1<spName.cursor&&i+1<spName.text.size();++i)
  if(SPN_ColorToken(i)){color=spName.text[i+1]-'0';++i;}
 return color;
}

static void SPN_Action(int action){
 if(action>=SPN_Emojis && action<SPN_EmojiTile+stemoji::count){
  if(spName.finder || spName.asciiField)return;
  if(action==SPN_Emojis)spName.emojis=!spName.emojis;
  else if(action==SPN_EmojiPrev||action==SPN_EmojiNext)
   spName.emojiPage=Com_Clampi(0,(stemoji::count-1)/stkeys::count,spName.emojiPage+(action==SPN_EmojiPrev?-1:1));
  else{
   stemoji::insert(spName.text,spName.cursor,action-SPN_EmojiTile,spName.finishField?spName.fieldLimit:MAX_NETNAME-1);
   return;
  }
  spName.focus=0;return;
 }
 if(action>=SPN_Color&&action<SPN_Color+10){
  const char code=char('0'+action-SPN_Color);
  spName.cursor=std::min(spName.cursor,spName.text.size());
  if(spName.cursor>0&&SPN_ColorToken(spName.cursor-1))--spName.cursor;
  if(SPN_ColorToken(spName.cursor)){spName.text[spName.cursor+1]=code;spName.cursor+=2;}
  else if(spName.cursor>=2&&SPN_ColorToken(spName.cursor-2))spName.text[spName.cursor-1]=code;
  else if(spName.text.size()+2<=MAX_NETNAME-1){
   spName.text.insert(spName.cursor,std::string("^")+code);spName.cursor+=2;
  }
  return;
 }
 if(action==SPN_Done){if(SPN_HasName())SPN_Close(true);return;}
 if(action==SPN_Cancel){SPN_Close(false);return;}
 if(action==SPN_Clear){spName.text.clear();spName.cursor=0;return;}
 if(action==SPN_Shift || action==SPN_Symbols || action==SPN_Language)spName.emojis=false;
 if(action==SPN_Shift){spName.shift=!spName.shift;return;}
 if(action==SPN_Language){trap->Cvar_Set("st_keyboardLanguage",va("%d",stkeys::next((int)trap->Cvar_VariableValue("st_keyboardLanguage"))));spName.symbols=false;return;}
 if(action==SPN_Symbols){spName.symbols=!spName.symbols;return;}
 if(action==SPN_Right){if(spName.cursor<spName.text.size())spName.cursor+=SPN_ColorToken(spName.cursor)?2:stemoji::nextBytes(spName.text.c_str()+spName.cursor);return;}
 if(action==SPN_Left){spName.cursor=SPN_Previous();return;}
 if(action==SPN_Erase){const size_t prev=SPN_Previous();spName.text.erase(prev,spName.cursor-prev);spName.cursor=prev;return;}
 // These separators are rejected by the network user-info format.
 if(action<32||(action>=127&&action<160))return;
 if(spName.finishField){if(spName.asciiField&&action>=127)return;}
 else if(action=='\\'||action=='"'||action==';')return;
 char bytes[4];const int n=ST_UTF8Write(action,bytes);
 const int maximum=spName.finishField?spName.fieldLimit:spName.finder?60:MAX_NETNAME-1;
 if(!n||spName.text.size()+n>maximum)return;
 spName.text.insert(spName.cursor,bytes,n);spName.cursor+=n;
}

static int SPN_Hover(){
 for(int i=0;i<int(spName.keys.size());++i){const auto& k=spName.keys[i];if(SPUI_Over(k.x,k.y,k.w,25))return i;}
 return -1;
}

static void SPN_MoveFocus(int dx,int dy){
 if(spName.keys.empty())return;
 spName.focusNavigation=true;
 const auto& from=spName.keys[spName.focus];
 int best=spName.focus;
 float distance=10000;
 for(int i=0;i<int(spName.keys.size());++i){
  const auto& to=spName.keys[i];
  const float x=to.x+to.w*.5f-from.x-from.w*.5f,y=to.y-from.y;
  if(dx?(x*dx<=0||y!=0):y*dy<=0)continue;
  const float score=dx?fabsf(x):fabsf(y)*12+fabsf(x);
  if(score<distance){distance=score;best=i;}
 }
 spName.focus=best;
}

static void SPN_Draw(){
 const vec4_t shade={.008f,.021f,.029f,.74f};
 if(themeClassic){
  UI_FillRect(8,45,624,419,shade);
  RUI_ClassicPanel(76,101,488,332);
  RUI_Control(74,99,492,336,"panel",false,false);
 }else{
  static int opened=-1000,painted=-1000;const int time=refresh::now();
  if(time<painted||time-painted>250)opened=time;painted=time;
  const float in=refresh::arrive(opened,0,210);
  refresh::fill(0,0,640,480,refresh::ink,.62f*in);
  shell::dialog(76,99,488,336,in);
 }
 SCUI_Label(93,112,454,.77f,spName.finishField?spName.fieldTitle.c_str():spName.finder?"Search":"Player name",scuText);
 if(themeClassic)RUI_FieldArt("field_focus",93,139,454,31);else refresh::field(93,139,454,31,1);
 size_t start=spName.cursor;
 {
  STML_Raw raw;
  while(start){
   const size_t previous=stemoji::previous(spName.text.c_str(),(int)start);
   if(RUI_Width(spName.text.substr(previous,spName.cursor-previous).c_str(),.74f)>418)break;
   start=previous;
  }
  if(!spName.text.empty())SCUI_Fit(104,147,420,.74f,spName.text.c_str()+start,scuText);
 }
 if(spName.text.empty()&&!spName.finishField)SCUI_Fit(104,147,420,.74f,spName.finder?"Search commands and settings":"Enter your name",scuMuted);
 if((uiInfo.uiDC.realTime/400)&1){
  STML_Raw raw;
  const float caret=104+RUI_Width(spName.text.substr(start,spName.cursor-start).c_str(),.74f);
  if(caret<535)UI_FillRect(caret,145,1,17,scuCyan);
 }
 spName.keys.clear();
 const int layout=SPN_Layout();
 for(int i=0;i<stkeys::count;++i){
  int index=spName.emojiPage*stkeys::count+i;
  if(spName.emojis && index>=stemoji::count)break;
  const int c=spName.emojis?SPN_EmojiTile+index:stkeys::character(layout,i,spName.shift,spName.symbols);
  spName.keys.push_back({93+41.5f*(i%stkeys::columns),182+33.f*(i/stkeys::columns),38,c,nullptr});
 }
 static char languageLabel[40];
 Com_sprintf(languageLabel,sizeof(languageLabel),trap->Cvar_VariableValue("st_keyboardLanguage")?"%s":"Auto (%s)",stkeys::layouts[layout].name);
 const SPNameKey utility[]={
  {93,315,50,SPN_Shift,"Shift"},{149,315,67,SPN_Symbols,spName.symbols?"ABC":"123 / #"},
  {222,315,36,SPN_Left,"<"},{264,315,84,' ',"Space"},{354,315,36,SPN_Right,">"},
  {396,315,81,SPN_Erase,"Backspace"},{483,315,64,SPN_Clear,"Clear"},
  {93,393,94,SPN_Cancel,"Cancel"},{195,393,120,SPN_Language,languageLabel},{453,393,94,SPN_Done,"Done"}
 };
 for(const auto& key:utility)spName.keys.push_back(key);
 if(!spName.finder && !spName.asciiField)spName.keys.push_back({323,393,120,SPN_Emojis,spName.emojis?"ABC":"Emoji"});
 if(spName.emojis){
  if(spName.emojiPage)spName.keys.push_back({93,352,60,SPN_EmojiPrev,"<"});
  SCUI_Centered(182,352,270,25,.65f,va("%d / %d",spName.emojiPage+1,(stemoji::count+stkeys::count-1)/stkeys::count),scuText);
  if((spName.emojiPage+1)*stkeys::count<stemoji::count)spName.keys.push_back({487,352,60,SPN_EmojiNext,">"});
 }
 if(!spName.emojis&&!spName.finder&&!spName.finishField){
  for(int col=0;col<10;++col)spName.keys.push_back({93+46.f*col,352,40,SPN_Color+(col+1)%10,nullptr});
  SCUI_Text(93,342,.45f,"Text color",scuMuted);
 }
 const int focus=spName.focusNavigation?spName.focus:SPN_Hover();
 for(int i=0;i<int(spName.keys.size());++i){
  const auto& k=spName.keys[i];char letter[5]={};
  if(!k.label&&k.action<SPN_Shift)ST_UTF8Write(k.action,letter);
  const bool isColor=k.action>=SPN_Color&&k.action<SPN_Color+10;
  const bool selected=(k.action==SPN_Shift&&spName.shift)||(k.action==SPN_Symbols&&spName.symbols)||
   (isColor&&k.action-SPN_Color==SPN_CurrentColor());
  const bool enabled=k.action!=SPN_Done||SPN_HasName();
  vec4_t color;MSUI_Color(color,selected,i==focus,enabled);
  if(themeClassic)RUI_Control(k.x,k.y,k.w,25,k.action<SPN_Shift||isColor?"field":"action",selected,i==focus&&enabled);
  else if(k.action==SPN_Done){shell::button({k.x,k.y,k.w,25},k.label,i==focus&&enabled,true,false,enabled,.66f);continue;}
  else{
   const float lit=refresh::ease(refresh::key(k.x,k.y,48),i==focus&&enabled);
   refresh::fill(k.x,k.y,k.w,25,refresh::cyan,selected?.20f:.055f+.13f*lit);
   refresh::blade(k.x+2,k.y+25,k.w-4,refresh::cyan,selected?1.f:lit,1,1.2f);
  }
  if(isColor){
   const int n=k.action-SPN_Color;
   const vec4_t rim={.65f,.78f,.84f,1};
   UI_FillRect(k.x+6,k.y+4,k.w-12,6,rim);
   UI_FillRect(k.x+7,k.y+5,k.w-14,4,g_color_table[n]);
   const float x=k.x+(k.w-RUI_Width("^",.52f)-RUI_Width(std::to_string(n).c_str(),.52f))*.5f;
   const char digit[]={char('0'+n),0};
   RUI_Text(x,k.y+12,.52f,"^",color);
   RUI_Text(x+RUI_Width("^",.52f),k.y+12,.52f,digit,color);
  }
  else if(k.action>=SPN_EmojiTile)SCUI_Centered(k.x,k.y,k.w,25,1.05f,stemoji::value(k.action-SPN_EmojiTile).c_str(),color);
  else if(k.label)SCUI_Centered(k.x,k.y,k.w,25,.55f,k.label,color);
  else if(k.action>=128)SCUI_Centered(k.x,k.y,k.w,25,.75f,letter,color);
  else{
   constexpr float scale=.83f;
   const int width=Text_Width(letter,scale,FONT_SMALL2),height=Text_Height(letter,scale,FONT_SMALL2);
   Text_Paint(k.x+(k.w-width)*.5f,k.y+(25-height)*.5f,scale,color,letter,0,0,ITEM_TEXTSTYLE_NORMAL,FONT_SMALL2);
  }
 }
}

static void SPN_Key(int key,qboolean down){
 if(!down)return;
 if(key&K_CHAR_FLAG){SPN_Action(key&~K_CHAR_FLAG);return;}
 switch(key){
 case A_MOUSE1:{
  const int hit=spName.focusNavigation&&trap->Cvar_VariableValue("st_uiPadClick")?spName.focus:SPN_Hover();
  if(hit>=0&&hit<int(spName.keys.size()))SPN_Action(spName.keys[hit].action);
  break;}
 case A_JOY2: SPN_Action(SPN_Erase);break;
 case A_JOY3: SPN_Action(SPN_Shift);break;
 case A_ESCAPE: SPN_Action(SPN_Cancel);break;
 case A_ENTER: SPN_Action(SPN_Done);break;
 case A_BACKSPACE: SPN_Action(SPN_Erase);break;
 case A_JOY13:case A_CURSOR_LEFT:SPN_MoveFocus(-1,0);break;
 case A_JOY14:case A_CURSOR_RIGHT:SPN_MoveFocus(1,0);break;
 case A_JOY11:case A_CURSOR_UP:SPN_MoveFocus(0,-1);break;
 case A_JOY12:case A_CURSOR_DOWN:SPN_MoveFocus(0,1);break;
 default:break;
 }
}
