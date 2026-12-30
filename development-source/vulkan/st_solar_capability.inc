// Compiled only into the native Solar shadow preview. Probe without changing
// SDL's window, the active renderer, the selected GPU, or the player's profile.
#ifdef _WIN32
#include <vector>
#include "vulkan/vulkan.h"

static bool ST_SolarGraphicsDevice(VkInstance instance, PFN_vkGetInstanceProcAddr proc) {
    auto devices = (PFN_vkEnumeratePhysicalDevices)proc(instance, "vkEnumeratePhysicalDevices");
    auto families = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)proc(instance, "vkGetPhysicalDeviceQueueFamilyProperties");
    auto extensions = (PFN_vkEnumerateDeviceExtensionProperties)proc(instance, "vkEnumerateDeviceExtensionProperties");
    if (!devices || !families || !extensions) return false;
    uint32_t count = 0;
    if (devices(instance, &count, nullptr) != VK_SUCCESS || !count) return false;
    std::vector<VkPhysicalDevice> hardware(count);
    if (devices(instance, &count, hardware.data()) != VK_SUCCESS) return false;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t numQueues = 0, numExtensions = 0;
        families(hardware[i], &numQueues, nullptr);
        if (!numQueues || extensions(hardware[i], nullptr, &numExtensions, nullptr) != VK_SUCCESS || !numExtensions)
            continue;
        std::vector<VkQueueFamilyProperties> queues(numQueues);
        families(hardware[i], &numQueues, queues.data());
        bool graphics = false;
        for (uint32_t j = 0; j < numQueues; ++j)
            graphics |= queues[j].queueCount && (queues[j].queueFlags & VK_QUEUE_GRAPHICS_BIT);
        if (!graphics) continue;
        std::vector<VkExtensionProperties> supported(numExtensions);
        if (extensions(hardware[i], nullptr, &numExtensions, supported.data()) != VK_SUCCESS) continue;
        for (uint32_t j = 0; j < numExtensions; ++j)
            if (!strcmp(supported[j].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) return true;
    }
    return false;
}

extern "C" Q_EXPORT unsigned QDECL STSolar_ShadowPreviewVersion() {
    HMODULE loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!loader) return 0;
    auto proc = (PFN_vkGetInstanceProcAddr)GetProcAddress(loader, "vkGetInstanceProcAddr");
    auto create = proc ? (PFN_vkCreateInstance)proc(VK_NULL_HANDLE, "vkCreateInstance") : nullptr;
    const char *required[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
    VkApplicationInfo app = {};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "OpenJK";
    app.pEngineName = "Quake3";
    app.apiVersion = app.engineVersion = app.applicationVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = 2;
    info.ppEnabledExtensionNames = required;
    VkInstance instance = VK_NULL_HANDLE;
    bool supported = false;
    if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
        auto destroy = (PFN_vkDestroyInstance)proc(instance, "vkDestroyInstance");
        try { supported = ST_SolarGraphicsDevice(instance, proc); }
        catch (const std::bad_alloc &) { supported = false; }
        if (destroy) destroy(instance, nullptr);
    }
    FreeLibrary(loader);
    return supported ? 1 : 0;
}
#endif
