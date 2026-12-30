// Vulkan compute queries for the same finite ray segments used by the CPU path.
// Builds run at map load or when lighting changes, before a render pass begins.
#include "st_ray_query_program.inc"
extern bool ST_RayDeviceEnabled();
namespace stRayGPU {
struct Segment { stRay::Vec origin; float limit; stRay::Vec direction; float pad=0; };
static_assert(sizeof(Segment)==32 && sizeof(stRay::Hit)==16,"Ray query buffer layout");
constexpr uint32_t capacity=16384;
struct Buffer { VkBuffer handle{}; VkDeviceMemory memory{}; void *mapped=nullptr; VkDeviceAddress address=0; };
struct Structure { Buffer buffer; VkAccelerationStructureKHR handle{}; };
struct GPU {
    Structure bottom,top;
    Buffer vertices,instance,scratch,inputs,outputs;
    VkCommandPool pool{}; VkCommandBuffer command{}; VkFence fence{};
    VkDescriptorSetLayout bindings{}; VkDescriptorPool descriptors{}; VkDescriptorSet set{};
    VkPipelineLayout layout{}; VkShaderModule shader{}; VkPipeline pipeline{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDeviceSize alignment=0;
    PFN_vkGetBufferDeviceAddress address=nullptr;
    PFN_vkCreateAccelerationStructureKHR createAS=nullptr;
    PFN_vkDestroyAccelerationStructureKHR destroyAS=nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR sizes=nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR buildAS=nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR asAddress=nullptr;
    PFN_vkCmdDispatch dispatch=nullptr;
    PFN_vkCreateComputePipelines createPipeline=nullptr;
    bool failed=false;

    void release(Buffer &b) {
        if(b.mapped) qvkUnmapMemory(vk.device,b.memory);
        if(b.handle) qvkDestroyBuffer(vk.device,b.handle,nullptr);
        if(b.memory) qvkFreeMemory(vk.device,b.memory,nullptr);
        b={};
    }
    void reset() {
        if (pipeline) qvkDestroyPipeline(vk.device,pipeline,nullptr);
        if (shader) qvkDestroyShaderModule(vk.device,shader,nullptr);
        if (layout) qvkDestroyPipelineLayout(vk.device,layout,nullptr);
        if (descriptors) qvkDestroyDescriptorPool(vk.device,descriptors,nullptr);
        if (bindings) qvkDestroyDescriptorSetLayout(vk.device,bindings,nullptr);
        if (fence) qvkDestroyFence(vk.device,fence,nullptr);
        if (pool) qvkDestroyCommandPool(vk.device,pool,nullptr);
        for(auto *s:{&top,&bottom}) {
            if(s->handle) destroyAS(vk.device,s->handle,nullptr);
            release(s->buffer);
        }
        for(auto *b:{&vertices,&instance,&scratch,&inputs,&outputs}) release(*b);
        *this=GPU{};
    }
    bool buffer(Buffer &b,VkDeviceSize bytes,VkBufferUsageFlags usage,bool host,bool withAddress) {
        VkBufferCreateInfo desc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        desc.size=bytes; desc.usage=usage; desc.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        if(withAddress) desc.usage|=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        if(qvkCreateBuffer(vk.device,&desc,nullptr,&b.handle)!=VK_SUCCESS) return false;
        VkMemoryRequirements req{};
        qvkGetBufferMemoryRequirements(vk.device,b.handle,&req);
        const VkMemoryPropertyFlags flags=host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT :
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        uint32_t type=0;
        while(type<memory.memoryTypeCount &&
              (!(req.memoryTypeBits&(1u<<type)) || (memory.memoryTypes[type].propertyFlags&flags)!=flags)) ++type;
        if(type==memory.memoryTypeCount) return false;
        VkMemoryAllocateFlagsInfo deviceAddress{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
        deviceAddress.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.pNext=withAddress ? &deviceAddress : nullptr; alloc.allocationSize=req.size; alloc.memoryTypeIndex=type;
        if(qvkAllocateMemory(vk.device,&alloc,nullptr,&b.memory)!=VK_SUCCESS ||
           qvkBindBufferMemory(vk.device,b.handle,b.memory,0)!=VK_SUCCESS) return false;
        if(withAddress) {
            VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; info.buffer=b.handle;
            b.address=address(vk.device,&info);
            if(!b.address) return false;
        }
        return !host || qvkMapMemory(vk.device,b.memory,0,bytes,0,&b.mapped)==VK_SUCCESS;
    }
    bool begin() {
        if(qvkResetCommandBuffer(command,0)!=VK_SUCCESS) return false;
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        return qvkBeginCommandBuffer(command,&info)==VK_SUCCESS;
    }
    bool finish() {
        if(qvkEndCommandBuffer(command)!=VK_SUCCESS || qvkResetFences(vk.device,1,&fence)!=VK_SUCCESS) return false;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1; submit.pCommandBuffers=&command;
        return qvkQueueSubmit(vk.queue,1,&submit,fence)==VK_SUCCESS &&
               qvkWaitForFences(vk.device,1,&fence,VK_TRUE,UINT64_MAX)==VK_SUCCESS;
    }
    bool build(Structure &s,VkAccelerationStructureTypeKHR type,const VkAccelerationStructureGeometryKHR &geometry,uint32_t count) {
        VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        info.type=type; info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        info.geometryCount=1; info.pGeometries=&geometry;
        VkAccelerationStructureBuildSizesInfoKHR size{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        sizes(vk.device,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&count,&size);
        if(!size.accelerationStructureSize || !size.buildScratchSize ||
           !buffer(s.buffer,size.accelerationStructureSize,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,false,true) ||
           !buffer(scratch,size.buildScratchSize+alignment,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,false,true)) return false;
        VkAccelerationStructureCreateInfoKHR desc{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
        desc.type=type; desc.buffer=s.buffer.handle; desc.size=size.accelerationStructureSize;
        if(createAS(vk.device,&desc,nullptr,&s.handle)!=VK_SUCCESS || !begin()) return false;
        info.dstAccelerationStructure=s.handle;
        info.scratchData.deviceAddress=(scratch.address+alignment-1)&~(alignment-1);
        VkAccelerationStructureBuildRangeInfoKHR range{}; range.primitiveCount=count;
        const VkAccelerationStructureBuildRangeInfoKHR *ranges[]={&range};
        buildAS(command,1,&info,ranges);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        barrier.dstAccessMask=VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        qvkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            0,1,&barrier,0,nullptr,0,nullptr);
        if(!finish()) return false;
        release(scratch);
        return true;
    }
    bool geometry(const stRay::Scene &scene) {
        const uint32_t count=uint32_t(scene.triangles.size());
        if(!count || !buffer(vertices,VkDeviceSize(count)*3*sizeof(stRay::Vec),
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,true,true)) return false;
        auto *dst=static_cast<stRay::Vec *>(vertices.mapped);
        for(const auto &t:scene.triangles) {
            *dst++=t.a; *dst++=stRay::add(t.a,t.ab); *dst++=stRay::add(t.a,t.ac);
        }
        VkAccelerationStructureGeometryKHR mesh{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        mesh.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR; mesh.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto &t=mesh.geometry.triangles; t.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        t.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT; t.vertexData.deviceAddress=vertices.address;
        t.vertexStride=sizeof(stRay::Vec); t.maxVertex=count*3-1; t.indexType=VK_INDEX_TYPE_NONE_KHR;
        if(!build(bottom,VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,mesh,count)) return false;
        release(vertices);
        VkAccelerationStructureDeviceAddressInfoKHR lookup{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
        lookup.accelerationStructure=bottom.handle;
        VkAccelerationStructureInstanceKHR item{};
        item.transform.matrix[0][0]=item.transform.matrix[1][1]=item.transform.matrix[2][2]=1.f;
        item.mask=255; item.flags=VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        item.accelerationStructureReference=asAddress(vk.device,&lookup);
        if(!item.accelerationStructureReference || !buffer(instance,sizeof(item),
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR,true,true)) return false;
        memcpy(instance.mapped,&item,sizeof(item));
        VkAccelerationStructureGeometryKHR one{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        one.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
        one.geometry.instances.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
        one.geometry.instances.data.deviceAddress=instance.address;
        if(!build(top,VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,one,1)) return false;
        release(instance);
        return true;
    }
    bool makePipeline() {
        VkDescriptorSetLayoutBinding slots[3]{};
        for(uint32_t i=0;i<3;++i) {
            slots[i].binding=i; slots[i].descriptorCount=1; slots[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
            slots[i].descriptorType=i ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        }
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount=3; dl.pBindings=slots;
        if(qvkCreateDescriptorSetLayout(vk.device,&dl,nullptr,&bindings)!=VK_SUCCESS) return false;
        const VkDescriptorPoolSize poolSizes[]={{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets=1; dp.poolSizeCount=2; dp.pPoolSizes=poolSizes;
        if(qvkCreateDescriptorPool(vk.device,&dp,nullptr,&descriptors)!=VK_SUCCESS) return false;
        VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        sa.descriptorPool=descriptors; sa.descriptorSetCount=1; sa.pSetLayouts=&bindings;
        if(qvkAllocateDescriptorSets(vk.device,&sa,&set)!=VK_SUCCESS) return false;
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(uint32_t)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount=1; pl.pSetLayouts=&bindings; pl.pushConstantRangeCount=1; pl.pPushConstantRanges=&range;
        if(qvkCreatePipelineLayout(vk.device,&pl,nullptr,&layout)!=VK_SUCCESS) return false;
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.codeSize=sizeof(stRayQueryCode); sm.pCode=stRayQueryCode;
        if(qvkCreateShaderModule(vk.device,&sm,nullptr,&shader)!=VK_SUCCESS) return false;
        VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cp.layout=layout; cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT; cp.stage.module=shader; cp.stage.pName="main";
        if(createPipeline(vk.device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline)!=VK_SUCCESS) return false;
        if(!buffer(inputs,capacity*sizeof(Segment),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,false) ||
           !buffer(outputs,capacity*sizeof(stRay::Hit),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,false)) return false;
        VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        as.accelerationStructureCount=1; as.pAccelerationStructures=&top.handle;
        VkDescriptorBufferInfo buffers[]={{inputs.handle,0,VK_WHOLE_SIZE},{outputs.handle,0,VK_WHOLE_SIZE}};
        VkWriteDescriptorSet updates[3]{};
        for(uint32_t i=0;i<3;++i) {
            auto &u=updates[i]; u.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; u.dstSet=set;
            u.dstBinding=i; u.descriptorType=slots[i].descriptorType; u.descriptorCount=1;
            if(i) u.pBufferInfo=&buffers[i-1]; else u.pNext=&as;
        }
        qvkUpdateDescriptorSets(vk.device,3,updates,0,nullptr);
        return true;
    }
    bool initialize(const stRay::Scene &scene) {
        if(!ST_RayDeviceEnabled()) return false;
#define ST_RAY_PROC(member,name) member=(PFN_##name)qvkGetDeviceProcAddr(vk.device,#name); if(!member) return false
        ST_RAY_PROC(address,vkGetBufferDeviceAddress);
        ST_RAY_PROC(createAS,vkCreateAccelerationStructureKHR);
        ST_RAY_PROC(destroyAS,vkDestroyAccelerationStructureKHR);
        ST_RAY_PROC(sizes,vkGetAccelerationStructureBuildSizesKHR);
        ST_RAY_PROC(buildAS,vkCmdBuildAccelerationStructuresKHR);
        ST_RAY_PROC(asAddress,vkGetAccelerationStructureDeviceAddressKHR);
        ST_RAY_PROC(dispatch,vkCmdDispatch);
        ST_RAY_PROC(createPipeline,vkCreateComputePipelines);
#undef ST_RAY_PROC
        auto props=(PFN_vkGetPhysicalDeviceProperties2)qvkGetInstanceProcAddr(vk.instance,"vkGetPhysicalDeviceProperties2");
        if(!props) return false;
        VkPhysicalDeviceAccelerationStructurePropertiesKHR as{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
        VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        p.pNext=&as; props(vk.physical_device,&p);
        alignment=as.minAccelerationStructureScratchOffsetAlignment;
        if(!alignment || scene.triangles.size()>as.maxPrimitiveCount || !as.maxInstanceCount) return false;
        qvkGetPhysicalDeviceMemoryProperties(vk.physical_device,&memory);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex=vk.queue_family_index;
        if(qvkCreateCommandPool(vk.device,&pc,nullptr,&pool)!=VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool=pool; ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount=1;
        VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        return qvkAllocateCommandBuffers(vk.device,&ca,&command)==VK_SUCCESS &&
               qvkCreateFence(vk.device,&fc,nullptr,&fence)==VK_SUCCESS && geometry(scene) && makePipeline();
    }
    bool trace(const Segment *rays,stRay::Hit *hits,uint32_t count) {
        memcpy(inputs.mapped,rays,count*sizeof(*rays));
        if(!begin()) return false;
        qvkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        qvkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        qvkCmdPushConstants(command,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(count),&count);
        dispatch(command,(count+63)/64,1,1);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT; barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        qvkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                              0,1,&barrier,0,nullptr,0,nullptr);
        if(!finish()) return false;
        memcpy(hits,outputs.mapped,count*sizeof(*hits));
        return true;
    }
};
static GPU device;
}
void R_STResetRayDevice() { stRayGPU::device.reset(); }
