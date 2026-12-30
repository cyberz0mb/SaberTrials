"""Stage Vulkan display negotiation and its checked-in SPIR-V presentation shader."""
from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/vulkan"


def stage_vulkan_hdr(tree):
    root = Path(tree) / "codemp/rd-vulkan"

    def replace(file, old, new):
        path = root / file
        text = path.read_text()
        if new in text:
            return
        if text.count(old) != 1:
            raise ValueError(f"Unexpected Vulkan source at {file}: {old[:65]}")
        path.write_text(text.replace(old, new), newline="\n")

    for name in ("st_hdr_output.inc", "st_hdr_monitor.h"):
        shutil.copyfile(SOURCE / name, root / name)
    shutil.copyfile(SOURCE / "st_hdr_gamma.frag", root / "shaders/glsl/st_hdr_gamma.frag")
    spv = (SOURCE / "st_hdr_gamma.spv").read_bytes()
    if spv[:4] != b"\x03\x02\x23\x07" or len(spv) % 4:
        raise ValueError("Invalid HDR presentation shader")
    rows = [",".join(str(v) for v in spv[i:i+24]) for i in range(0,len(spv),24)]
    (root / "st_hdr_shader.inc").write_text("alignas(4) static const uint8_t st_hdr_frag[] = {\n" +
                                            ",\n".join(rows) + "\n};\n", newline="\n")
    header="vk_local.h"
    replace(header,"VkShaderModule gamma_fs;","VkShaderModule hdr_fs;\n\t\tVkShaderModule gamma_fs;")
    replace(header,"VkSurfaceFormatKHR\tpresent_format;","VkSurfaceFormatKHR\tpresent_format;\n\tint hdrOutput;\n\tfloat hdrPeak;")
    replace(header,"qboolean\tvk_select_surface_format(","extern cvar_t *r_stVulkanHDR, *r_stHDRPaperWhite, *r_stHDRPeak;\n"
            "VkSampleCountFlags ST_HdrSamples();\nvoid ST_HdrSwapchainMetadata(VkSwapchainKHR);\nbool ST_HdrMonitorMoved();\nqboolean\tvk_select_surface_format(")
    replace("tr_init.cpp","cvar_t\t*r_fbo;","cvar_t *r_stVulkanHDR, *r_stHDRPaperWhite, *r_stHDRPeak;\ncvar_t\t*r_fbo;")
    anchor="ri.Cvar_CheckRange(r_bloom, 0, 1, qtrue);"
    replace("tr_init.cpp",anchor,'''r_stVulkanHDR = ri.Cvar_Get("r_stVulkanHDR","1",CVAR_ARCHIVE|CVAR_LATCH,"Display HDR on compatible active outputs");
    r_stHDRPaperWhite = ri.Cvar_Get("r_stHDRPaperWhite","160",CVAR_ARCHIVE|CVAR_LATCH,"Reference white in nits");
    r_stHDRPeak = ri.Cvar_Get("r_stHDRPeak","0",CVAR_ARCHIVE|CVAR_LATCH,"Peak brightness in nits, 0 uses display information");
    ri.Cvar_CheckRange(r_stVulkanHDR,0,1,qtrue);
    ri.Cvar_CheckRange(r_stHDRPaperWhite,80,300,qtrue);
    ri.Cvar_CheckRange(r_stHDRPeak,0,10000,qtrue);
    ri.Cvar_Get("r_stHDROutput","SDR",CVAR_ROM,"Active Vulkan display signal");
    '''+anchor)
    inst="vk_instance.cpp"
    anchor="static qboolean vk_used_instance_extension("
    replace(inst,anchor,'#include "st_hdr_output.inc"\n\n'+anchor)
    anchor="    // allow all VK_*_surface extensions"
    replace(inst,anchor,"    if (!strcmp(ext,VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) return qtrue;\n"+anchor)
    anchor="    extension_count = 0;"
    replace(inst,anchor,anchor+"\n    stHdrColorSpaces=false;")
    anchor="ext = extension_properties[i].extensionName;\n\n\t\t// add the device extension"
    replace(inst,anchor,"ext = extension_properties[i].extensionName;\n"
            "\t\tif (!strcmp(ext,VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) {\n"
            "\t\t\textension_names[extension_count++]=ext; stHdrColorSpaces=true; continue;\n\t\t}\n\n\t\t// add the device extension")
    anchor="    free(candidates);"
    replace(inst,anchor,"    ST_ChooseHdrOutput(physical_device,candidates,format_count);\n"+anchor)
    anchor="vk.color_format\t\t= get_hdr_format(vk.base_format.format);"
    replace(inst,anchor,"if (vk.hdrOutput) vk.fboActive=qtrue;\n    vk.color_format = vk.hdrOutput ? VK_FORMAT_R16G16B16A16_SFLOAT : get_hdr_format(vk.base_format.format);")
    replace(inst,"vk.bloom_format\t\t= vk.base_format.format;","vk.bloom_format = vk.hdrOutput ? vk.color_format : vk.base_format.format;")
    replace(inst,"if (!vk.blitEnabled)\n        vk.capture_format", "if (!vk.blitEnabled && !vk.hdrOutput)\n        vk.capture_format")
    replace(inst,"const char *device_extension_list[9];","const char *device_extension_list[10];")
    anchor="qboolean toolingInfo = qfalse;"
    replace(inst,anchor,anchor+"\n\t\tstHdrMetadata=false;")
    anchor="else if (strcmp( ext, VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME )"
    replace(inst,anchor,"else if (!strcmp(ext,VK_EXT_HDR_METADATA_EXTENSION_NAME)) { stHdrMetadata=true; }\n\t\t\t"+anchor)
    anchor="device_extension_list[device_extension_count++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;"
    replace(inst,anchor,anchor+"\n\t\tif (stHdrMetadata) device_extension_list[device_extension_count++]=VK_EXT_HDR_METADATA_EXTENSION_NAME;")
    # Use per-format sample counts instead of treating the mask as a number.
    replace("vk_init.cpp","vkMaxSamples = MIN( props.limits.sampledImageColorSampleCounts, props.limits.sampledImageDepthSampleCounts);",
            "VkSampleCountFlags allowed=ST_HdrSamples() & props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;\n"
            "\tvkMaxSamples=VK_SAMPLE_COUNT_64_BIT;\n\twhile (vkMaxSamples>1 && !(allowed & vkMaxSamples)) vkMaxSamples>>=1;")
    replace("vk_init.cpp","VkSampleCountFlags mask = vkMaxSamples;","VkSampleCountFlags mask = allowed;")
    replace("vk_init.cpp","while ( vkSamples > mask )\n\t\t\tvkSamples >>= 1;","while (vkSamples>1 && !(vkSamples & mask)) vkSamples>>=1;\n\t\tvk.msaaActive=vkSamples>1 ? qtrue:qfalse;")
    anchor="vk.screenMapSamples = MIN(vkMaxSamples, VK_SAMPLE_COUNT_4_BIT);"
    replace("vk_init.cpp",anchor,anchor+"\n\twhile (vk.screenMapSamples>1 && !(vk.screenMapSamples & allowed)) vk.screenMapSamples>>=1;")
    replace("vk_frame.cpp","if (r_fbo->integer == 0) {","if (!vk.fboActive) {")
    anchor="if ( vk.frame_count++ ) // might happen during stereo rendering\n\t\treturn;"
    replace("vk_frame.cpp",anchor,anchor+'\n\tif (ST_HdrMonitorMoved()) vk_restart_swapchain("display changed");')
    replace("vk_attachments.cpp","if ( r_ext_supersample->integer ) {\n            // capture buffer",
            "if ( r_ext_supersample->integer || vk.hdrOutput ) {\n            // Keep screenshots and videos in SDR even while presenting HDR.")
    replace("vk_shaders.cpp",'#include "shaders/spirv/shader_data.c"','#include "shaders/spirv/shader_data.c"\n#include "st_hdr_shader.inc"')
    anchor="vk.shaders.gamma_fs = SHADER_MODULE(gamma_frag_spv);"
    replace("vk_shaders.cpp",anchor,anchor+"\n    vk.shaders.hdr_fs=SHADER_MODULE(st_hdr_frag);")
    anchor="qvkDestroyShaderModule(vk.device, vk.shaders.gamma_fs, NULL);"
    replace("vk_shaders.cpp",anchor,anchor+"\n    qvkDestroyShaderModule(vk.device,vk.shaders.hdr_fs,NULL);")
    pipe="vk_pipelines.cpp"
    replace(pipe,"fs_module = vk.shaders.gamma_fs;","fs_module = vk.hdrOutput ? vk.shaders.hdr_fs : vk.shaders.gamma_fs;")
    anchor="int depth_b;\n    } frag_spec_data;"
    replace(pipe,anchor,"int depth_b;\n        int hdrMode;\n        float paperWhite;\n        float peak;\n    } frag_spec_data;")
    replace(pipe,"frag_spec_entries[11]","frag_spec_entries[14]")
    anchor="frag_spec_data.dither = r_dither->integer;"
    replace(pipe,anchor,anchor+"\n    frag_spec_data.hdrMode=vk.hdrOutput;\n    frag_spec_data.paperWhite=r_stHDRPaperWhite->value;\n    frag_spec_data.peak=vk.hdrPeak;")
    replace(pipe,"vk_surface_format_color_depth( vk.present_format.format,","vk_surface_format_color_depth( program_index==VK_POSTFX_PIPELINE_CAPTURE ? vk.capture_format : vk.present_format.format,")
    anchor="INIT_SPEC_ENTRY_FRAG( 10,    depth_b )"
    replace(pipe,anchor,anchor+"\n    INIT_SPEC_ENTRY_FRAG( 11, hdrMode )\n    INIT_SPEC_ENTRY_FRAG( 12, paperWhite )\n    INIT_SPEC_ENTRY_FRAG( 13, peak )")
    replace(inst,"FORMAT_DEPTH(R16G16B16A16_UNORM,","FORMAT_DEPTH(R16G16B16A16_SFLOAT, 65535, 65535, 65535)\n\t\tFORMAT_DEPTH(R16G16B16A16_UNORM,")
    swap="vk_swapchain.cpp"
    anchor="VK_CHECK( qvkCreateSwapchainKHR( device, &desc, NULL, swapchain ) );"
    replace(swap,anchor,'''VkResult created=qvkCreateSwapchainKHR(device,&desc,NULL,swapchain);
    if (created!=VK_SUCCESS && vk.hdrOutput) {
        ri.Printf(PRINT_WARNING,"HDR swapchain unavailable (%d), retrying in SDR.\n",created);
        vk.hdrOutput=0;
        vk.present_format=vk.base_format;
        vk_setup_surface_formats(physical_device);
        ri.Cvar_Set("r_stHDROutput","SDR");
        desc.imageFormat=vk.present_format.format;
        desc.imageColorSpace=vk.present_format.colorSpace;
        created=qvkCreateSwapchainKHR(device,&desc,NULL,swapchain);
    }
    VK_CHECK(created);
    ST_HdrSwapchainMetadata(*swapchain);'''.replace('SDR.\n"', 'SDR.\\n"'))
