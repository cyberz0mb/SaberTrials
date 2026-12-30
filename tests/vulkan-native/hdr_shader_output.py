"""Draw through the shipped Vulkan HDR shader and read back scRGB and HDR10 pixels.

Requires the Python vulkan package and a hardware Vulkan device. No window is created.
"""
import argparse
from contextlib import ExitStack
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import struct

import vulkan as vk


ROOT = Path(__file__).resolve().parents[2]
SWATCHES = {
    "black": (0, 0, 0), "midtone": (.5, .5, .5), "paper_white": (1, 1, 1),
    "highlight": (2, 2, 2), "bright": (4, 4, 4), "peak": (16, 16, 16),
    "red": (1, 0, 0), "green": (0, 1, 0), "blue": (0, 0, 1), "mixed": (.25, 1, 2),
}


def reference(rgb, white, peak, mode):
    linear = [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in rgb]
    white = min(white, peak * .85)
    high = max(linear)
    if high > 1:
        room = peak / white - 1
        linear = [v * (1 + room * -math.expm1(-(high - 1) / room)) / high for v in linear]
    nits = [v * white for v in linear]
    if mode == 1:
        return [v / 80 for v in nits]
    # Rows of the linear BT.709 to BT.2020 primary conversion; PQ takes absolute nits.
    matrix = ((.627404, .329283, .043313), (.069097, .919540, .011363), (.016392, .088013, .895595))
    result = []
    for row in matrix:
        value = max(0, min(1, sum(a * b for a, b in zip(row, nits)) / 10000))
        p = value ** (2610 / 16384)
        result.append(((3424 / 4096 + 2413 / 128 * p) / (1 + 2392 / 128 * p)) ** (2523 / 32))
    return result


def embedded_shaders(renderer):
    binary = renderer.read_bytes()
    data = (ROOT / "dist/compat/engine/codemp/rd-vulkan/shaders/spirv/shader_data.c").read_text()
    match = re.search(r"gamma_vert_spv\[\d+\]\s*=\s*\{([^}]+)\}", data)
    vertex = bytes(int(word, 16) for word in re.findall(r"0x([\da-fA-F]+)", match[1]))
    fragment = (ROOT / "development-source/vulkan/st_hdr_gamma.spv").read_bytes()
    result = []
    for blob in (vertex, fragment):
        assert binary.count(blob) == 1, "Expected exactly one matching shader in the requested renderer"
        offset = binary.index(blob)
        result.append(binary[offset:offset + len(blob)])
    return result


def render(device, gpu, family, modules, white, peak, mode, cleanup):
    dtype = vk.VK_FORMAT_R16G16B16A16_SFLOAT if mode == 1 else vk.VK_FORMAT_A2B10G10R10_UNORM_PACK32
    pixel_bytes = 8 if mode == 1 else 4
    output_size = len(SWATCHES) * pixel_bytes
    memory_props = vk.vkGetPhysicalDeviceMemoryProperties(gpu)
    region = vk.VkImageSubresourceRange(aspectMask=vk.VK_IMAGE_ASPECT_COLOR_BIT, levelCount=1, layerCount=1)
    extent = vk.VkExtent3D(width=1, height=1, depth=1)
    rectangle = vk.VkRect2D(offset=vk.VkOffset2D(x=0, y=0), extent=vk.VkExtent2D(width=1, height=1))

    def own(create, destroy, info):
        handle = create(device, info, None)
        cleanup.callback(destroy, device, handle, None)
        return handle

    def memory(requirements, flags):
        index = next(i for i in range(memory_props.memoryTypeCount)
                     if requirements.memoryTypeBits & (1 << i) and
                     memory_props.memoryTypes[i].propertyFlags & flags == flags)
        alloc = vk.VkMemoryAllocateInfo(allocationSize=requirements.size, memoryTypeIndex=index)
        return own(vk.vkAllocateMemory, vk.vkFreeMemory, alloc)

    def image(fmt, usage):
        info = vk.VkImageCreateInfo(imageType=vk.VK_IMAGE_TYPE_2D, format=fmt, extent=extent, mipLevels=1,
                                    arrayLayers=1, samples=vk.VK_SAMPLE_COUNT_1_BIT, tiling=vk.VK_IMAGE_TILING_OPTIMAL,
                                    usage=usage, sharingMode=vk.VK_SHARING_MODE_EXCLUSIVE)
        handle = vk.vkCreateImage(device, info, None)
        allocation = memory(vk.vkGetImageMemoryRequirements(device, handle), vk.VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
        cleanup.callback(vk.vkDestroyImage, device, handle, None)
        vk.vkBindImageMemory(device, handle, allocation, 0)
        view = own(vk.vkCreateImageView, vk.vkDestroyImageView, vk.VkImageViewCreateInfo(
            image=handle, viewType=vk.VK_IMAGE_VIEW_TYPE_2D, format=fmt, subresourceRange=region))
        return handle, view

    sampled, source_view = image(vk.VK_FORMAT_R16G16B16A16_SFLOAT,
                                 vk.VK_IMAGE_USAGE_SAMPLED_BIT | vk.VK_IMAGE_USAGE_TRANSFER_DST_BIT)
    target, target_view = image(dtype, vk.VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | vk.VK_IMAGE_USAGE_TRANSFER_SRC_BIT)
    buffer_info = vk.VkBufferCreateInfo(size=output_size, usage=vk.VK_BUFFER_USAGE_TRANSFER_DST_BIT)
    buffer = vk.vkCreateBuffer(device, buffer_info, None)
    host = memory(vk.vkGetBufferMemoryRequirements(device, buffer),
                  vk.VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | vk.VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
    cleanup.callback(vk.vkDestroyBuffer, device, buffer, None)
    vk.vkBindBufferMemory(device, buffer, host, 0)

    sampler = own(vk.vkCreateSampler, vk.vkDestroySampler, vk.VkSamplerCreateInfo(
        magFilter=vk.VK_FILTER_NEAREST, minFilter=vk.VK_FILTER_NEAREST,
        addressModeU=vk.VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, addressModeV=vk.VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        addressModeW=vk.VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, maxLod=0))
    descriptor_type = vk.VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
    binding = vk.VkDescriptorSetLayoutBinding(binding=0, descriptorType=descriptor_type, descriptorCount=1,
                                              stageFlags=vk.VK_SHADER_STAGE_FRAGMENT_BIT)
    set_layout = own(vk.vkCreateDescriptorSetLayout, vk.vkDestroyDescriptorSetLayout,
                     vk.VkDescriptorSetLayoutCreateInfo(pBindings=[binding]))
    layout = own(vk.vkCreatePipelineLayout, vk.vkDestroyPipelineLayout, vk.VkPipelineLayoutCreateInfo(pSetLayouts=[set_layout]))
    pool = own(vk.vkCreateDescriptorPool, vk.vkDestroyDescriptorPool, vk.VkDescriptorPoolCreateInfo(
        maxSets=1, pPoolSizes=[vk.VkDescriptorPoolSize(type=descriptor_type, descriptorCount=1)]))
    descriptor = vk.vkAllocateDescriptorSets(device, vk.VkDescriptorSetAllocateInfo(
        descriptorPool=pool, pSetLayouts=[set_layout]))[0]
    image_data = vk.VkDescriptorImageInfo(sampler=sampler, imageView=source_view, imageLayout=vk.VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
    update = vk.VkWriteDescriptorSet(dstSet=descriptor, descriptorCount=1, descriptorType=descriptor_type, pImageInfo=[image_data])
    vk.vkUpdateDescriptorSets(device, 1, [update], 0, None)

    attachment = vk.VkAttachmentDescription(format=dtype, samples=vk.VK_SAMPLE_COUNT_1_BIT,
        loadOp=vk.VK_ATTACHMENT_LOAD_OP_DONT_CARE, storeOp=vk.VK_ATTACHMENT_STORE_OP_STORE,
        stencilLoadOp=vk.VK_ATTACHMENT_LOAD_OP_DONT_CARE, stencilStoreOp=vk.VK_ATTACHMENT_STORE_OP_DONT_CARE,
        initialLayout=vk.VK_IMAGE_LAYOUT_UNDEFINED, finalLayout=vk.VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
    subpass = vk.VkSubpassDescription(pipelineBindPoint=vk.VK_PIPELINE_BIND_POINT_GRAPHICS,
        pColorAttachments=[vk.VkAttachmentReference(attachment=0, layout=vk.VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)])
    transfer = vk.VK_PIPELINE_STAGE_TRANSFER_BIT
    color = vk.VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
    dependencies = [
        vk.VkSubpassDependency(srcSubpass=vk.VK_SUBPASS_EXTERNAL, dstSubpass=0, srcStageMask=transfer,
            srcAccessMask=vk.VK_ACCESS_TRANSFER_READ_BIT, dstStageMask=color, dstAccessMask=vk.VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT),
        vk.VkSubpassDependency(srcSubpass=0, dstSubpass=vk.VK_SUBPASS_EXTERNAL, srcStageMask=color,
            srcAccessMask=vk.VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, dstStageMask=transfer, dstAccessMask=vk.VK_ACCESS_TRANSFER_READ_BIT)]
    renderpass = own(vk.vkCreateRenderPass, vk.vkDestroyRenderPass, vk.VkRenderPassCreateInfo(
        pAttachments=[attachment], pSubpasses=[subpass], pDependencies=dependencies))
    fb = own(vk.vkCreateFramebuffer, vk.vkDestroyFramebuffer, vk.VkFramebufferCreateInfo(
        renderPass=renderpass, pAttachments=[target_view], width=1, height=1, layers=1))

    values = vk.ffi.new("char[]", struct.pack("<fffiff", 1, 1, 0, mode, white, peak))
    entries = [vk.VkSpecializationMapEntry(constantID=k, size=4, offset=i * 4) for i, k in enumerate((0, 1, 2, 11, 12, 13))]
    spec = vk.VkSpecializationInfo(pMapEntries=entries, dataSize=24, pData=values)
    stages = [vk.VkPipelineShaderStageCreateInfo(stage=vk.VK_SHADER_STAGE_VERTEX_BIT, module=modules[0], pName="main"),
              vk.VkPipelineShaderStageCreateInfo(stage=vk.VK_SHADER_STAGE_FRAGMENT_BIT, module=modules[1], pName="main",
                                                 pSpecializationInfo=spec)]
    pipeline_info = vk.VkGraphicsPipelineCreateInfo(pStages=stages, pVertexInputState=vk.VkPipelineVertexInputStateCreateInfo(),
        pInputAssemblyState=vk.VkPipelineInputAssemblyStateCreateInfo(topology=vk.VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP),
        pViewportState=vk.VkPipelineViewportStateCreateInfo(pViewports=[vk.VkViewport(x=0, y=0, width=1, height=1, minDepth=0, maxDepth=1)],
                                                            pScissors=[rectangle]),
        pRasterizationState=vk.VkPipelineRasterizationStateCreateInfo(polygonMode=vk.VK_POLYGON_MODE_FILL, cullMode=vk.VK_CULL_MODE_NONE, lineWidth=1),
        pMultisampleState=vk.VkPipelineMultisampleStateCreateInfo(rasterizationSamples=vk.VK_SAMPLE_COUNT_1_BIT),
        pColorBlendState=vk.VkPipelineColorBlendStateCreateInfo(pAttachments=[vk.VkPipelineColorBlendAttachmentState(colorWriteMask=15)]),
        layout=layout, renderPass=renderpass, subpass=0)
    pipeline = vk.vkCreateGraphicsPipelines(device, vk.VK_NULL_HANDLE, 1, [pipeline_info], None)[0]
    cleanup.callback(vk.vkDestroyPipeline, device, pipeline, None)
    commands = own(vk.vkCreateCommandPool, vk.vkDestroyCommandPool, vk.VkCommandPoolCreateInfo(queueFamilyIndex=family))
    cmd = vk.vkAllocateCommandBuffers(device, vk.VkCommandBufferAllocateInfo(
        commandPool=commands, level=vk.VK_COMMAND_BUFFER_LEVEL_PRIMARY, commandBufferCount=1))[0]
    vk.vkBeginCommandBuffer(cmd, vk.VkCommandBufferBeginInfo())

    def barrier(old, new, src_stage, dst_stage, src_access, dst_access):
        b = vk.VkImageMemoryBarrier(image=sampled, oldLayout=old, newLayout=new, subresourceRange=region,
            srcQueueFamilyIndex=vk.VK_QUEUE_FAMILY_IGNORED, dstQueueFamilyIndex=vk.VK_QUEUE_FAMILY_IGNORED,
            srcAccessMask=src_access, dstAccessMask=dst_access)
        vk.vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, None, 0, None, 1, [b])

    shader = vk.VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    read_layout = vk.VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    write_layout = vk.VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    for i, rgb in enumerate(SWATCHES.values()):
        barrier(read_layout if i else vk.VK_IMAGE_LAYOUT_UNDEFINED, write_layout, shader if i else vk.VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                transfer, vk.VK_ACCESS_SHADER_READ_BIT if i else 0, vk.VK_ACCESS_TRANSFER_WRITE_BIT)
        vk.vkCmdClearColorImage(cmd, sampled, write_layout, vk.VkClearColorValue(float32=[*rgb, 1]), 1, [region])
        barrier(write_layout, read_layout, transfer, shader, vk.VK_ACCESS_TRANSFER_WRITE_BIT, vk.VK_ACCESS_SHADER_READ_BIT)
        vk.vkCmdBeginRenderPass(cmd, vk.VkRenderPassBeginInfo(renderPass=renderpass, framebuffer=fb, renderArea=rectangle),
                                vk.VK_SUBPASS_CONTENTS_INLINE)
        vk.vkCmdBindPipeline(cmd, vk.VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline)
        vk.vkCmdBindDescriptorSets(cmd, vk.VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, [descriptor], 0, None)
        vk.vkCmdDraw(cmd, 4, 1, 0, 0)
        vk.vkCmdEndRenderPass(cmd)
        copy = vk.VkBufferImageCopy(bufferOffset=i * pixel_bytes, imageSubresource=vk.VkImageSubresourceLayers(
            aspectMask=vk.VK_IMAGE_ASPECT_COLOR_BIT, layerCount=1), imageExtent=extent)
        vk.vkCmdCopyImageToBuffer(cmd, target, vk.VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, [copy])
    host_barrier = vk.VkMemoryBarrier(srcAccessMask=vk.VK_ACCESS_TRANSFER_WRITE_BIT, dstAccessMask=vk.VK_ACCESS_HOST_READ_BIT)
    vk.vkCmdPipelineBarrier(cmd, transfer, vk.VK_PIPELINE_STAGE_HOST_BIT, 0, 1, [host_barrier], 0, None, 0, None)
    vk.vkEndCommandBuffer(cmd)
    queue = vk.vkGetDeviceQueue(device, family, 0)
    vk.vkQueueSubmit(queue, 1, [vk.VkSubmitInfo(pCommandBuffers=[cmd])], vk.VK_NULL_HANDLE)
    vk.vkQueueWaitIdle(queue)
    raw = bytes(vk.vkMapMemory(device, host, 0, output_size, 0))
    vk.vkUnmapMemory(device, host)
    rows = {}
    for i, (key, rgb) in enumerate(SWATCHES.items()):
        if mode == 1:
            measured = list(struct.unpack_from("<4e", raw, i * pixel_bytes))
        else:
            word, = struct.unpack_from("<I", raw, i * pixel_bytes)
            measured = [((word >> bit) & 1023) / 1023 for bit in (0, 10, 20)] + [(word >> 30) / 3]
        expected = reference(rgb, white, peak, mode) + [1]
        tolerance = max(.001, max(expected) / 1024) if mode == 1 else .51 / 1023
        assert max(abs(a - b) for a, b in zip(measured, expected)) < tolerance, (key, mode, measured, expected)
        rows[key] = measured[:3]
    return rows


def main(args):
    blobs = embedded_shaders(args.renderer)
    with ExitStack() as cleanup:
        instance = vk.vkCreateInstance(vk.VkInstanceCreateInfo(pApplicationInfo=vk.VkApplicationInfo(
            pApplicationName="Saber Trials HDR readback", apiVersion=vk.VK_API_VERSION_1_0)), None)
        cleanup.callback(vk.vkDestroyInstance, instance, None)
        devices = vk.vkEnumeratePhysicalDevices(instance)
        gpu = next((p for p in devices if vk.vkGetPhysicalDeviceProperties(p).deviceType ==
                    vk.VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU), devices[0])
        family = next(i for i, q in enumerate(vk.vkGetPhysicalDeviceQueueFamilyProperties(gpu)) if q.queueFlags & vk.VK_QUEUE_GRAPHICS_BIT)
        queue = vk.VkDeviceQueueCreateInfo(queueFamilyIndex=family, pQueuePriorities=[1.0])
        device = vk.vkCreateDevice(gpu, vk.VkDeviceCreateInfo(pQueueCreateInfos=[queue]), None)
        cleanup.callback(vk.vkDestroyDevice, device, None)
        modules = []
        for blob in blobs:
            module = vk.vkCreateShaderModule(device, vk.VkShaderModuleCreateInfo(codeSize=len(blob), pCode=blob), None)
            cleanup.callback(vk.vkDestroyShaderModule, device, module, None)
            modules.append(module)
        results = dict(gpu=vk.vkGetPhysicalDeviceProperties(gpu).deviceName, paper_white_nits=args.white,
                       peak_nits=args.peak, renderer_sha256=sha256(args.renderer.read_bytes()).hexdigest(),
                       fragment_sha256=sha256(blobs[1]).hexdigest())
        for mode, name in ((1, "scRGB"), (2, "HDR10_PQ")):
            with ExitStack() as draw_resources:
                results[name] = render(device, gpu, family, modules, args.white, args.peak, mode, draw_resources)
        assert results["scRGB"]["peak"][0] > results["scRGB"]["paper_white"][0] > 0
        if args.peak > 80:
            assert results["scRGB"]["peak"][0] > 1
    args.output.write_text(json.dumps(results, indent=2))
    print(json.dumps(results))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--white", type=float, default=160)
    parser.add_argument("--peak", type=float, default=400)
    main(parser.parse_args())
