// Optional hardware ray queries on the graphics device. Keep the ordinary
// device creation path available if a driver advertises an unusable feature.
#include <algorithm>
#include <vector>
static uint32_t stRayInstanceAPI;
static bool stRayDeviceEnabled;
bool ST_RayDeviceEnabled() { return stRayDeviceEnabled; }

static uint32_t ST_InstanceAPI(uint32_t baseline) {
    const auto enumerate=(PFN_vkEnumerateInstanceVersion)qvkGetInstanceProcAddr(VK_NULL_HANDLE,"vkEnumerateInstanceVersion");
    uint32_t version=VK_API_VERSION_1_0;
    stRayInstanceAPI=enumerate && enumerate(&version)==VK_SUCCESS && version>=VK_API_VERSION_1_2
        ? VK_API_VERSION_1_2 : baseline;
    return stRayInstanceAPI;
}

static VkResult ST_CreateRayDevice(VkPhysicalDevice physical,const VkDeviceCreateInfo &base,VkDevice *out) {
    stRayDeviceEnabled=false;
    auto regular=[&](){return qvkCreateDevice(physical,&base,nullptr,out);};
    VkPhysicalDeviceProperties properties{};
    qvkGetPhysicalDeviceProperties(physical,&properties);
    if (stRayInstanceAPI<VK_API_VERSION_1_2 || properties.apiVersion<VK_API_VERSION_1_2) return regular();
    uint32_t count=0;
    qvkGetPhysicalDeviceQueueFamilyProperties(physical,&count,nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    qvkGetPhysicalDeviceQueueFamilyProperties(physical,&count,queues.data());
    if (vk.queue_family_index>=count || !(queues[vk.queue_family_index].queueFlags&VK_QUEUE_COMPUTE_BIT)) return regular();
    if (qvkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr)!=VK_SUCCESS) return regular();
    std::vector<VkExtensionProperties> supported(count);
    if (qvkEnumerateDeviceExtensionProperties(physical,nullptr,&count,supported.data())!=VK_SUCCESS) return regular();
    std::vector<const char *> names(base.ppEnabledExtensionNames,base.ppEnabledExtensionNames+base.enabledExtensionCount);
    for(const auto name:{VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,VK_KHR_RAY_QUERY_EXTENSION_NAME,
                         VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME}) {
        if (std::none_of(supported.begin(),supported.end(),[&](const VkExtensionProperties &e){return !strcmp(name,e.extensionName);}))
            return regular();
        names.push_back(name);
    }
    const auto get=(PFN_vkGetPhysicalDeviceFeatures2)qvkGetInstanceProcAddr(vk.instance,"vkGetPhysicalDeviceFeatures2");
    if (!get) return regular();
    VkPhysicalDeviceBufferDeviceAddressFeatures address{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR accel{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceRayQueryFeaturesKHR query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext=&query; query.pNext=&accel; accel.pNext=&address;
    get(physical,&features);
    if (!address.bufferDeviceAddress || !accel.accelerationStructure || !query.rayQuery) return regular();
    address={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
    accel={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    query={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    address.bufferDeviceAddress=accel.accelerationStructure=query.rayQuery=VK_TRUE;
    bool existingAddress=false;
    for(auto *p=(const VkBaseInStructure*)base.pNext;p;p=p->pNext)
        if (p->sType==address.sType) existingAddress=true;
    address.pNext=const_cast<void *>(base.pNext);
    accel.pNext=existingAddress ? address.pNext : &address;
    query.pNext=&accel;
    auto request=base;
    request.pNext=&query; request.enabledExtensionCount=uint32_t(names.size()); request.ppEnabledExtensionNames=names.data();
    const auto status=qvkCreateDevice(physical,&request,nullptr,out);
    if (status!=VK_SUCCESS) return regular();
    stRayDeviceEnabled=true;
    return status;
}
