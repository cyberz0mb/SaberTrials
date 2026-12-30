#include "st_chat_raster.h"
#ifdef _WIN32
static stchat::Rasterizer stChatRaster;
struct stChatCache_t {
    std::string text;
    float width=0,font=0,row=0,scale=0,widthScale=0,displayScale=0,displayWidthScale=0;
    int language=0,lines=0,pixelWidth=0,pixelHeight=0,contentWidth=0,contentHeight=0;
    bool styled=false;
    qhandle_t shader=0;
};
static stChatCache_t stChatCache[32];
#endif
void STCT_Reset() {
#ifdef _WIN32
    for(auto& cache:stChatCache)cache=stChatCache_t();
#endif
}
static qboolean STCT_LayoutStyle(const stChatLayoutRequest_t *request,stChatLayoutResult_t *result,
                                 bool styled,bool measureOnly=false) {
    if(!request || !result || !request->text || request->slot<0 || request->slot>=32 ||
        request->width<8 || request->width>640 || request->fontSize<4 || request->fontSize>32 ||
        request->lineHeight<request->fontSize || request->lineHeight>40 || strlen(request->text)>4095)return qfalse;
#ifdef _WIN32
    auto& cache=stChatCache[request->slot];
    if(cls.glconfig.vidWidth<=0 || cls.glconfig.vidHeight<=0)return qfalse;
    const float displayScale=cls.glconfig.vidHeight/480.f;
    const float displayWidthScale=cls.glconfig.vidWidth/640.f;
    float scale=std::max(1.f,std::min(styled?8.f:2.f,displayScale));
    float widthScale=scale*displayWidthScale/displayScale;
    const int widthLimit=styled?8192:1024;
    const float fit=std::min(1.f,widthLimit/(request->width*widthScale));
    scale*=fit;widthScale*=fit;
    if(cache.text!=request->text || cache.width!=request->width || cache.font!=request->fontSize ||
        cache.row!=request->lineHeight || cache.language!=request->language || cache.styled!=styled ||
        cache.displayScale!=displayScale || cache.displayWidthScale!=displayWidthScale || !cache.shader) {
        wchar_t path[32768];DWORD length=GetModuleFileNameW(nullptr,path,32768);
        if(!length || length==32768)return qfalse;
        std::wstring folder(path,length);auto slash=folder.find_last_of(L"\\/");
        if(slash==std::wstring::npos || !stChatRaster.init(folder.substr(0,slash)+L"\\translator\\fonts"))return qfalse;
        stchat::Bitmap bitmap;
        auto render=[&]() {
            return stChatRaster.render(request->text,std::min(widthLimit,(int)std::ceil(request->width*widthScale)),
                request->fontSize*scale,request->lineHeight*scale,request->language,bitmap,false,measureOnly,styled);
        };
        if(!render()) {
            if(!styled || !bitmap.contentHeight)return qfalse;
            // Very long, wide translations can exceed one 1024-square texture.
            // Reduce those entries only. Ordinary lines are drawn pixel-for-pixel.
            const float reduced=std::min(1.f,std::min(stchat::ChatStripWidth/(request->width*widthScale),
                                            1016.f/(request->lineHeight*scale*bitmap.lines)));
            if(reduced>=1.f)return qfalse;
            scale*=reduced;widthScale*=reduced;
            if(!render())return qfalse;
        }
        if(measureOnly) {
            result->lines=bitmap.lines;result->height=bitmap.lines*request->lineHeight;return qtrue;
        }
        qhandle_t shader=re->ST_ChatUpload(request->slot,bitmap.width,bitmap.height,bitmap.rgba.data());
        if(!shader)return qfalse;
        cache.text=request->text;cache.width=request->width;cache.font=request->fontSize;cache.row=request->lineHeight;
        cache.language=request->language;cache.scale=scale;cache.widthScale=widthScale;cache.lines=bitmap.lines;cache.shader=shader;
        cache.pixelWidth=bitmap.width;cache.pixelHeight=bitmap.height;
        cache.styled=styled;cache.contentWidth=bitmap.contentWidth;cache.contentHeight=bitmap.contentHeight;
        cache.displayScale=displayScale;cache.displayWidthScale=displayWidthScale;
    }
    result->lines=cache.lines;result->height=cache.lines*cache.row;return qtrue;
#else
    return qfalse;
#endif
}
static qboolean STCT_Layout(const stChatLayoutRequest_t *request,stChatLayoutResult_t *result) {
    return STCT_LayoutStyle(request,result,false);
}
static void STCT_DrawAlpha(int slot,float x,float y,int firstLine,int lineCount,float alpha) {
#ifdef _WIN32
    if(slot<0 || slot>=32 || firstLine<0 || lineCount<1)return;
    const auto& cache=stChatCache[slot];
    if(!cache.shader || firstLine>=cache.lines)return;
    int count=std::min(lineCount,cache.lines-firstLine);
    float top=firstLine*cache.row*cache.scale,span=count*cache.row*cache.scale;
    const vec4_t tint={1,1,1,alpha};
    re->SetColor(tint);
    if(cache.styled) {
        // Snap the start of the shaped line to a physical framebuffer pixel.
        // Consecutive strips share an edge and carry matching filter gutters.
        x=std::round(x*cache.displayWidthScale)/cache.displayWidthScale;
        y=std::round(y*cache.displayScale)/cache.displayScale;
        top=std::round(top);
        span=std::round((firstLine+count)*cache.row*cache.scale)-top;
        int index=0;
        for(int start=0;start<cache.contentWidth;start+=stchat::ChatStripWidth,++index) {
            const int w=std::min(stchat::ChatStripWidth,cache.contentWidth-start);
            const float v=index*(cache.contentHeight+2)+1.f+top;
            re->DrawStretchPic(x+start/cache.widthScale,y,w/cache.widthScale,span/cache.scale,
                1.f/cache.pixelWidth,v/cache.pixelHeight,(1.f+w)/cache.pixelWidth,(v+span)/cache.pixelHeight,cache.shader);
        }
    } else {
        re->DrawStretchPic(x,y,cache.width,count*cache.row,0,top/cache.pixelHeight,
            cache.width*cache.widthScale/cache.pixelWidth,(top+span)/cache.pixelHeight,cache.shader);
    }
    re->SetColor(nullptr);
#endif
}
static void STCT_Draw(int slot,float x,float y,int firstLine,int lineCount) {
    STCT_DrawAlpha(slot,x,y,firstLine,lineCount,1.f);
}
qboolean STCT_DrawInput(const char *text,int cursor,float x,float y) {
#ifdef _WIN32
    char shown[1024];size_t length=strlen(text);cursor=std::max(0,std::min((int)length,cursor));
    // Keep the editing position visible without slicing a UTF-8 character.
    int start=cursor;
    int visible=std::max(1,(int)((620-x)/15)-2);
    for(int i=0;i<visible&&start>0;++i)start=ST_UTF8Previous(text,start);
    int used=0;
    for(int p=start;p<=(int)length && used<(int)sizeof(shown)-8;) {
        if(p==cursor && !((cls.realtime>>8)&1)){shown[used++]='|';}
        if(p==(int)length)break;
        int n;ST_UTF8Read(text+p,&n);memcpy(shown+used,text+p,n);used+=n;p+=n;
    }
    shown[used]=0;
    stChatLayoutRequest_t request={31,shown,std::max(50.0f,620-x),14,24,0};stChatLayoutResult_t result;
    if(STCT_Layout(&request,&result)){STCT_Draw(31,x,y,0,1);return qtrue;}
#endif
    return qfalse;
}
