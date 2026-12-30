#pragma once
#include "qcommon/st_emoji.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>

namespace stemoji {
constexpr int side=128;
static const unsigned char pngs[]={
#include "noto_png_bytes.inc"
};
inline const unsigned char *tile(int index){
    using Microsoft::WRL::ComPtr;
    static std::vector<unsigned char> decoded[count];
    auto &pixels=decoded[index];
    if(!pixels.empty())return pixels.data();
    static const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(com) && com!=RPC_E_CHANGED_MODE)return nullptr;
    static ComPtr<IWICImagingFactory> wic;
    if(!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))))return nullptr;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    const auto &entry=entries[index];
    UINT w,h;
    if(entry.offset>sizeof(pngs) || entry.length>sizeof(pngs)-entry.offset ||
       FAILED(wic->CreateStream(&stream)) ||
       FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(pngs+entry.offset),entry.length)) ||
       FAILED(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || w!=side || h!=side ||
       FAILED(wic->CreateFormatConverter(&converter)) ||
       FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return nullptr;
    std::vector<unsigned char> result(side*side*4);
    if(FAILED(converter->CopyPixels(nullptr,side*4,UINT(result.size()),result.data())))return nullptr;
    pixels.swap(result);return pixels.data();
}
}
