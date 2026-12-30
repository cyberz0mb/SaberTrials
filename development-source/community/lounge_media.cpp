#include "lounge_media.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace {
bool asciiId(const std::string &s) {
    return !s.empty() && s.size()<=128 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;
}
struct MediaURL {std::string host,path;};
bool split(const std::string &s,MediaURL &url) {
    if(s.compare(0,8,"https://") || s.size()>2048 || s.find_first_of("\\#")!=std::string::npos)return false;
    for(unsigned char c:s)if(c<=32 || c>=127)return false;
    const auto slash=s.find('/',8);if(slash==std::string::npos)return false;
    url.host=s.substr(8,slash-8);url.path=s.substr(slash);
    for(char &c:url.host)c=char(std::tolower((unsigned char)c));
    return url.host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")==std::string::npos;
}
bool cdn(const std::string &h){
    return h=="cdn.discordapp.com" || h=="media.discordapp.net" || h=="images-ext-1.discordapp.net" ||
        h=="images-ext-2.discordapp.net" || h=="static.klipy.com" || h=="media.klipy.com" ||
        h=="i.giphy.com" || h=="media.giphy.com" ||
        (h.size()==16 && h.compare(0,5,"media")==0 && h[5]>='0' && h[5]<='9' && h.substr(6)==".giphy.com");
}
}
std::string STLoungeGIF(const std::string &word){
    MediaURL u;if(!split(word,u))return {};
    std::string path=u.path.substr(0,u.path.find('?'));
    if ((u.host=="klipy.com" || u.host=="www.klipy.com") && path.compare(0,6,"/gifs/")==0)return "discord";
    if ((u.host=="giphy.com" || u.host=="www.giphy.com") &&
        (path.compare(0,6,"/gifs/")==0 || path.compare(0,7,"/embed/")==0 || path.compare(0,10,"/stickers/")==0)) {
        const std::string id=path.substr(path.find_last_of("/-")+1);
        if(asciiId(id))return "https://media.giphy.com/media/"+id+"/200w.gif";
    }
    if(cdn(u.host) && path.size()>4){
        std::string ext=path.substr(path.size()-4);
        for(char &c:ext)c=char(std::tolower((unsigned char)c));
        if(ext==".gif" || ext==".mp4")return word;
    }
    return {};
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <atomic>
#include <chrono>
#include <future>
#include <fstream>
#include "lounge_json.hpp"
#include <vector>
#include <cstring>
#include <limits>
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
using Microsoft::WRL::ComPtr;

namespace {
using Bytes=std::vector<unsigned char>;
using Clock=std::chrono::steady_clock;
struct Clip {
    std::vector<Bytes> frames;
    std::vector<int> ends;
    unsigned width=0,height=0;
};
struct Internet {
    HINTERNET h;
    explicit Internet(HINTERNET value):h(value){}
    ~Internet(){if(h)WinHttpCloseHandle(h);}
};
std::atomic<unsigned> epoch{0};
bool fetch(const std::string &url,unsigned generation,Bytes &bytes,DWORD *apiStatus=nullptr){
    MediaURL u;if(!split(url,u))return false;
    if(apiStatus ? u.host!="api.giphy.com" : !cdn(u.host))return false;
    Internet session(WinHttpOpen(L"Saber Trials Player Lounge/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.h)return false;
    WinHttpSetTimeouts(session.h,3000,3500,3500,4500);
    const std::wstring host(u.host.begin(),u.host.end()),path(u.path.begin(),u.path.end());
    Internet connection(WinHttpConnect(session.h,host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection.h)return false;
    Internet request(WinHttpOpenRequest(connection.h,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if(!request.h)return false;
    DWORD disable=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)) ||
       !WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,0,0) ||
       !WinHttpReceiveResponse(request.h,nullptr))return false;
    DWORD status=0,n=sizeof(status);
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX,&status,&n,WINHTTP_NO_HEADER_INDEX))return false;
    if(apiStatus)*apiStatus=status;
    if(status!=200)return false;
    const auto deadline=Clock::now()+std::chrono::seconds(12);
    unsigned char block[32768];DWORD count;
    while(epoch==generation && Clock::now()<deadline){
        if(!WinHttpReadData(request.h,block,sizeof(block),&count))return false;
        if(!count)return !bytes.empty();
        if(bytes.size()+count>(apiStatus?512*1024:12*1024*1024))return false;
        bytes.insert(bytes.end(),block,block+count);
    }
    return false;
}
bool gifFrames(const Bytes &b,unsigned generation,Clip &out){
    if(b.size()<13 || (memcmp(b.data(),"GIF89a",6)&&memcmp(b.data(),"GIF87a",6)))return false;
    auto word=[&](size_t i){return unsigned(b[i])+(unsigned(b[i+1])<<8);};
    const unsigned w=word(6),h=word(8);
    if(!w||!h||w>2048||h>2048||uint64_t(w)*h>2000000)return false;
    // Check frame rectangles and encoded work before handing the stream to GDI+.
    size_t p=13+((b[10]&128)?(3u<<(1+(b[10]&7))):0);
    unsigned frames=0;
    while(p<b.size()){
        unsigned tag=b[p++];if(tag==0x3b)break;
        if(tag==0x21){if(p==b.size())return false;++p;}
        else if(tag==0x2c){
            if(b.size()-p<9 || !word(p+4)||!word(p+6)||word(p)+word(p+4)>w||word(p+2)+word(p+6)>h)return false;
            if(++frames>480 || uint64_t(frames)*w*h>100000000)return false;
            const auto packed=b[p+8];p+=9+((packed&128)?(3u<<(1+(packed&7))):0);
            if(p>=b.size())return false;++p;
        }else return false;
        for(;;){if(p>=b.size())return false;unsigned len=b[p++];if(!len)break;if(len>b.size()-p)return false;p+=len;}
    }
    if(!frames || epoch!=generation)return false;
    ComPtr<IStream> stream;stream.Attach(SHCreateMemStream(b.data(),static_cast<UINT>(b.size())));
    if(!stream)return false;
    Gdiplus::Bitmap image(stream.Get());if(image.GetLastStatus()!=Gdiplus::Ok)return false;
    const GUID dim=Gdiplus::FrameDimensionTime;
    if(frames>1 && image.GetFrameCount(&dim)!=frames)return false;
    unsigned ps=image.GetPropertyItemSize(PropertyTagFrameDelay);
    Bytes props(ps<=8192?ps:0);
    auto prop=props.empty()?nullptr:reinterpret_cast<Gdiplus::PropertyItem*>(props.data());
    if(prop && (image.GetPropertyItem(PropertyTagFrameDelay,ps,prop)!=Gdiplus::Ok ||
                prop->type!=PropertyTagTypeLong || prop->length<frames*4))prop=nullptr;
    out.width=w;out.height=h;int elapsed=0;
    for(unsigned f=0;f<frames && epoch==generation;++f){
        int delay=prop?int(std::min<ULONG>(6000,static_cast<const ULONG*>(prop->value)[f]))*10:100;
        delay=delay<20?100:delay;elapsed+=delay;
        // Preserve the full loop duration while bounding temporary GPU-ready frames.
        if(f && f*64/frames==(f-1)*64/frames){out.ends.back()=elapsed;continue;}
        if(frames>1 && image.SelectActiveFrame(&dim,f)!=Gdiplus::Ok)return false;
        Bytes pixels(256*256*4);
        Gdiplus::Bitmap surface(256,256,1024,PixelFormat32bppARGB,pixels.data());
        {Gdiplus::Graphics g(&surface);g.Clear(Gdiplus::Color(255,6,20,28));
         if(g.DrawImage(&image,0,0,256,256)!=Gdiplus::Ok)return false;}
        for(size_t i=0;i<pixels.size();i+=4)std::swap(pixels[i],pixels[i+2]);
        out.frames.push_back(std::move(pixels));out.ends.push_back(elapsed);
    }
    return epoch==generation&&!out.frames.empty();
}
// Discord commonly delivers an animated GIF embed as an H.264 MP4.
bool videoFrames(const Bytes &b,unsigned generation,Clip &out){
    if(b.size()<12 || memcmp(b.data()+4,"ftyp",4))return false;
    ComPtr<IStream> memory;memory.Attach(SHCreateMemStream(b.data(),static_cast<UINT>(b.size())));
    ComPtr<IMFByteStream> stream;ComPtr<IMFAttributes> attributes;
    ComPtr<IMFSourceReader> reader;ComPtr<IMFMediaType> native,rgb,actual;
    const DWORD video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    if(!memory || FAILED(MFCreateMFByteStreamOnStream(memory.Get(),&stream)) ||
       FAILED(MFCreateAttributes(&attributes,1)) || FAILED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE)) ||
       FAILED(MFCreateSourceReaderFromByteStream(stream.Get(),attributes.Get(),&reader)) ||
       FAILED(reader->GetNativeMediaType(video,0,&native)))return false;
    UINT32 w,h;
    if(FAILED(MFGetAttributeSize(native.Get(),MF_MT_FRAME_SIZE,&w,&h)) || !w||!h||w>2048||h>2048||uint64_t(w)*h>2000000)return false;
    if(FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE)) ||
       FAILED(reader->SetStreamSelection(video,TRUE)) || FAILED(MFCreateMediaType(&rgb)) ||
       FAILED(rgb->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video)) || FAILED(rgb->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32)) ||
       FAILED(reader->SetCurrentMediaType(video,nullptr,rgb.Get())) || FAILED(reader->GetCurrentMediaType(video,&actual)))return false;
    PROPVARIANT duration;PropVariantInit(&duration);
    const HRESULT gotDuration=reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&duration);
    const auto end=SUCCEEDED(gotDuration)&&duration.vt==VT_UI8?duration.uhVal.QuadPart:0;
    PropVariantClear(&duration);if(!end || end>450000000ULL)return false;
    UINT32 storageW,storageH;
    if(FAILED(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&storageW,&storageH)) ||
       storageW<w || storageH<h || storageW>w+31 || storageH>h+31)return false;
    out.width=w;out.height=h;
    const auto step=std::max<uint64_t>(500000,(end+63)/64);
    uint64_t next=0;LONGLONG first=-1;
    const auto deadline=Clock::now()+std::chrono::seconds(8);
    for(unsigned n=0;n<1600 && epoch==generation && Clock::now()<deadline;++n){
        DWORD flags=0;LONGLONG t=0;ComPtr<IMFSample> sample;
        if(FAILED(reader->ReadSample(video,0,nullptr,&flags,&t,&sample)) || (flags&MF_SOURCE_READERF_ERROR))return false;
        if(flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED){
            GUID format;
            if(FAILED(reader->GetCurrentMediaType(video,actual.ReleaseAndGetAddressOf())) ||
               FAILED(actual->GetGUID(MF_MT_SUBTYPE,&format)) || format!=MFVideoFormat_RGB32 ||
               FAILED(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&storageW,&storageH)) ||
               storageW<w || storageH<h || storageW>w+31 || storageH>h+31)return false;
        }
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM){
            if(out.frames.empty())return false;
            out.ends.back()=std::max(out.ends.back(),int(end/10000));return true;
        }
        if(!sample)continue;
        if(first<0)first=t;
        if(t<first || uint64_t(t-first)<next || out.frames.size()>=64)continue;
        const auto elapsed=uint64_t(t-first);next=step*(elapsed/step+1);
        ComPtr<IMFMediaBuffer> buffer;ComPtr<IMF2DBuffer> flat;
        if(FAILED(sample->ConvertToContiguousBuffer(&buffer)))return false;
        BYTE *row0=nullptr;LONG pitch=0;bool is2D=SUCCEEDED(buffer.As(&flat));
        if(is2D){
            if(FAILED(flat->Lock2D(&row0,&pitch)))return false;
        }else{
            DWORD used=0;UINT32 raw=0;
            if(FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE,&raw))){
                if(FAILED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1,storageW,&pitch)))return false;
            }else pitch=static_cast<LONG>(raw);
            if(pitch==LONG_MIN || std::abs(pitch)<int(w*4) || FAILED(buffer->Lock(&row0,nullptr,&used)))return false;
            if(uint64_t(std::abs(pitch))*(storageH-1)+w*4>used){buffer->Unlock();return false;}
            if(pitch<0)row0+=size_t(-pitch)*(storageH-1);
        }
        Bytes pixels(256*256*4);
        for(unsigned y=0;y<256;++y){
            const auto row=row0+ptrdiff_t(y*h/256)*pitch;
            for(unsigned x=0;x<256;++x){
                const auto src=row+4*(x*w/256);auto dst=&pixels[4*(256*y+x)];
                dst[0]=src[2];dst[1]=src[1];dst[2]=src[0];dst[3]=255;
            }
        }
        if(is2D)flat->Unlock2D();else buffer->Unlock();
        if(!out.ends.empty())out.ends.back()=std::max(out.ends.back(),int(elapsed/10000));
        out.frames.push_back(std::move(pixels));out.ends.push_back(int(elapsed/10000)+1);
    }
    return false;
}
Clip load(const std::string &url,unsigned generation){
    Clip out;Bytes data;
    try{
        if(!fetch(url,generation,data) || epoch!=generation)return {};
        if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return {};
        struct ComScope{~ComScope(){CoUninitialize();}} com;
        if(data.size()>=6 && !memcmp(data.data(),"GIF",3)){
            Gdiplus::GdiplusStartupInput input;ULONG_PTR token;
            if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)return {};
            struct GdiScope{ULONG_PTR token;~GdiScope(){Gdiplus::GdiplusShutdown(token);}} scope{token};
            if(gifFrames(data,generation,out))return out;
        } else if(SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE))){
            struct MfScope{~MfScope(){MFShutdown();}} scope;
            if(videoFrames(data,generation,out))return out;
        }
    }catch(...){}
    return {};
}
}
#include "lounge_playback.inc"
#include "lounge_catalog.inc"
int STLoungeGiphyMark(){
    using Mark=int(*)();
    static auto fn=reinterpret_cast<Mark>(GetProcAddress(GetModuleHandleW(nullptr),"ST_LoungeGiphyMark"));
    return fn?fn():0;
}
int STLoungeTranslate(uint64_t id,const std::string &text,int from,int to,bool visible,std::string &translated){
    using Translate=int(*)(uint64_t,const char*,int,int,int,char*,int);
    static auto fn=reinterpret_cast<Translate>(GetProcAddress(GetModuleHandleW(nullptr),"ST_LoungeTranslate"));
    char out[2048]={};int result=fn?fn(id,text.c_str(),from,to,visible,out,sizeof(out)):-2;
    translated=out;return result;
}
#else
int STLoungeGiphyMark(){return 0;}
int STLoungeTranslate(uint64_t,const std::string &,int,int,bool,std::string &){return -2;}
void STLoungeClearGIF(){}
void STLoungeShutdownGIF(){}
bool STLoungeOpenGiphy(){return false;}
const char *STLoungeFrame(uint64_t,const std::string &,int,bool,STLoungeTile &){return "Preview unavailable.";}
bool STLoungeHasCatalog(){return false;}
void STLoungeSearchStart(const std::string &,int){}
const STLoungeSearch &STLoungeSearchPoll(){static STLoungeSearch r{{},"Catalog unavailable.",false};return r;}
#endif

