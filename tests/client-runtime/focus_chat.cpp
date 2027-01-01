#include <algorithm>
#include <array>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define MAX_CLIENTS 32
#define MAX_STRING_CHARS 1024
#define CS_PLAYERS 100
#define CS_SERVERINFO 0
#define CA_ACTIVE 5
#define KEYCATCH_MESSAGE 4
#define CVAR_ARCHIVE 1
#define CVAR_ROM 2
#define GT_TEAM 6
#define MAX_NETNAME 36
enum {A_TAB=9,A_ENTER=13,A_SHIFT=154,A_MOUSE1=160,A_MWHEELUP,A_MWHEELDOWN,A_PAGE_UP,A_PAGE_DOWN,A_CURSOR_UP,A_CURSOR_DOWN,A_KP_ENTER};
using qboolean=int;using vec4_t=float[4];constexpr int qfalse=0,qtrue=1;
struct field_t {int cursor=0,widthInChars=0;char buffer[256]={};}chatField;
struct {struct {char stringData[1000]={};int stringOffsets[200]={};} gameState;}cl;
struct {int clientNum=0;bool demoplaying=false;}clc;
struct {int state=CA_ACTIVE,realtime=0;struct {int vidWidth=1280,vidHeight=960;}glconfig;int menuFont=1;}cls;
int chat_playerNum=-1,chat_team=0,catcher=0;bool mouseHeld=false,pad=false,shift=false;
std::map<std::string,std::string> vars;
std::map<int,std::string> bindings;
std::string action,source,wire,clan="1",game="6",preference;
std::vector<std::string> slots(32);
std::vector<std::string> rendered;
struct cvar_t{int integer;float value;};
static cvar_t *Cvar_Get(const char *n,const char *fallback,int){
    if(!vars.count(n))vars[n]=fallback;static cvar_t cv;cv={(int)atof(vars[n].c_str()),(float)atof(vars[n].c_str())};return &cv;
}
static int Cvar_VariableIntegerValue(const char*n){return atoi(vars[n].c_str());}
static float Cvar_VariableValue(const char*n){return (float)atof(vars[n].c_str());}
static void Cvar_Set(const char*n,const char*v){vars[n]=v;}
const char *va(const char*f,...){static char b[256];va_list a;va_start(a,f);vsnprintf(b,256,f,a);va_end(a);return b;}
std::string senderSlot;
const char *Cmd_Argv(int i){return (i==0?action:i==1?source:senderSlot).c_str();}
const char *Info_ValueForKey(const char *s,const char *k){if(!strcmp(k,"n"))return s;return !strcmp(k,"sv_stClanChat")?clan.c_str():game.c_str();}
int Com_Clampi(int lo,int hi,int n){return std::clamp(n,lo,hi);}
float Com_Clamp(float lo,float hi,float n){return std::clamp(n,lo,hi);}
#define Com_sprintf snprintf
#define ColorIndex(c) (((c)-'0')%10)
float g_color_table[10][4]={};
#ifdef _WIN32
#define Q_stricmp _stricmp
#else
#include <strings.h>
#define Q_stricmp strcasecmp
#endif
void ST_UTF8Sanitize(const char *src,char *out,int n){snprintf(out,n,"%s",src);}
const char *ST_LanguageTag(int){return "PL";}
bool CL_TrialsGame(){return true;}
void CL_AddReliableCommand(const char*s,int){wire=s;}
void Field_Clear(field_t *f){*f={};}
int Key_GetCatcher(){return catcher;}void Key_SetCatcher(int k){catcher=k;}
bool Key_IsDown(int k){return k==A_MOUSE1?mouseHeld:shift;}
const char*Key_GetBinding(int k){return bindings[k].c_str();}
void Key_SetBinding(int k,const char*s){bindings[k]=s;}
int Key_GetKey(const char*s){for(auto &p:bindings)if(p.second==s)return p.first;return -1;}
bool Con_AutoKeyboard(bool){return false;}bool Con_PadKeyboardActive(){return pad;}
void Con_SetPadKeyboard(int){pad=true;}
std::string ST_ChatColorPrefix(){return preference;}
std::string ST_ChatColorized(const char*s){return preference+s;}
struct Layout{float size=1,width=270,height=96;};
Layout ST_ChatLayout(float,float,float,float){return {};}
struct stTranslationRequest_t{int source,target;char text[512];};
struct stTranslationResult_t{unsigned ticket;int target;char text[2048];};
struct stChatLayoutRequest_t{int slot;const char *text;float width,fontSize,lineHeight;int language;};
struct stChatLayoutResult_t{int lines;float height;};
bool STCT_Layout(stChatLayoutRequest_t*r,stChatLayoutResult_t*out){slots[r->slot]=r->text;out->lines=(int)strlen(r->text)/28+1;return true;}
void STCT_Draw(int slot,float,float,int,int){rendered.push_back(slots[slot]);}
std::vector<float> alphas;
void STCT_DrawAlpha(int slot,float,float,int,int,float a){rendered.push_back(slots[slot]);alphas.push_back(a);}
namespace foreignChat {bool hidden=false;bool enabled(){return true;}void picture(float,float,float,float,float,float,float,float,int,const float*){}}
int frames=0;std::vector<std::string> texts;
int CL_PersonalArt(const char*){return 1;}template <typename T>void ST_ChatDrawFrame(T,int,int,float,float,float,float,float,float,float){++frames;}
float CL_PersonalText(const char *s,float scale,float,float,const float *color,bool){if(color)texts.emplace_back(s);return strlen(s)*8*scale;}
void SCR_FillRect(float,float,float,float,const float*){}
void CL_PersonalPic(const char*,float,float,float,float){}
const char *STML_Translate(const char *s){return s;}
struct Renderer {int RegisterFont(const char*){return 1;} float Font_StrLenPixels(const char*s,int,float scale){return strlen(s)*8*scale;} void Font_DrawString(float,float,const char *s,const float*,int,float,float){texts.emplace_back(s);}} renderer,*re=&renderer;
namespace interfacePreview {float chatBottom(float requested,bool){return requested;}}
#define ST_CHAT_TEST
namespace socialDm {int notifyUntil;bool hasUnread(){return false;}bool ready=false,dirty=false;int selected=0;std::string status;void sync(){}void activate(int){}void submit(){}std::string heading(){return "Discord";}}
#include "../../development-source/menu-refresh/engine/codemp/client/cl_st_glass.inc"
#include "../../development-source/chat/cl_focus_chat.inc"
int main() {
    using namespace focusChat;
    bindings[A_ENTER]="+use";STChat_DefaultKeys();assert(bindings[A_ENTER]=="messagemode"&&bindings[A_KP_ENTER]=="+use");
    bindings[A_ENTER]="custom";STChat_DefaultKeys();assert(bindings[A_ENTER]=="custom");
    vars["st_chatKeysUpdated"]="0";STChat_DefaultKeys();assert(bindings[A_ENTER]=="custom");
    STChat_Open(Public,-1);assert(catcher==KEYCATCH_MESSAGE);
    strcpy(chatField.buffer,"public draft");chatField.cursor=12;
    assert(STChat_Key(A_TAB)&&active==Team&&!*chatField.buffer);
    strcpy(chatField.buffer,"team draft");game="0";assert(!STChat_Send()&&wire.empty());
    game="6";assert(STChat_Send()&&wire=="say_team \"team draft\"");
    STChat_Key(A_TAB);strcpy(chatField.buffer,"do not leak");wire.clear();assert(!STChat_Send()&&wire.empty());
    cl.gameState.stringOffsets[CS_PLAYERS+1]=12;strcpy(cl.gameState.stringData+12,"Jedi");
    STChat_Key(A_CURSOR_DOWN);assert(target==1&&!*chatField.buffer);
    strcpy(chatField.buffer,"For Jedi");assert(STChat_Send()&&wire=="tell 1 \"For Jedi\"");
    STChat_PlayerLeft(1);assert(target==-1&&!*chatField.buffer);
    STChat_Key(A_TAB);strcpy(chatField.buffer,"Clan");clan="0";wire.clear();assert(!STChat_Send()&&wire.empty());
    clan="1";assert(STChat_Send()&&wire=="say_clan \"Clan\"");
    STChat_Key(A_TAB);wire.clear();strcpy(chatField.buffer,"DM only");assert(!STChat_Send()&&wire.empty());
    STChat_Key(A_TAB);assert(active==Public&&!strcmp(chatField.buffer,"public draft"));
    shift=true;STChat_Key(A_TAB);assert(active==Discord&&!strcmp(chatField.buffer,"DM only"));shift=false;
    STChat_Key(A_TAB);for(int n=0;n<150;++n){action="chat";source="Jedi";printed(va("*Jedi^7: ^2line %d",n));}
    assert(channels[Public].history.size()==128);STChat_Draw();STChat_Key(A_MWHEELUP);STChat_Draw();assert(channels[Public].offset==1);
    action="tchat";printed("*(Jedi): team");action="chat";source="\x19[Jedi";printed("*[Jedi^7]: private");
    assert(channels[Team].history.size()==1&&channels[Private].history.size()==1);
    vars["st_chatCycleKey"]="65";assert(!STChat_IsCycleKey(A_TAB)&&STChat_IsCycleKey(65));STChat_Key(65);assert(active==Team);
    STChat_Reset();assert(channels[Private].history.empty()&&target==-1);

    for(int theme=0;theme<2;++theme)for(int look=0;look<3;++look) {
        vars["st_menuTheme"]=std::to_string(theme);vars["st_chatAppearance"]=std::to_string(look);
        const bool classic=look==1 || (look==0 && theme==0);
        for(int channel=0;channel<Count;++channel) {
            select((Channel)channel);frames=0;texts.clear();STChat_Draw();
            assert(Panel().classic==classic && frames==0);
            // The modern names are drawn from the menu lettering, not as text.
            for(int i=0;classic && i<Count;++i)if(i!=Discord || channel!=Discord)
                assert(std::find(texts.begin(),texts.end(),labels[i])!=texts.end());
        }
        select(Public);Panel panel;if(classic){mouseX=panel.channelX+panel.channelWidth/2;mouseY=panel.controlsY+3;}
        else {mouseX=panel.channelX+(panel.right-panel.channelX)*1.5f/Count;mouseY=panel.y+3;}
        STChat_Key(A_MOUSE1);assert(active==Team);
    }
    STChat_Reset();vars["st_chatAppearance"]="2"; vars["st_chatCycleKey"]="9"; catcher=4;
    for (int i=0;i<Count;++i) {
        select((Channel)i);append((Channel)i,labels[i]);
        assert(strlen(channels[i].history.back().stamp)==7);
    }
    for (int i=0;i<Count;++i) {
        select((Channel)i); rendered.clear(); STChat_Draw();
        assert(rendered.size()==1 && rendered.front()==labels[i]);
    }
    select(Public);for(int i=0;i<48;i++)append(Public,"history");
    STChat_Draw();Panel p;assert(scrollbar.limit>30);
    mouseHeld=true;mouseX=p.right;mouseY=scrollbar.thumbTop(0)+1;STChat_Key(A_MOUSE1);
    STChat_Mouse(0,-800);assert(channels[Public].offset==scrollbar.limit);
    mouseHeld=false;STChat_Mouse(0,0);assert(scrollbar.grab<0);
    mouseX=p.right;mouseY=scrollbar.top+scrollbar.span-1;
    STChat_Key(A_MOUSE1);assert(channels[Public].offset==scrollbar.limit-p.rows);
    auto oldOffset=channels[Public].offset;
    append(Public,"a very long line that wraps across multiple rows in our narrow history");
    STChat_Draw();assert(channels[Public].offset==oldOffset+channels[Public].history.back().rows);
    mouseX=p.channelX+(p.right-p.channelX)*1.5f/Count;mouseY=p.y+2;STChat_Key(A_MOUSE1);assert(active==Team);
    mouseX=p.right-2;mouseY=p.controlsY+2;strcpy(chatField.buffer,"team only");game="6";wire="";STChat_Key(A_MOUSE1);
    assert(wire=="say_team \"team only\"" && catcher==KEYCATCH_MESSAGE && !*chatField.buffer && active==Team);
    STChat_FinishInput();assert(catcher==0);
    STChat_Open(-1,-1);assert(active==Team);
    select(Private);setTarget(-1);strcpy(chatField.buffer,"private draft");wire="";
    mouseX=p.right-4;mouseY=p.controlsY+2;STChat_Key(A_MOUSE1);
    assert(wire.empty() && catcher==KEYCATCH_MESSAGE && strcmp(chatField.buffer,"private draft")==0);
    STChat_Reset();catcher=0;vars["cg_chatBox"]="10000";vars["cg_draw2D"]="1";cls.realtime=100;
    senderSlot="0";action="chat";source="Local^7: own";printed("*Local^7: ^2own");
    assert(channels[Public].history.size()==1 && notifications.empty());
    cl.gameState.stringOffsets[CS_PLAYERS]=42;strcpy(cl.gameState.stringData+42,"^3Local");
    senderSlot="";action="ltchat";source="\x19(^3Local^7\x19)\x19: ";printed("*(Local^7): <Lift> mine");
    assert(notifications.empty() && channels[Team].history.size()==1);
    senderSlot="1";source="Jedi^7: remote";action="chat";printed("*Jedi^7: ^2hello");
    cls.realtime=2100;action="tchat";printed("*(Jedi^7): ^5team");
    source="\x19[Jedi^7\x19]\x19: ";action="lchat";printed("*[Jedi^7]: ^6private");
    STChat_ClanMessage(0,"mine");STChat_Notice("Clan notice");STChat_ClanMessage(1,"clan");
    assert(notifications.size()==4 && active==Public);
    frames=0;rendered.clear();texts.clear();alphas.clear();STChat_Draw();
    assert(frames==0 && rendered.size()==4 && alphas.back()==1.f);
    cls.realtime=8500;alphas.clear();STChat_Draw();assert(alphas.back()>0 && alphas.back()<.5f && alphas.front()==1.f);
    cls.realtime=12100;rendered.clear();STChat_Draw();assert(notifications.empty() && rendered.empty());
    STChat_Open(-1,-1);assert(active==Public && catcher==4);STChat_Draw();assert(rendered.back().find("own")!=std::string::npos);
    senderSlot="1";action="chat";source="Jedi";printed("*Jedi^7: ^2open");assert(notifications.empty() && channels[Public].history.size()==3);
    STChat_FinishInput();assert(catcher==0);
    vars["cg_chatBox"]="0";printed("*Jedi^7: ^2silent");assert(notifications.empty() && channels[Public].history.size()==4);
    puts("Passed: channel isolation, drafts, send hit testing, recipient checks, timestamp, wrap, drag, track paging, and both appearances.");
}
