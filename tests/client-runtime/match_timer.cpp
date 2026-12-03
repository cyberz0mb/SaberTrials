#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using qhandle_t = int;
using vec4_t = float[4];
using qboolean = bool;
struct vmCvar_t { float value; };
enum { SCREEN_WIDTH=640, BIGCHAR_WIDTH=16, FONT_MEDIUM=1, ITEM_TEXTSTYLE_SHADOWED=1, CVAR_ARCHIVE=1 };
struct { int time; } cg;
struct { int levelStartTime; float screenXScale, screenYScale; } cgs;
vec4_t colorWhite = {1,1,1,1};
struct Frame { float x,y,w,h,alpha; int shader; };
std::vector<Frame> frames;
std::string text;
float xText,yText,wText,hText,alpha=1;
struct Imports {
    int R_RegisterShaderNoMip(const char *s) { return strstr(s,"letters") ? 3 : strstr(s,"fill") ? 2 : 1; }
    void R_DrawStretchPic(float x,float y,float w,float h,float u,float v,float,float,int shader) {
        int cell = int(v*256)/64*16 + int(u*512)/32;
        text += cell==38 ? ':' : char('0'+cell);
        frames.push_back({x,y,w,h,alpha,shader});
    }
    void Cvar_Register(vmCvar_t *v,const char*,const char *s,int) {v->value=std::atof(s);}
    void Cvar_Update(vmCvar_t*) {}
    void R_SetColor(const float *c) {alpha=c ? c[3] : 1;}
} imports, *trap=&imports;
#define Com_sprintf std::snprintf
float Com_Clamp(float lo,float hi,float v) {return std::clamp(v,lo,hi);}
int CG_DrawStrlen(const char *s) {return (int)std::strlen(s);}
int CG_Text_Width(const char *s,float scale,int) {return (int)(std::strlen(s)*scale*12);}
int CG_Text_Height(const char*,float scale,int) {return (int)(scale*22);}
void CG_DrawPic(float x,float y,float w,float h,int shader) {frames.push_back({x,y,w,h,alpha,shader});}
void CG_DrawBigString(int x,int y,const char *s,float) {text=s;xText=(float)x;yText=(float)y;wText=CG_DrawStrlen(s)*BIGCHAR_WIDTH;hText=16;}
void CG_Text_Paint(float x,float y,float scale,const float*,const char *s,int,int,int,int font) {
    text=s;xText=x;yText=y;wText=(float)CG_Text_Width(s,scale,font);hText=(float)CG_Text_Height(s,scale,font);
}
#include "../../development-source/client-game/codemp/cgame/cg_st_match_timer.inc"
static void check(bool value) {if(!value)std::abort();}
int main() {
    CG_RegisterMatchTimer();
    cgs.levelStartTime=1000;
    const struct {int elapsed; const char *clock;} samples[] = {{-1000,"0:00"},{0,"0:00"},{59000,"0:59"},{60000,"1:00"},{6001000,"100:01"}};
    for (int width : {640,854,1120}) for (float zoom : {75.f,100.f,125.f}) for(bool themed : {false,true}) {
        cgs.screenXScale=width/640.f;cgs.screenYScale=1;
        stTimerScale.value=zoom;stTimerOpacity.value=37;
        for(auto sample : samples) {
            frames.clear();text.clear();cg.time=cgs.levelStartTime+sample.elapsed;CG_DrawMatchTimer(themed);
            check(text==sample.clock);
            if(!themed) {check(frames.empty() && xText+wText/2==320 && yText==3);continue;}
            check(frames.size()==2+text.size() && frames[0].shader==2 && frames[1].shader==1);
            auto box=frames[0];
            check(std::fabs(box.x+box.w/2-320)<.001f && std::fabs(box.alpha-.37f)<.001f && frames[1].alpha==1);
            auto first=frames[2], last=frames.back();
            check(std::fabs((first.x+last.x+last.w)/2-320)<.001f);
            for(size_t i=2;i<frames.size();++i){
                auto g=frames[i];
                check(g.shader==3 && g.alpha==1 && g.x>box.x+2 && g.x+g.w<box.x+box.w-2);
                const float inkTop=g.y+g.h/44.f, inkBottom=g.y+g.h*38.f/44.f;
                check(inkTop>=box.y+box.h*.30f && inkBottom<=box.y+box.h*.70f);
                check(std::fabs((inkTop+inkBottom-box.h)*.5f-box.y)<.001f);
            }
        }
    }
}
