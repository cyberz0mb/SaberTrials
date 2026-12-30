// Read the Windows HDR mode and calibrated luminance of the game's monitor.
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <dxgi1_6.h>

struct STHdrDisplay {
    bool active = false;
    float peakNits = 0;
};

inline STHdrDisplay ST_GetHdrDisplay(HMONITOR monitor) {
    STHdrDisplay info;
    HMODULE dll = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return info;
    using FactoryFn = HRESULT (WINAPI *)(REFIID, void **);
    auto create = reinterpret_cast<FactoryFn>(GetProcAddress(dll, "CreateDXGIFactory1"));
    IDXGIFactory1 *factory = nullptr;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) {
        bool found = false;
        for (UINT adapterIndex=0; !found; ++adapterIndex) {
            IDXGIAdapter1 *adapter = nullptr;
            if (factory->EnumAdapters1(adapterIndex, &adapter) != S_OK) break;
            for (UINT index=0; !found; ++index) {
                IDXGIOutput *output = nullptr;
                if (adapter->EnumOutputs(index, &output) != S_OK) break;
                DXGI_OUTPUT_DESC desc{};
                if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor) {
                    found = true;
                    IDXGIOutput6 *modern = nullptr;
                    if (SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void **>(&modern)))) {
                        DXGI_OUTPUT_DESC1 color{};
                        if (SUCCEEDED(modern->GetDesc1(&color))) {
                            info.active = color.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                            info.peakNits = color.MaxLuminance;
                        }
                        modern->Release();
                    }
                }
                output->Release();
            }
            adapter->Release();
        }
        factory->Release();
    }
    FreeLibrary(dll);
    return info;
}
#endif
