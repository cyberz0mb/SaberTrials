#pragma once

#include <SDL_cpuinfo.h>
#include <string>
#ifdef _WIN32
#include <dxgi.h>
#endif

namespace st_video {
// Keep only the comparable part of names such as "NVIDIA GeForce .../PCIe/SSE2".
static std::string adapterKey(const char *name) {
    std::string key;
    for (const char *p = name; p && *p; ++p) {
        if (*p >= 'A' && *p <= 'Z') key += char(*p - 'A' + 'a');
        else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) key += *p;
    }
    return key;
}

static int dedicatedMiB(const std::string &active) {
#ifdef _WIN32
    // Match the renderer in use. A laptop may also advertise an idle discrete GPU.
    HMODULE module = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return 0;
    typedef HRESULT (WINAPI *CreateFactory)(REFIID, void **);
    auto create = reinterpret_cast<CreateFactory>(GetProcAddress(module, "CreateDXGIFactory1"));
    IDXGIFactory1 *factory = nullptr;
    int memory = 0;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) {
        IDXGIAdapter1 *adapter = nullptr;
        for (UINT index = 0; factory->EnumAdapters1(index, &adapter) == S_OK; ++index) {
            DXGI_ADAPTER_DESC1 desc = {};
            char description[512] = {};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, description, sizeof(description), nullptr, nullptr)) {
                const auto key = adapterKey(description);
                if (!key.empty() && active.find(key) != std::string::npos)
                    memory = int(desc.DedicatedVideoMemory / (1024 * 1024));
            }
            adapter->Release();
            if (memory) break;
        }
        factory->Release();
    }
    FreeLibrary(module);
    return memory;
#else
    (void)active;
    return 0;
#endif
}

static int recommend(const std::string &gpu, int vram, int ram, int cores, int textureLimit,
                     int width, int height, bool vulkanUploadLimit=false) {
    // Vulkan reports its capped image upload size, even on a high-memory GPU.
    const int requiredTextureLimit = vulkanUploadLimit ? 2048 : 4096;
    const bool software = gpu.find("llvmpipe") != std::string::npos || gpu.find("softpipe") != std::string::npos ||
                          gpu.find("swiftshader") != std::string::npos ||
                          gpu.find("gdigeneric") != std::string::npos || gpu.find("basicrender") != std::string::npos;
    if (software || (ram > 0 && ram < 6000) || (cores > 0 && cores < 4) ||
        (textureLimit > 0 && textureLimit < requiredTextureLimit && vram < 2048) || (vram > 0 && vram < 2048))
        return 0;
    const long long pixels = static_cast<long long>(width) * height;
    const int minimumVRAM = pixels > 2560LL * 1440 ? 8192 : 6144;
    if (width > 0 && height > 0 && ram >= 12000 && cores >= 6 &&
        textureLimit >= requiredTextureLimit && vram >= minimumVRAM)
        return 2;
    return 1;
}
}
