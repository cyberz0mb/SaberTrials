// The console keeps ownership of editing, command history and execution.
#include "cl_st_console_pad.h"
#include "qcommon/st_keyboard_layout.h"
#include "qcommon/st_utf8.h"
#include "qcommon/st_emoji.h"
extern void ST_ChatInsertEmoji(int);
extern void Console_Key(int key);
extern void Message_Key(int key);
extern qboolean STCT_DrawInput(const char*,int,float,float);
extern float STML_MenuText(const char*,float,float,float,const float*);
extern const char *STML_Translate(const char*);

namespace {
enum PadConsoleAction { Shift=0x110000, Symbols, CaretLeft, CaretRight, Erase, Clear, Complete, Execute, Language,
                        Emojis, PrevEmoji, NextEmoji, EmojiTile };
struct PadConsoleKey { int x,y,width,action; const char* label; };
constexpr int keyHeight=26;
constexpr int gridSize=stkeys::count;
constexpr PadConsoleKey actions[]={
 {56,415,50,Shift,"Shift"}, {112,415,64,Symbols,"Symbols"}, {182,415,34,CaretLeft,"<"},
 {222,415,100,' ',"Space"}, {328,415,34,CaretRight,">"}, {368,415,77,Erase,"Backspace"},
 {451,415,50,Clear,"Clear"}, {507,415,71,Complete,"Complete"}, {446,450,132,Execute,"Run command"},
 {56,450,128,Language,"Language"}, {192,450,84,Emojis,"Emoji"},
 {284,450,40,PrevEmoji,"<"}, {397,450,40,NextEmoji,">"}
};
constexpr int keyCount=gridSize+ARRAY_LEN(actions);
struct PadConsoleState {
 int catcher=0;
 bool shift=false,symbols=false,pointer=false,emojis=false;
 int emojiPage=0;
 int x=81,y=314,focus=0;
} padConsole;

int Con_PadLayout() {
 return stkeys::index(Cvar_VariableIntegerValue("st_keyboardLanguage"),Cvar_VariableIntegerValue("st_menuLanguage"));
}
PadConsoleKey Con_PadKey(int i) {
 if(i>=gridSize){
  auto key=actions[i-gridSize];
  if(key.action==Emojis && padConsole.catcher!=KEYCATCH_MESSAGE)key.width=0;
  if(key.action==PrevEmoji && (!padConsole.emojis || !padConsole.emojiPage))key.width=0;
  if(key.action==NextEmoji && (!padConsole.emojis || (padConsole.emojiPage+1)*gridSize>=stemoji::count))key.width=0;
  return key;
 }
 if(padConsole.emojis){
  int index=padConsole.emojiPage*gridSize+i;
  return {56+48*(i%stkeys::columns),287+32*(i/stkeys::columns),index<stemoji::count?43:0,EmojiTile+index,nullptr};
 }
 const int action=stkeys::character(Con_PadLayout(),i,padConsole.shift,padConsole.symbols);
 return {56+48*(i%stkeys::columns),287+32*(i/stkeys::columns),43,action,nullptr};
}

void Con_PadMoveFocus(int dx,int dy) {
 const auto from=Con_PadKey(padConsole.focus);
 int closest=10000;
 padConsole.pointer=false;
 for(int i=0;i<keyCount;++i){
  const auto to=Con_PadKey(i);
  if(!to.width)continue;
  const int x=to.x+to.width/2-from.x-from.width/2,y=to.y-from.y;
  if(dx?(x*dx<=0||y!=0):y*dy<=0)continue;
  const int distance=dx?abs(x):abs(y)*16+abs(x);
  if(distance<closest){padConsole.focus=i;closest=distance;}
 }
}

void Con_PadPress(int action) {
 const bool chat=padConsole.catcher==KEYCATCH_MESSAGE;
 field_t& field=chat?chatField:g_consoleField;
 if(chat && action>=EmojiTile){ST_ChatInsertEmoji(action-EmojiTile);return;}
 switch(action){
  case Emojis:if(chat){padConsole.emojis=!padConsole.emojis;padConsole.focus=0;}break;
  case PrevEmoji:case NextEmoji:
   padConsole.emojiPage=Com_Clampi(0,(stemoji::count-1)/gridSize,padConsole.emojiPage+(action==PrevEmoji?-1:1));
   padConsole.focus=0;break;
  case Language:Cvar_SetValue("st_keyboardLanguage",stkeys::next(Cvar_VariableIntegerValue("st_keyboardLanguage")));padConsole.symbols=false;padConsole.emojis=false;break;
  case Shift:padConsole.shift=!padConsole.shift;padConsole.emojis=false;break;
  case Symbols:padConsole.symbols=!padConsole.symbols;padConsole.emojis=false;break;
  case CaretLeft:Field_KeyDownEvent(&field,A_CURSOR_LEFT);break;
  case CaretRight:Field_KeyDownEvent(&field,A_CURSOR_RIGHT);break;
  case Erase:Field_CharEvent(&field,8);break;
  case Clear:{const int width=field.widthInChars;Field_Clear(&field);field.widthInChars=width;break;}
  case Complete:if(chat)Message_Key(A_ESCAPE);else Console_Key(A_TAB);break;
  case Execute:if(field.buffer[0]){if(chat)Message_Key(A_ENTER);else Console_Key(A_ENTER);}break;
  default:Field_CharEvent(&field,action);break;
 }
}
}

bool Con_AutoKeyboard(bool gamepad) {
 static cvar_t* mode=Cvar_Get("st_virtualKeyboard","0",CVAR_ARCHIVE);
 bool keyboard=Cvar_VariableIntegerValue("st_physicalKeyboard")!=0;
#ifdef ST_CONTROLS_QA
 static cvar_t* fixture=Cvar_Get("st_testKeyboardDevice","-1",CVAR_TEMP);
 if(fixture->integer>=0)keyboard=fixture->integer!=0;
#endif
 return mode->integer==1||(mode->integer==0&&gamepad&&!keyboard);
}
bool Con_PadKeyboardActive() {
 const int catcher=Key_GetCatcher();
 return Cvar_VariableIntegerValue("st_virtualKeyboard")!=2&&padConsole.catcher&&
  (catcher&(KEYCATCH_CONSOLE|KEYCATCH_MESSAGE))==padConsole.catcher&&
  (padConsole.catcher==KEYCATCH_CONSOLE||!(catcher&(KEYCATCH_UI|KEYCATCH_CGAME)));
}
void Con_SetPadKeyboard(int catcher) {
 Cvar_Get("st_keyboardLanguage","0",CVAR_ARCHIVE);
 padConsole={};padConsole.catcher=catcher;
}
void Con_UpdatePadKeyboard(int catcher) {
 if(!(catcher&padConsole.catcher))Con_ClosePadKeyboard();
}
void Con_OpenPadKeyboard() {Con_SetPadKeyboard(KEYCATCH_CONSOLE);}
void Con_ClosePadKeyboard() {padConsole.catcher=0;}

void Con_PadKeyboardMove(int dx,int dy) {
 padConsole.pointer=true;
 padConsole.x=Com_Clampi(0,SCREEN_WIDTH,padConsole.x+dx);
 padConsole.y=Com_Clampi(0,SCREEN_HEIGHT,padConsole.y+dy);
 for(int i=0;i<keyCount;++i){
  const auto k=Con_PadKey(i);
  if(padConsole.x>=k.x&&padConsole.x<k.x+k.width&&padConsole.y>=k.y&&padConsole.y<k.y+keyHeight){padConsole.focus=i;return;}
 }
}

void Con_PadKeyboardButton(int button,int confirm) {
 const bool chat=padConsole.catcher==KEYCATCH_MESSAGE;
 if(button==confirm){
  if(padConsole.pointer)Con_PadKeyboardMove(0,0);
  const auto k=Con_PadKey(padConsole.focus);
  if(k.width && (!padConsole.pointer||(padConsole.x>=k.x&&padConsole.x<k.x+k.width&&padConsole.y>=k.y&&padConsole.y<k.y+keyHeight)))Con_PadPress(k.action);
 }else if(button==1-confirm||button==6){if(chat)Message_Key(A_ESCAPE);else Con_ToggleConsole_f();}
 else if(button==2)Con_PadPress(Erase);
 else if(button==3)Con_PadPress(Shift);
 else if(button==9||button==10){if(chat)Con_PadPress(button==9?CaretLeft:CaretRight);else Console_Key(button==9?A_CURSOR_UP:A_CURSOR_DOWN);}
 else if(!chat&&(button==16||button==17))Console_Key(button==16?A_PAGE_UP:A_PAGE_DOWN);
 else if(button>=11&&button<=14)Con_PadMoveFocus(button==13?-1:button==14?1:0,button==11?-1:button==12?1:0);
}

void Con_PadKeyboardMouseClick(){Con_PadKeyboardButton(0,0);}

static void Con_PadText(const char *label,float x,float y,float width,float height,
                        float scale,float *color,bool center) {
 bool extended=false;
 for(const unsigned char *p=(const unsigned char*)label;*p;++p)
  if(*p>=128){extended=true;break;}
 float span=extended?STML_MenuText(label,scale,0,0,nullptr):0;
 const bool nativeFont=span>0;
 if(!nativeFont)span=(float)re->Font_StrLenPixels(label,cls.menuFont,scale);
 if(span>width-4){scale*=(width-4)/span;span=width-4;}
 if(center)x+=(width-span)/2;
 if(nativeFont)STML_MenuText(label,scale,x,y+(height-20*scale)/2,color);
 else re->Font_DrawString(x,y+(height-re->Font_HeightPixels(cls.menuFont,scale))/2,label,color,cls.menuFont,-1,scale);
}

void Con_DrawPadKeyboard() {
 if(!Con_PadKeyboardActive())return;
 const bool chat=padConsole.catcher==KEYCATCH_MESSAGE;
 const vec4_t panel={.014f,.042f,.064f,.98f},edge={.14f,.70f,.89f,1};
 const vec4_t idle={.032f,.095f,.133f,1},focus={.061f,.33f,.46f,1};
 vec4_t text={.87f,.95f,1,1},muted={.62f,.78f,.85f,1};
 SCR_FillRect(44,266,546,212,edge);
 SCR_FillRect(45,267,544,210,panel);
 const char* title=chat?(chat_playerNum>=0?"Private message":chat_team?"Team chat":"Chat"):"Console keyboard";
 Con_PadText(STML_Translate(title),56,268,510,19,.66f,text,false);
 if(chat || g_consoleField.buffer[0]){
  SCR_FillRect(45,220,544,42,panel);
  SCR_FillRect(45,220,544,1,edge);
  field_t& edit=chat?chatField:g_consoleField;
  if(!STCT_DrawInput(edit.buffer,edit.cursor,56,230))
   Field_BigDraw(&edit,56,230,qtrue,qtrue);
 }
 for(int i=0;i<keyCount;++i){
  const auto k=Con_PadKey(i);
  if(!k.width)continue;
  const bool selected=(k.action==Shift&&!padConsole.emojis&&padConsole.shift)||(k.action==Symbols&&!padConsole.emojis&&padConsole.symbols)||(k.action==Emojis&&padConsole.emojis);
  const bool highlighted=i==padConsole.focus;
  SCR_FillRect(k.x,k.y,k.width,keyHeight,highlighted||selected?edge:idle);
  SCR_FillRect(k.x+1,k.y+1,k.width-2,keyHeight-2,highlighted||selected?focus:panel);
  if(k.action>=EmojiTile){
   Con_PadText(stemoji::value(k.action-EmojiTile).c_str(),k.x,k.y,k.width,keyHeight,1.1f,text,true);
   continue;
  }
  char glyph[5]={};
  if(!k.label)ST_UTF8Write(k.action,glyph);
  const char* layoutName=stkeys::layouts[Con_PadLayout()].name;
  const char* label=k.action==Language?(Cvar_VariableIntegerValue("st_keyboardLanguage")?layoutName:va("Auto (%s)",layoutName)):
   chat&&k.action==Execute?"Send message":chat&&k.action==Complete?"Cancel":
   k.action==Emojis&&padConsole.emojis?"ABC":
   k.action==Symbols?(padConsole.symbols?"ABC":"123 / #"):k.label?k.label:glyph;
  if(k.label && k.action!=Language)label=STML_Translate(label);
  Con_PadText(label,k.x,k.y,k.width,keyHeight,k.label?.65f:.85f,text,true);
 }
 if(padConsole.emojis)
  Con_PadText(va("%d / %d",padConsole.emojiPage+1,(stemoji::count+gridSize-1)/gridSize),327,450,67,26,.65f,muted,true);
 else Con_PadText(STML_Translate(chat?"Bumpers move the caret":"Bumpers: history"),chat?283:192,450,chat?153:246,26,.55f,muted,false);
 if(padConsole.pointer){
  SCR_FillRect(padConsole.x-2,padConsole.y-2,5,5,edge);
  SCR_FillRect(padConsole.x-1,padConsole.y-1,3,3,text);
 }
}
