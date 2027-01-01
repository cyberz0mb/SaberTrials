// Draws the update prompt to PNG files with the menu's own art and text code, without the game.
// g++ -std=c++17 -I<ui source folder> preview.cpp ... ; run from the repository root: preview OUT_DIR
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

typedef float vec4_t[4]; typedef int qhandle_t, fileHandle_t, qboolean; typedef int sfxHandle_t;
#define qtrue 1
#define qfalse 0
#define MAX_QPATH 64
#define ARRAY_LEN(x) (int)(sizeof(x)/sizeof(*(x)))
enum {ITEM_ALIGN_LEFT,ITEM_ALIGN_CENTER,ITEM_ALIGN_RIGHT,ITEM_TEXTSTYLE_NORMAL=0,FONT_MEDIUM=2,FS_READ=0,CHAN_LOCAL_SOUND=0,EXEC_APPEND=2,CA_DISCONNECTED=1,CA_ACTIVE=8};
enum {A_ENTER=1000,A_KP_ENTER,A_ESCAPE,A_TAB,A_MOUSE1,A_CURSOR_UP,A_CURSOR_DOWN,A_CURSOR_LEFT,A_CURSOR_RIGHT,A_MWHEELUP,A_MWHEELDOWN,A_JOY0,A_JOY1,A_JOY9,A_JOY10,A_JOY11,A_JOY12,A_JOY13,A_JOY14};
static vec4_t colorWhite={1,1,1,1},g_color_table[8],scuInk,scuPanel,scuLine,scuCyan,scuText,scuMuted,scuGold;
static bool themeClassic=false;
struct uiClientState_t{int connState;};
struct Window{const char* name;float backColor[4];int style,background;}; struct menuDef_t{Window window;int fullScreen;}; 
static menuDef_t mainMenu={{"main",{},0,0},1};
static struct {struct {float xscale,yscale;int realTime,frameTime,cursorx,cursory;struct{int vidWidth,vidHeight;}glconfig;}uiDC;}uiInfo;
#define Q_stricmp strcasecmp
#define Q_IsColorString(p) ((p)[0]=='^'&&(p)[1]>='0'&&(p)[1]<='9')
#define ColorIndex(c) (((c)-'0')&7)
#define Com_sprintf snprintf
static const char* va(const char* f,...){static char b[8][512];static int n;char* s=b[n++&7];va_list a;va_start(a,f);vsnprintf(s,512,f,a);va_end(a);return s;}
static int W=1920,H=1080; static std::vector<float> canvas; static float tint[4]={1,1,1,1};
struct Texture{int w,h;unsigned char* p;}; static std::vector<Texture> textures(1); static std::map<std::string,int> handles;
static const char* const roots[]={"assets/runtime-packages/rich/","assets/runtime-packages/main/","","development-source/community/profile-stage-assets/"};
static int registerShader(const char* n){auto& h=handles[n];if(h)return h;for(auto r:roots)for(auto e:{"",".png",".tga"}){Texture t;int c;t.p=stbi_load((std::string(r)+n+e).c_str(),&t.w,&t.h,&c,4);if(t.p){textures.push_back(t);return h=textures.size()-1;}}return 0;}
static void setColor(const float* c){for(int i=0;i<4;++i)tint[i]=c?c[i]:1;}
static void blend(int x,int y,float r,float g,float b,float a){float* p=&canvas[(y*W+x)*3];p[0]+=(r-p[0])*a;p[1]+=(g-p[1])*a;p[2]+=(b-p[2])*a;}
static float texel(const Texture& t,int x,int y,int c){x=std::max(0,std::min(t.w-1,x));y=std::max(0,std::min(t.h-1,y));return t.p[(y*t.w+x)*4+c]/255.f;}
static bool drawing=false;   // only the frame that is saved
static void stretch(float x,float y,float w,float h,float s1,float t1,float s2,float t2,int shader){
 if(!drawing)return;
 x*=W/640.f;w*=W/640.f;y*=H/480.f;h*=H/480.f;const auto& t=textures[shader];
 for(int j=std::max(0,(int)std::ceil(y-.5f));j<std::min((float)H,y+h-.5f);++j)for(int i=std::max(0,(int)std::ceil(x-.5f));i<std::min((float)W,x+w-.5f);++i){
  float c[4]={1,1,1,1};if(shader){float u=(s1+(s2-s1)*(i+.5f-x)/w)*t.w-.5f,v=(t1+(t2-t1)*(j+.5f-y)/h)*t.h-.5f;int iu=std::floor(u),iv=std::floor(v);u-=iu;v-=iv;
   for(int k=0;k<4;++k)c[k]=(texel(t,iu,iv,k)*(1-u)+texel(t,iu+1,iv,k)*u)*(1-v)+(texel(t,iu,iv+1,k)*(1-u)+texel(t,iu+1,iv+1,k)*u)*v;}
  blend(i,j,c[0]*tint[0],c[1]*tint[1],c[2]*tint[2],c[3]*std::min(1.f,tint[3]));}
}
static std::map<std::string,std::string> cvars={{"st_menuMotion","1"}};
struct Trap{
 void R_SetColor(const float* c){setColor(c);} int R_RegisterShaderNoMip(const char* n){return registerShader(n);}
 void R_DrawStretchPic(float x,float y,float w,float h,float a,float b,float c,float d,int s){stretch(x,y,w,h,a,b,c,d,s);}
 int R_Font_StrLenPixels(const char*,int,float){return 0;} int R_RegisterFont(const char*){return 0;} int R_Font_HeightPixels(int,float){return 0;}
 void R_Font_DrawString(int,int,const char*,const float*,int,int,float){}
 float Cvar_VariableValue(const char* n){return atof(cvars[n].c_str());} void Cvar_Set(const char* n,const char* v){cvars[n]=v;}
 void Cvar_VariableStringBuffer(const char* n,char* b,int s){snprintf(b,s,"%s",cvars[n].c_str());}
 int FS_Open(const char*,int* f,int){*f=0;return -1;} void FS_Close(int){} int S_RegisterSound(const char*){return 1;} void S_StartLocalSound(int,int){}
 void GetClientState(uiClientState_t* s){s->connState=CA_DISCONNECTED;} void Cmd_ExecuteText(int,const char* t){printf("command: %s",t);}
}theTrap,*trap=&theTrap;
static void UI_DrawHandlePic(float x,float y,float w,float h,int s){stretch(x,y,w,h,0,0,1,1,s);}
static void UI_FillRect(float x,float y,float w,float h,const float* c){setColor(c);stretch(x,y,w,h,0,0,0,0,0);setColor(nullptr);}
static float Text_Width(const char* s,float z,int){return strlen(s)*z*7;} static void Text_Paint(float,float,float,float*,const char*,float,int,int,int){}
static const char* STML_Translate(const char* s){return s;} static bool STML_UTF8(const char*){return false;} static bool STML_Draw(float,float,float,const char*,const float*){return false;}
static menuDef_t* Menu_GetFocused(){return &mainMenu;} static int Menus_AnyFullScreenVisible(){return 1;} static int MenuFontToHandle(int){return 0;}
#include "ui_st_rich.inc"
qhandle_t ST_ClassicShader(const char*,const char*){return 0;}
static bool SMUI_IsRoot(menuDef_t*){return true;}
namespace dlcMenu{static bool open=false;} namespace identityMenu{enum{Closed};static int page=Closed;}
#include "../../development-source/update-prompt/ui_st_update.inc"
static std::vector<std::string> incoming;
namespace updateLink{bool start(){return true;}bool read(std::string& l){if(incoming.empty())return false;l=incoming.front();incoming.erase(incoming.begin());return true;}void send(const char* l){printf("sent: %s\n",l);}bool ended(){return false;}void stop(){}}
static void frame(int ms){uiInfo.uiDC.frameTime=ms;uiInfo.uiDC.realTime+=ms;
 std::fill(canvas.begin(),canvas.end(),.02f);
 if(int a=registerShader("ui/assets/sabertrials/arena.tga"))UI_DrawHandlePic(0,0,640,480,a);
 UI_DrawHandlePic(0,0,640,480,registerShader("ui/assets/sabertrials/main/frame"));
 const char* names[]={"play","profile","controls","setup"};for(int i=0;i<4;++i){UI_DrawHandlePic(17,127+46*i,157,52,registerShader("ui/assets/sabertrials/main/button_idle"));UI_DrawHandlePic(66,140+46*i,75,25,registerShader(va("ui/assets/sabertrials/main/label_%s",names[i])));}
 updateMenu::paint();}
static void save(const std::string& out){std::vector<unsigned char> b(canvas.size());for(size_t i=0;i<b.size();++i)b[i]=std::max(0.f,std::min(1.f,canvas[i]))*255+.5f;stbi_write_png(out.c_str(),W,H,3,b.data(),W*3);}
static void run(int ms){for(int t=40;t<ms;t+=40)frame(40);drawing=true;frame(40);drawing=false;}
int main(int argc,char** argv){
 std::string out=argc>1?argv[1]:".";if(argc>3){W=atoi(argv[2]);H=atoi(argv[3]);}
 canvas.resize(W*H*3);uiInfo.uiDC.xscale=W/640.f;uiInfo.uiDC.yscale=H/480.f;uiInfo.uiDC.glconfig={W,H};uiInfo.uiDC.cursorx=20;uiInfo.uiDC.cursory=470;uiInfo.uiDC.realTime=1000;
 incoming.push_back("available\t2.0\t1.21\t327155712\t- Motion blur keeps fast fights smooth. It works on any server with the Vulkan renderer.\x1f- Ray-traced bounce lights every map. It is off until you turn it on in Setup.\x1f- The game now joins pure servers with your own cosmetics.\x1f- Better smoke and fire around sabers, explosions and force powers.\x1f- Screenshots can be saved at the highest quality.\x1f- Updates now arrive in the main menu.");
 run(1300);save(out+"/1-available.png");
 uiInfo.uiDC.cursorx=400;uiInfo.uiDC.cursory=360;updateMenu::mouse();run(400);save(out+"/2-later-hover.png");
 updateMenu::keyEvent(A_ESCAPE,1);run(400);save(out+"/3-badge.png");
 updateMenu::keyEvent('u',1);run(400);updateMenu::keyEvent(A_ENTER,1);
 for(int i=1;i<=32;++i){incoming.push_back(va("progress\t%lld",327155712LL*i*2/100));run(600);}save(out+"/4-downloading.png");
 incoming.push_back("checked");incoming.push_back("permission");run(600);save(out+"/5-permission.png");
 incoming.push_back("quit");run(900);save(out+"/6-restarting.png");run(600);
 updateMenu::state={};incoming.push_back("error\tThe download stopped. Check your connection and try again.");updateMenu::state.offered=true;updateMenu::state.version="2.0";updateMenu::state.page=stupdate::Page::Downloading;run(500);save(out+"/7-error.png");
}
