#ifndef ST_CHAT_MARKS_H
#define ST_CHAT_MARKS_H
#include "identity_marks.h"
#include "st_emoji_art.h"
#include <cstring>
struct STInlineMark {UINT32 position;int icon;};
static int STReadMark(const char *s,int &length,const char *start){
    static const char *const tokens[]={":jedi:",":sith:",":droid:",":holocron:",":visor:",":starfighter:"};
    if(*s!=':'){
        if(s-start>=3 && !memcmp(s-3,"\xe2\x80\x8d",3))return -1;
        const int index=stemoji::match(s,length);
        return index<0?-1:6+index;
    }
    for(int i=0;i<6;i++){int n=(int)strlen(tokens[i]);if(!strncmp(s,tokens[i],n)){length=n;return i;}}
    return -1;
}
static void STDrawMarks(ID2D1RenderTarget *target,IDWriteTextLayout *layout,
                        const std::vector<STInlineMark>& marks,float row){
    if(marks.empty())return;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> glyph[6+stemoji::count];
    for(const auto &m:marks){
        float x=0,y=0;DWRITE_HIT_TEST_METRICS metrics={};
        if(FAILED(layout->HitTestTextPosition(m.position,FALSE,&x,&y,&metrics))||metrics.width<=0)continue;
        if(!glyph[m.icon]){
            unsigned char bgra[4096];
            int extent=32;
            const unsigned char *pixels=bgra;
            if(m.icon>=6){
                extent=stemoji::side;pixels=stemoji::tile(m.icon-6);
                if(!pixels)continue;
            }else for(int i=0;i<1024;i++){
                int a=stMarkMask[m.icon][i];bgra[i*4]=(unsigned char)a;bgra[i*4+1]=(unsigned char)(a*.95f);
                bgra[i*4+2]=(unsigned char)(a*.77f);bgra[i*4+3]=(unsigned char)a;
            }
            auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            if(FAILED(target->CreateBitmap(D2D1::SizeU(extent,extent),pixels,4*extent,&props,&glyph[m.icon])))continue;
        }
        float side=std::min(row*.9f,metrics.width);
        x=metrics.left+2+(metrics.width-side)*.5f;y=metrics.top+1+(row-side)*.5f;
        target->DrawBitmap(glyph[m.icon].Get(),D2D1::RectF(x,y,x+side,y+side));
    }
}
#endif
