#include "avatar_image.h"
#include "community_social.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
using Microsoft::WRL::ComPtr;
const STCommunitySocial *STCommunityAdapter() {
    HMODULE adapter=GetModuleHandleW(L"SaberTrialsDiscord.dll");
    if(!adapter)return nullptr;
    auto fn=reinterpret_cast<const STCommunitySocial*(*)()>(GetProcAddress(adapter,"STDiscordCommunityV2"));
    return fn?fn():nullptr;
}
bool STCommunityLink(bool lounge) {
    const wchar_t *url=lounge?L"https://discord.com/channels/1559258720699940894/1578843209151291542":L"https://cyberz0mb.github.io/SaberTrials/";
    return (INT_PTR)ShellExecuteW(GetActiveWindow(),L"open",url,nullptr,nullptr,SW_SHOWNORMAL)>32;
}
static bool readImage(const wchar_t *path,STAvatarImage &result) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    WIN32_FILE_ATTRIBUTE_DATA stat={};
    if(!GetFileAttributesExW(path,GetFileExInfoStandard,&stat)||stat.nFileSizeHigh||stat.nFileSizeLow>8*1024*1024)return false;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))||
       FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))||
       FAILED(decoder->GetFrame(0,&frame)))return false;
    UINT w,h;
    if(FAILED(frame->GetSize(&w,&h))||!w||!h||w>16384||h>16384||static_cast<unsigned long long>(w)*h>64000000)return false;
    unsigned side=std::max(w,h);
    unsigned width=side>1024?std::max(1u,w*1024/side):w,height=side>1024?std::max(1u,h*1024/side):h;
    if(FAILED(factory->CreateBitmapScaler(&scaler))||FAILED(scaler->Initialize(frame.Get(),width,height,WICBitmapInterpolationModeFant))||
       FAILED(factory->CreateFormatConverter(&converter))||FAILED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    STAvatarImage image;image.width=width;image.height=height;image.rgba.resize(width*height*4);
    if(FAILED(converter->CopyPixels(nullptr,width*4,static_cast<UINT>(image.rgba.size()),image.rgba.data())))return false;
    result=std::move(image);return true;
}
void STAvatarReleaseSource(const std::string &home,const std::string &game,const std::string &virtualPath) {
    const std::string prefix="profiles/st_identity/source_";
    if(home.empty()||game.empty()||game.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos||
       virtualPath.size()!=prefix.size()+20||virtualPath.compare(0,prefix.size(),prefix)||
       virtualPath.find_first_not_of("0123456789abcdef",prefix.size())!=prefix.size()+16||
       virtualPath.compare(prefix.size()+16,4,".tga"))return;
    const std::string path=home+"/"+game+"/"+virtualPath;
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.c_str(),-1,nullptr,0);
    if(!n)return;
    std::vector<wchar_t> wide(n);
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path.c_str(),-1,wide.data(),n))DeleteFileW(wide.data());
}
bool STAvatarPick(STAvatarImage &image,std::string &error) {
    wchar_t path[32768]={};
    OPENFILENAMEW dialog={sizeof(dialog)};
    dialog.hwndOwner=GetActiveWindow();dialog.lpstrFilter=L"Avatar images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0";
    dialog.lpstrTitle=L"Choose your Saber Trials avatar";dialog.lpstrFile=path;dialog.nMaxFile=32768;
    dialog.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&dialog)){if(CommDlgExtendedError())error="The image picker could not open.";return false;}
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    bool success=(SUCCEEDED(init)||init==RPC_E_CHANGED_MODE)&&readImage(path,image);
    if(SUCCEEDED(init))CoUninitialize();
    if(!success)error="Choose a PNG, JPG or BMP image under 8 MB and 64 megapixels.";
    return success;
}
#else
void STAvatarReleaseSource(const std::string &,const std::string &,const std::string &){}
const STCommunitySocial *STCommunityAdapter(){return nullptr;}
bool STAvatarPick(STAvatarImage &,std::string &error){error="PC image import is available in the Windows client.";return false;}
bool STCommunityLink(bool){return false;}
#endif
