/* Real slot page, input handlers and disk store. Only engine imports and the
   containing identity menu's rendering/data callbacks are substituted. */
#include "profile_slots.h"
#include "profile_card.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

using qboolean=int;
using saber_colors_t=int;
enum {SABER_BLUE=4,SABER_PURPLE=5,MAX_QPATH=64,CVAR_ARCHIVE=1,CHAN_LOCAL_SOUND=1,K_CHAR_FLAG=1024};
enum {A_ESCAPE=1,A_JOY0,A_KP_ENTER,A_ENTER,A_JOY1,A_MOUSE2,A_JOY11,A_CURSOR_UP,A_JOY12,A_CURSOR_DOWN,
      A_JOY13,A_CURSOR_LEFT,A_JOY14,A_CURSOR_RIGHT,A_MOUSE1,A_CTRL,A_SHIFT,A_BACKSPACE,A_DELETE,A_HOME,A_END,A_TAB};
static void check(bool ok,const std::string &why){if(!ok)throw std::runtime_error(why);}
static std::string toLower(std::string s){for(char &c:s)c=char(std::tolower((unsigned char)c));return s;}
static int Q_stricmp(const char *a,const char *b){return toLower(a).compare(toLower(b));}
static void Q_strncpyz(char *out,const char *in,int length){std::snprintf(out,length,"%s",in);}
static void Q_strcat(char *out,int length,const char *in){size_t n=std::strlen(out);std::snprintf(out+n,length-n,"%s",in);}
static void Q_strlwr(char *s){for(;*s;s++)*s=char(std::tolower((unsigned char)*s));}
#include "wearable_id.h"
static const char *va(const char *fmt,...){static char out[1024];va_list args;va_start(args,fmt);vsnprintf(out,sizeof(out),fmt,args);va_end(args);return out;}
static struct {struct {float xscale=1,yscale=1;int realTime=0;struct {int menuEnterSound=0;} Assets;} uiDC;} uiInfo;
static struct Engine {
    stSlots::Values cvars;bool ctrl=false;std::string clipboard;
    void Cvar_Register(void *,const char *key,const char *value,int){cvars.emplace(key,value);}
    void Cvar_Set(const char *key,const char *v){cvars[key]=v;}
    void R_SetColor(const float *){}
    int R_RegisterShaderNoMip(const char *){return 1;}
    void R_DrawStretchPic(float,float,float,float,float,float,float,float,int){}
    void S_StartLocalSound(int,int){}
    bool Key_IsDown(int key){return key==A_CTRL&&ctrl;}
    void GetClipboardData(char *out,int n){std::snprintf(out,n,"%s",clipboard.c_str());}
} engine,*trap=&engine;
static bool UI_IsSaberTwoHanded(const char *name){return !Q_stricmp(name,"dual_1");}
static const char *SaberColorToString(int n){const char *names[]={"red","orange","yellow","green","blue","purple"};return names[n];}
static bool SPUI_Exists(const std::string &p){return p.find("/icon_default.jpg")!=std::string::npos;}
static float SPUI_IconAspect(const std::string &){return 1;}
static void ST_UIHybridGetCvar(){}
static int SPUI_Live(){return 1;}
static int outfitRefreshes;
static void SPUI_SyncSelection(){++outfitRefreshes;}
static struct {struct {void open(int){}} draft;} spui;
static const float smCyan[]={0,1,1,1},smWhite[]={1,1,1,1},muted[]={.6f,.7f,.8f,1},smGold[]={1,.8f,.4f,1};
struct STML_Raw {};

namespace identityMenu {
enum Page {Identity,Slots};enum {Back=1};
static Page page=Identity;static bool keyboard=false;
static int focus=0,editing=0;static float mouseX=-1,mouseY=-1;
static std::string status;static int circles=0,emblems=0;
struct Hit {int id;float x,y,w,h;};
static std::vector<Hit> hits;static std::vector<std::string> labels;
static bool over(float x,float y,float w,float h){return mouseX>=x&&mouseY>=y&&mouseX<x+w&&mouseY<y+h;}
static bool hit(int id,float x,float y,float w,float h){hits.push_back({id,x,y,w,h});return keyboard?focus==id:over(x,y,w,h);}
static void label(float x,float y,float w,float h,const char *text,const float *,float){
    check(x>=0&&x+w<=425&&y>=0&&y+h<430&&w>0&&h>0,"slot labels overlapped the stage or crossed the frame");
    labels.emplace_back(text);
}
static void button(int id,float x,float y,float w,float h,const char *,bool=false){hit(id,x,y,w,h);}
static void RUI_Control(float,float,float,float,const char *,bool,bool){}
static void SMUI_Image(const char *,float,float,float,float){}
static void UI_FillRect(float,float,float,float,const float *){}
static void SMUI_Icon(const char *,float,float,float,const float *){}
static void picture(const std::string &,float,float,float w,float h,const std::string &){
    check(std::fabs((w*uiInfo.uiDC.xscale)/(h*uiInfo.uiDC.yscale)-1)<.005f,"avatar lost its circular aspect");++circles;
}
static void cosmeticMark(unsigned id,float,float,float,unsigned){check(id!=0,"empty emblem rendered");++emblems;}
struct Profile {
    stProfileCard card={};std::string name,face,portrait,tagline;bool share=false;
    bool operator==(const Profile &other)const{return name==other.name&&face==other.face&&portrait==other.portrait&&
        tagline==other.tagline&&share==other.share&&card.badge==other.card.badge&&card.left==other.card.left;}
};
static Profile saved,draft;
static std::string get(const char *key){auto it=engine.cvars.find(key);return it==engine.cvars.end()?std::string():it->second;}
static void change(Page next){page=next;hits.clear();status.clear();focus=editing=0;}
static void readProfile(){saved=Profile();saved.name=get("name");saved.tagline=get("st_profileTagline");saved.face=get("st_identityThumbnail");
    saved.portrait=get("st_identityPicture");saved.share=get("st_identityShared")=="1";STCardRead(get("st_identitySaved").c_str(),&saved.card);draft=saved;}
static bool save(){char wire[ST_CARD_WIRE];STCardWrite(&draft.card,wire);
    engine.cvars["stpc"]=draft.share?wire:"";engine.cvars["stpa"]=draft.share?draft.face:"";saved=draft;return true;}
#include "ui_profile_slots.inc"

static void paint(){hits.clear();labels.clear();circles=emblems=0;slotPaint();}
static void click(int id){
    paint();auto it=std::find_if(hits.begin(),hits.end(),[&](const Hit &h){return h.id==id;});
    check(it!=hits.end(),"missing click target "+std::to_string(id));
    mouseX=it->x+it->w/2;mouseY=it->y+it->h/2;
    check(slotKey(A_MOUSE1,true),"click not consumed");mouseX=mouseY=-1;
}
static bool displayed(const std::string &s){paint();return std::find(labels.begin(),labels.end(),s)!=labels.end();}
static void type(const std::string &text){for(unsigned char c:text)slotKey(c|K_CHAR_FLAG,true);}
static void paste(const std::string &text){engine.clipboard=text;engine.ctrl=true;slotKey('v',true);engine.ctrl=false;}
static void run(const std::string &home) {
    engine.cvars={{"fs_homepath",home},{"fs_game","SaberTrials"},{"model","t800/blue"},{"saber1","dual_1"},
                  {"st_identityShared","1"},{"name","Orion"},{"r_mode","6"},{"rate","15000"}};
    readProfile();draft.card.badge=262; /* Current Jedi Order emblem. */draft.card.rgb=0xbaca55;draft.tagline="First run";draft.share=true;
    slotsOpen(true);paint();check(hits.size()>=10,"eight slots, create and back were not shown");
    click(SlotCreate);type("Home");slotKey(A_ENTER,true);
    check(slotMenu.shelf.slots[0].profile.name=="Home","create via keyboard failed: "+status);
    check(slotMenu.shelf.slots[0].profile.values.at("ui_saber_type")=="staff","native hilt family missing");
    draft.name="Night";click(SlotSave);check(displayed("Overwrite profile?")&&focus==SlotCancel,"overwrite had no safe confirmation");
    slotKey(A_ENTER,true);check(slotMenu.shelf.slots[0].profile.values.at("name")=="Orion","cancelled overwrite changed file");
    click(SlotSave);click(SlotAccept);check(slotMenu.shelf.slots[0].profile.values.at("name")=="Night","confirmed overwrite missing");
    click(SlotRename);paste(u8"Vault 光");slotKey(A_BACKSPACE,true);type(std::string(1,char(0xe1)));slotKey(A_ENTER,true);
    check(slotMenu.shelf.slots[0].profile.name==std::string("Vault ")+char(0xe1),"pasted or typed international name was lost");
    click(SlotDuplicate);click(SlotFirst+1);type("Twin");click(SlotAccept);
    check(slotMenu.shelf.slots[1].profile.name=="Twin","duplicate into empty slot failed");
    click(SlotFirst);click(SlotDuplicate);click(SlotFirst+1);type("Alias");click(SlotAccept);
    check(displayed("Overwrite profile?")&&focus==SlotCancel,"duplicate overwrite was not confirmed");
    click(SlotAccept);check(slotMenu.shelf.slots[1].profile.name=="Alias","confirmed duplicate failed");
    draft.name="Unsaved";click(SlotLoad);check(displayed("Load saved profile?"),"unsaved identity was silently discarded");
    slotKey(A_ESCAPE,true);check(draft.name=="Unsaved","cancelled load changed identity");
    click(SlotLoad);click(SlotAccept);
    check(page==Identity&&draft.name=="Night"&&get("ui_saber_type")=="staff"&&get("ui_Name")=="Night"&&
          !get("stpc").empty()&&outfitRefreshes==1,"load did not immediately restore live previews/identity");
    check(get("r_mode")=="6"&&get("rate")=="15000","unrelated cvars changed");
    slotsOpen(false);check(slotMenu.selected==1,"last-loaded slot not selected on reopen");
    for(float ratio:{1.f,.75f,.56f,.375f}){
        uiInfo.uiDC.yscale=ratio;paint();check(circles==2&&emblems==2,"occupied card lost its avatar/emblem");
        for(const Hit &h:hits)check(h.x>=0&&h.x+h.w<425&&h.y>0&&h.y+h.h<430,"hit rectangle overlapped the stage");
    }
    click(SlotDelete);check(displayed("Delete profile?")&&focus==SlotCancel,"missing delete confirmation");
    slotKey(A_ESCAPE,true);check(slotMenu.shelf.slots[1].state==stSlots::State::Occupied,"escape deleted a profile");
    click(SlotDelete);click(SlotAccept);check(slotMenu.shelf.slots[1].state==stSlots::State::Empty,"confirmed delete failed");
    click(SlotBack);check(page==Identity,"back did not return to Identity");
    std::cout<<"Exercised all slot menu actions through mouse/keyboard events, destructive confirmations, unsaved edits, live restore, character cards and four aspect ratios.\n";
}
}
int main(int argc,char **argv){
    try {check(argc==2,"missing temporary game home");identityMenu::run(argv[1]);return 0;}
    catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
