// Surface negotiation happens before attachment allocation and again when the
// swapchain is rebuilt. A mode requires the complete format/color-space pair.
#include "st_hdr_monitor.h"

static bool stHdrColorSpaces;
static bool stHdrMetadata;
#ifdef _WIN32
static HMONITOR stLastHdrMonitor;
#endif

static void ST_ChooseHdrOutput(VkPhysicalDevice gpu, const VkSurfaceFormatKHR *modes, uint32_t count) {
    vk.hdrOutput=0;
    vk.hdrPeak=400.f;
    float reportedPeak=0;
    bool active=true;
#ifdef _WIN32
    stLastHdrMonitor=MonitorFromWindow(static_cast<HWND>(window.handle),MONITOR_DEFAULTTONEAREST);
    const auto display=ST_GetHdrDisplay(stLastHdrMonitor);
    active=display.active;
    reportedPeak=display.peakNits;
#endif
    if (r_stVulkanHDR->integer && active && stHdrColorSpaces) {
        VkFormatProperties props{};
        qvkGetPhysicalDeviceFormatProperties(gpu,VK_FORMAT_R16G16B16A16_SFLOAT,&props);
        const VkFormatFeatureFlags wanted=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        if ((props.optimalTilingFeatures & wanted)==wanted) {
            for (uint32_t i=0;i<count;++i) {
                const auto &mode=modes[i];
                if (mode.colorSpace==VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT && mode.format==VK_FORMAT_R16G16B16A16_SFLOAT) {
                    vk.present_format=mode;
                    vk.hdrOutput=1;
                    break;
                }
                if (mode.colorSpace==VK_COLOR_SPACE_HDR10_ST2084_EXT &&
                    (mode.format==VK_FORMAT_A2B10G10R10_UNORM_PACK32 || mode.format==VK_FORMAT_A2R10G10B10_UNORM_PACK32)) {
                    vk.present_format=mode;
                    vk.hdrOutput=2;
                }
            }
        }
    }
    const float peak=r_stHDRPeak->value>0 ? r_stHDRPeak->value : reportedPeak;
    vk.hdrPeak=(peak>=150.f && peak<=10000.f) ? peak : 400.f;
    const char *status=vk.hdrOutput==1 ? "HDR scRGB" : vk.hdrOutput==2 ? "HDR10 PQ" : "SDR";
    ri.Cvar_Set("r_stHDROutput",status);
    ri.Printf(PRINT_ALL,"Saber Trials display output: %s (HDR setting %s, display HDR %s)\n",
              status,r_stVulkanHDR->integer ? "Auto":"Off",active ? "active":"inactive");
}

static VkSampleCountFlags ST_FormatSamples(VkPhysicalDevice gpu,VkFormat format,VkImageUsageFlags usage) {
    auto query=(PFN_vkGetPhysicalDeviceImageFormatProperties)qvkGetInstanceProcAddr(vk.instance,"vkGetPhysicalDeviceImageFormatProperties");
    VkImageFormatProperties props{};
    if (!query || query(gpu,format,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,usage,0,&props)!=VK_SUCCESS)
        return VK_SAMPLE_COUNT_1_BIT;
    return props.sampleCounts;
}

VkSampleCountFlags ST_HdrSamples() {
    return ST_FormatSamples(vk.physical_device,vk.color_format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &
           ST_FormatSamples(vk.physical_device,vk.depth_format,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
}

void ST_HdrSwapchainMetadata(VkSwapchainKHR chain) {
    if (vk.hdrOutput!=2 || !stHdrMetadata) return;
    auto set=(PFN_vkSetHdrMetadataEXT)qvkGetDeviceProcAddr(vk.device,"vkSetHdrMetadataEXT");
    if (!set) return;
    VkHdrMetadataEXT meta{};
    meta.sType=VK_STRUCTURE_TYPE_HDR_METADATA_EXT;
    meta.displayPrimaryRed={.708f,.292f};
    meta.displayPrimaryGreen={.170f,.797f};
    meta.displayPrimaryBlue={.131f,.046f};
    meta.whitePoint={.3127f,.3290f};
    meta.maxLuminance=meta.maxContentLightLevel=vk.hdrPeak;
    set(vk.device,1,&chain,&meta);
}

bool ST_HdrMonitorMoved() {
#ifdef _WIN32
    // Windows invalidates the surface when the desktop output mode changes.
    // Moving a window between two displays need not invalidate the surface.
    static int lastCheck=0;
    const int now=ri.Milliseconds();
    if (r_stVulkanHDR->integer && (now<lastCheck || now-lastCheck>=600)) {
        lastCheck=now;
        return stLastHdrMonitor!=MonitorFromWindow(static_cast<HWND>(window.handle),MONITOR_DEFAULTTONEAREST);
    }
#endif
    return false;
}
