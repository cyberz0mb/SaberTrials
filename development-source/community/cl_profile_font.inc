#include "profile_font.h"
static int CL_ProfileFontWidth(const char *text,int font,float scale){
    if(font==ST_PROFILE_UNICODE_FONT)return (int)ceilf(STML_MenuText(text,scale,0,0,nullptr));
    return re->Font_StrLenPixels(text,font,scale);
}
static void CL_ProfileFontDraw(int x,int y,const char *text,const float *rgba,int font,int limit,float scale){
    if(font==ST_PROFILE_UNICODE_FONT){STML_MenuText(text,scale,(float)x,(float)y,rgba);return;}
    re->Font_DrawString(x,y,text,rgba,font,limit,scale);
}
