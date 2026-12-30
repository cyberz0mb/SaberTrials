"""Stage renderer-local sun, directional shadows and airborne dust on the current weather sources."""
from pathlib import Path


BASE = Path(__file__).resolve().parents[1] / "development-source"


def stage_daylight(tree, backends=("rd-rend2", "rd-vulkan")):
    def copy_to(directory, source):
        output = directory / source.name
        data = source.read_bytes()
        if not output.exists() or output.read_bytes() != data:
            output.write_bytes(data)

    for backend in backends:
        folder = Path(tree) / "codemp" / backend
        rend2 = backend == "rd-rend2"

        def edit(file, old, new):
            path = folder / file
            source = path.read_text()
            if new in source:
                return
            if source.count(old) != 1:
                raise ValueError(f"Unexpected {backend}/{file} near {old!r}")
            path.write_text(source.replace(old, new), newline="\n")

        for name in ("st_daylight.h", "st_daylight_scene.inc", "st_daylight_sky.h", "st_weather_masks.h"):
            copy_to(folder, BASE / "compatibility" / name)
        header = (folder / "tr_local.h").read_text()
        if '#include "st_daylight.h"' not in header:
            edit("tr_local.h", "// trRefdef_t holds", '#include "st_daylight.h"\n// trRefdef_t holds')
        if "STDaylight stDaylight;" not in header:
            edit("tr_local.h", "floatTime;\t", "floatTime; STDaylight stDaylight;\t")
        edit("tr_local.h", "*sunShader;", "*sunShader, *stSunDisc;")
        edit("tr_local.h", "typedef struct image_s {", "typedef struct image_s {\n    struct image_s *stDaylightFace;")
        image_file = "tr_image.cpp" if rend2 else "vk_image.cpp"
        edit(image_file, '#include "st_weather_masks.h"', '#include "st_weather_masks.h"\n#include "st_daylight_sky.h"')
        if rend2:
            edit(image_file, "result = tr.imagesFreeList;", "result = tr.imagesFreeList;\n    result->stDaylightFace = nullptr;")
        image_args = "type, loadFlags, internalFormat" if rend2 else "flags"
        create = "image = R_CreateImage( name, pic, width, height, type, loadFlags, internalFormat);" if rend2 else "image = R_CreateImage(name, pic, width, height, flags);"
        edit(image_file, create,
             f'image_t *daylightFace = ST_CreateDaylightSky(name, pic, width, height, [&](byte *pixels) {{\n'
             f'        return R_CreateImage("*stDaylightDesertSky", pixels, width, height, {image_args});\n'
             f'    }});\n    {create}\n    image->stDaylightFace = daylightFace;')
        signature = "struct image_s" if rend2 else "image_t"
        side = f"static void DrawSkySide( {signature} *image, const int mins[2], const int maxs[2] )\n{{"
        edit("tr_sky.cpp", side, side + "\n    if (backEnd.refdef.stDaylight.active && image->stDaylightFace) image = image->stDaylightFace;")
        edit("tr_local.h", "void R_RegisterLocalWeather();", """void R_RegisterDaylight();
const char *R_DaylightShader(const char *name);
void R_DaylightEntity(const trRefdef_t *scene,const vec3_t point,vec3_t ambient,vec3_t direct,vec3_t direction);
void R_RegisterLocalWeather();""")
        edit("tr_scene.cpp",'#include "tr_local_weather.inc"','#include "tr_local_weather.inc"\n#include "st_daylight_scene.inc"')
        edit("tr_scene.cpp","R_AddLocalWeather(fd);","R_AddDaylight(*fd);\n\tR_AddLocalWeather(fd);")
        edit("tr_init.cpp","R_RegisterLocalWeather();","R_RegisterLocalWeather();\n\tR_RegisterDaylight();")
        shader_hook = "const char *builtin = R_LocalWeatherShader(shadername);\n        if (builtin) return builtin;\n    }"
        edit("tr_shader.cpp",shader_hook,shader_hook+"""
    if (!Q_stricmpn(shadername,"st/weather/",11)) {
        const char *daylight=R_DaylightShader(shadername);
        if (daylight) return daylight;
    }""")
        light = ("d = VectorLength( ent->directedLight );" if rend2 else "d = VectorLength(ent->directedLight);")
        daylight = "R_DaylightEntity(refdef,lightOrigin,ent->ambientLight,ent->directedLight,ent->lightDir);"
        if daylight not in (folder / "tr_light.cpp").read_text():
            edit("tr_light.cpp", light, daylight + "\n\t" + light)
        sun = "void RB_DrawSun( float scale, shader_t *shader ) {"
        edit("tr_sky.cpp",sun,sun+"""
    const auto &localSun=backEnd.refdef.stDaylight;
    if (localSun.active && localSun.daylight<=0.f) return;
    const float *direction=localSun.active ? localSun.direction : tr.sunDirection;""")
        for fragment in ("dist, tr.sunDirection, origin", "tr.sunDirection, dist, origin",
                         "vec1, tr.sunDirection", "tr.sunDirection, vec1, vec2"):
            if fragment in (folder / "tr_sky.cpp").read_text():
                edit("tr_sky.cpp",fragment,fragment.replace("tr.sunDirection","direction"))
        sun_if = "if (r_drawSun->integer)" if rend2 else "if ( r_drawSun->integer )"
        edit("tr_backend.cpp",sun_if,"if (r_drawSun->integer || backEnd.refdef.stDaylight.active)")
        sun_call = "RB_DrawSun(0.1, tr.sunShader);" if rend2 else "RB_DrawSun( 0.1f, tr.sunShader );"
        edit("tr_backend.cpp",sun_call,"RB_DrawSun(0.1f, backEnd.refdef.stDaylight.active ? tr.stSunDisc : tr.sunShader);")

        if rend2:
            edit("tr_main.cpp","(r_forceSun->integer || tr.sunShadows)",
                 "(refdef->stDaylight.active ? (refdef->stDaylight.daylight > 0.f && refdef->stDaylight.shadow > 0.f) : (r_forceSun->integer || tr.sunShadows))")
            anchor="VectorCopy4(refdef->sunDir, sceneBlock.primaryLightOrigin);"
            edit("tr_backend.cpp",anchor,anchor+"\n    sceneBlock.daylightShadow = refdef->stDaylight.active ? refdef->stDaylight.shadow : -1.f;")
            anchor="float frameTime;\n\tfloat pad0[2];"
            edit("tr_local.h",anchor,"float frameTime;\n    float daylightShadow;\n    float pad0;")
            edit("glsl/lightall.glsl","float u_deltaTime;","float u_deltaTime;\n    float u_STDaylightShadow;")
            line="float shadowValue = sunShadow(u_ViewOrigin, viewDir, normalBias) * NPL;"
            if "float visibility = sunShadow(u_ViewOrigin, viewDir, normalBias);" not in (folder / "glsl/lightall.glsl").read_text():
                edit("glsl/lightall.glsl",line,"""float visibility = sunShadow(u_ViewOrigin, viewDir, normalBias);
    float shadowValue = visibility * NPL;
    if (u_STDaylightShadow >= 0.0) {
      #if defined(USE_PRIMARY_LIGHT)
        visibility = mix(1.0, visibility, u_STDaylightShadow);
      #endif
        shadowValue = visibility * max(NPL,0.0);
    }""")
            edit("tr_sky.cpp","UNIFORM_BASECOLOR, colorScale, colorScale, colorScale, 1.0f);",
                 """UNIFORM_BASECOLOR, colorScale*(backEnd.refdef.stDaylight.active ? backEnd.refdef.stDaylight.sky[0] : 1.f),
        colorScale*(backEnd.refdef.stDaylight.active ? backEnd.refdef.stDaylight.sky[1] : 1.f),
        colorScale*(backEnd.refdef.stDaylight.active ? backEnd.refdef.stDaylight.sky[2] : 1.f), 1.0f);""")
            continue

        copy_to(folder, BASE / "vulkan/st_sun_world.inc")
        copy_to(folder, BASE / "vulkan/st_sun_cutout.inc")
        encoded = ""
        for shader, array in (("st_sun_receiver", "st_sun_frag"), ("st_daylight_bloom", "st_daylight_bloom_frag")):
            spv = (BASE / f"vulkan/{shader}.spv").read_bytes()
            if spv[:4] != bytes.fromhex("03022307") or len(spv)%4:
                raise ValueError(f"Invalid fragment shader {shader}")
            data = ",\n".join(",".join(map(str,spv[i:i+24])) for i in range(0,len(spv),24))
            encoded += "alignas(4) static const uint8_t " + array + "[]={\n" + data + "\n};\n"
        output = folder / "st_sun_shader.inc"
        if not output.exists() or output.read_text()!=encoded:
            output.write_text(encoded, newline="\n")
        if "void R_SunWorldLoaded();" not in (folder/"tr_local.h").read_text():
            if "void R_SunWorldLoaded();" not in (folder/"tr_local.h").read_text():
                edit("tr_local.h","void R_RegisterDaylight();","void R_SunWorldLoaded();\nvoid R_SunImagesReset();\nvoid R_RegisterDaylight();")
        if "void RB_PrepareSunAtlas();" not in (folder/"tr_local.h").read_text():
            edit("tr_local.h","void R_SunImagesReset();","void R_SunImagesReset();\nvoid R_RequestSunAtlas(const STDaylight &,const vec3_t);\nvoid RB_PrepareSunAtlas();")
        import runpy
        runpy.run_path(str(BASE / "vulkan/overlay.py"))["stage_frame_uploads"](tree)
        frame = folder / "vk_frame.cpp"
        frame_text = frame.read_text()
        # Earlier stages could insert another sun preparation after fixture work.
        duplicate = "RB_PrepareSunAtlas();\n    RB_PrepareFixtures();\nRB_PrepareSunAtlas();"
        if duplicate in frame_text:
            edit("vk_frame.cpp", duplicate, "    RB_PrepareSunAtlas();\n    RB_PrepareFixtures();\n")
        elif "RB_PrepareSunAtlas();" not in frame_text:
            anchor = "\tvk.cmd = &vk.tess[ vk.cmd_index ];"
            begin = frame_text.index("void vk_begin_frame( void )")
            location = frame_text.index(anchor, begin)
            frame.write_text(frame_text[:location] + "    RB_PrepareSunAtlas();\n" + frame_text[location:], newline="\n")
        edit("vk_local.h","VkShaderModule color_fs;","VkShaderModule sun_fs;\n\t\tVkShaderModule color_fs;")
        edit("vk_local.h","uint32_t skybox_pipeline;","uint32_t sun_receiver, sun_sky;\n\t\tuint32_t skybox_pipeline;")
        edit("vk_local.h","shadow_phase;","shadow_phase;\n    qboolean sun_receiver;")
        edit("tr_bsp.cpp","R_LocalWeatherMapLoaded();","R_LocalWeatherMapLoaded();\n\t\tR_SunWorldLoaded();")
        edit("vk_image.cpp","void R_InitImages( void )\n{","void R_InitImages( void )\n{\n    R_SunImagesReset();")
        # Other local fragment modules may sit next to this one in a staged tree.
        shader_source = (folder / "vk_shaders.cpp").read_text()
        if '#include "st_sun_shader.inc"' not in shader_source:
            edit("vk_shaders.cpp",'#include "shaders/spirv/shader_data.c"','#include "st_sun_shader.inc"\n#include "shaders/spirv/shader_data.c"')
        edit("vk_shaders.cpp","vk.shaders.color_fs = SHADER_MODULE(color_frag_spv);",
             "vk.shaders.color_fs = SHADER_MODULE(color_frag_spv);\n    vk.shaders.sun_fs = SHADER_MODULE(st_sun_frag);")
        if "qvkDestroyShaderModule(vk.device, vk.shaders.sun_fs, NULL);" not in shader_source:
            edit("vk_shaders.cpp","qvkDestroyShaderModule(vk.device, vk.shaders.color_fs, NULL);",
                 "qvkDestroyShaderModule(vk.device, vk.shaders.sun_fs, NULL);\n    qvkDestroyShaderModule(vk.device, vk.shaders.color_fs, NULL);")
        edit("vk_local.h", "VkPipeline bloom_extract_pipeline;", "VkPipeline bloom_extract_pipeline, daylight_bloom_pipeline;")
        edit("vk_local.h", "VkShaderModule bloom_fs;", "VkShaderModule bloom_fs, daylight_bloom_fs;")
        edit("tr_local.h", "qboolean doneBloom;", "qboolean doneBloom;\n    bool daylightBloom;")
        edit("tr_backend.cpp", '#include "tr_local.h"', '#include "tr_local.h"\n#include "st_setup_preview_scene.h"')
        edit("tr_backend.cpp", "backEnd.doneBloom = qfalse;", "backEnd.doneBloom = qfalse;\n    backEnd.daylightBloom = false;")
        anchor = "backEnd.refdef = cmd->refdef;"
        edit("tr_backend.cpp", anchor, anchor + """
    if (backEnd.refdef.stDaylight.active && vk.renderPassIndex == RENDER_PASS_MAIN &&
        !(backEnd.refdef.rdflags & (RDF_SKYBOXPORTAL | RDF_AUTOMAP | RDF_HYPERSPACE)) &&
        (!(backEnd.refdef.rdflags & RDF_NOWORLDMODEL) || (backEnd.refdef.rdflags & RDF_ST_SETUP_PREVIEW)))
        backEnd.daylightBloom = true;""")
        anchor = "vk.shaders.bloom_fs = SHADER_MODULE(bloom_frag_spv);"
        edit("vk_shaders.cpp", anchor, anchor + "\n    vk.shaders.daylight_bloom_fs = SHADER_MODULE(st_daylight_bloom_frag);")
        anchor = "qvkDestroyShaderModule(vk.device, vk.shaders.bloom_fs, NULL);"
        edit("vk_shaders.cpp", anchor, anchor + "\n    qvkDestroyShaderModule(vk.device, vk.shaders.daylight_bloom_fs, NULL);")
        edit("vk_pipelines.cpp", "#define VK_POSTFX_PIPELINE_GAMMA", "#define VK_POSTFX_DAYLIGHT_BLOOM 5\n#define VK_POSTFX_PIPELINE_GAMMA")
        anchor = """case VK_POSTFX_PIPELINE_BLOOM_EXTRACT:
            pipeline            = &vk.bloom_extract_pipeline;
            fs_module           = vk.shaders.bloom_fs;"""
        edit("vk_pipelines.cpp", anchor, """case VK_POSTFX_DAYLIGHT_BLOOM:
        case VK_POSTFX_PIPELINE_BLOOM_EXTRACT:
            pipeline            = program_index == VK_POSTFX_DAYLIGHT_BLOOM ? &vk.daylight_bloom_pipeline : &vk.bloom_extract_pipeline;
            fs_module           = program_index == VK_POSTFX_DAYLIGHT_BLOOM ? vk.shaders.daylight_bloom_fs : vk.shaders.bloom_fs;""")
        anchor = "vk_create_post_process_pipeline( VK_POSTFX_PIPELINE_BLOOM_EXTRACT, width, height );"
        edit("vk_pipelines.cpp", anchor, anchor + "\n    vk_create_post_process_pipeline( VK_POSTFX_DAYLIGHT_BLOOM, width, height );")
        anchor = "vk_destroy_pipeline( &vk.bloom_extract_pipeline );"
        edit("vk_pipelines.cpp", anchor, anchor + "\n    vk_destroy_pipeline( &vk.daylight_bloom_pipeline );")
        edit("vk_bloom.cpp", "VK_PIPELINE_BIND_POINT_GRAPHICS, vk.bloom_extract_pipeline );",
             "VK_PIPELINE_BIND_POINT_GRAPHICS, backEnd.daylightBloom ? vk.daylight_bloom_pipeline : vk.bloom_extract_pipeline );")
        if "const VkPushConstantRange sunRanges[2]" not in (folder / "vk_pipelines.cpp").read_text():
            edit("vk_pipelines.cpp","VK_CHECK(qvkCreatePipelineLayout(vk.device, &desc, NULL, &vk.pipeline_layout));",
                 """const VkPushConstantRange sunRanges[2]={push_range,{VK_SHADER_STAGE_FRAGMENT_BIT,64,64}};
    desc.pushConstantRangeCount=2; desc.pPushConstantRanges=sunRanges;
    VK_CHECK(qvkCreatePipelineLayout(vk.device, &desc, NULL, &vk.pipeline_layout));""")
        anchor="desc.pushConstantRangeCount = 1;\n    desc.pPushConstantRanges = &push_range;\n\n    VK_CHECK( qvkCreatePipelineLayout( vk.device, &desc, NULL, &vk.pipeline_layout_storage ) );"
        edit("vk_pipelines.cpp",anchor,"desc.pushConstantRangeCount = 2;\n    desc.pPushConstantRanges = sunRanges;\n\n    VK_CHECK( qvkCreatePipelineLayout( vk.device, &desc, NULL, &vk.pipeline_layout_storage ) );")
        edit("vk_pipelines.cpp","case TYPE_SINGLE_TEXTURE:\n            vs_module = &vk.shaders.vert.gen[vbo][0][0][0][0];\n            fs_module = &vk.shaders.frag.gen[vbo][0][0][0];",
             "case TYPE_SINGLE_TEXTURE:\n            vs_module = &vk.shaders.vert.gen[vbo][0][0][0][0];\n            fs_module = def->sun_receiver ? &vk.shaders.sun_fs : &vk.shaders.frag.gen[vbo][0][0][0];")
        anchor = "vk.std_pipeline.skybox_pipeline = vk_find_pipeline_ext(0, &def, qtrue);"
        edit("vk_pipelines.cpp",anchor,anchor+"""
        def.shader_type=TYPE_SINGLE_TEXTURE;
        vk.std_pipeline.sun_sky=vk_find_pipeline_ext(0,&def,qfalse);
        def.face_culling=CT_TWO_SIDED;
        def.sun_receiver=qtrue;
        def.state_bits=GLS_DEPTHFUNC_EQUAL|GLS_SRCBLEND_DST_COLOR|GLS_DSTBLEND_SRC_COLOR;
        vk.std_pipeline.sun_receiver=vk_find_pipeline_ext(0,&def,qfalse);""")
        edit("tr_backend.cpp","void RB_RenderDrawSurfList( drawSurf_t *drawSurfs, int numDrawSurfs ) {",
             '#include "st_sun_world.inc"\nvoid RB_RenderDrawSurfList( drawSurf_t *drawSurfs, int numDrawSurfs ) {\n\tbool sunPending=backEnd.refdef.stDaylight.active;')
        anchor="#define INSERT_POINT SS_FOG"
        edit("tr_backend.cpp",anchor,anchor+"""
            if (sunPending && shader->sort>SS_OPAQUE) {
                DrawSunWorld(drawSurfs,i);
                sunPending=false;
                oldEntityNum=-1;
            }""")
        end="\n#ifdef USE_VANILLA_SHADOWFINISH\n\tif (!didShadowPass)"
        edit("tr_backend.cpp",end,"\n    if (sunPending) DrawSunWorld(drawSurfs,numDrawSurfs);\n"+end)
        edit("tr_sky.cpp","vk_bind_pipeline(vk.std_pipeline.skybox_pipeline);", """const auto &day=backEnd.refdef.stDaylight;
        if(day.active) {
            for(int k=0;k<tess.numVertexes;++k) {
                for(int c=0;c<3;++c)
                    tess.svars.colors[0][k][c]=(byte)Com_Clamp(0.f,255.f,tr.identityLightByte*day.sky[c]);
                tess.svars.colors[0][k][3]=255;
            }
        }
        vk_bind_pipeline(day.active ? vk.std_pipeline.sun_sky : vk.std_pipeline.skybox_pipeline);""")
        edit("tr_sky.cpp","vk_bind_geometry(TESS_XYZ | TESS_ST0);","vk_bind_geometry(TESS_XYZ | TESS_ST0 | (day.active ? TESS_RGBA0 : 0));")

    from renderer_reference_light import stage_reference_light
    from renderer_soft_shadows import stage_soft_shadows
    stage_reference_light(tree, backends)
    stage_soft_shadows(tree, backends)
    from renderer_fixture_lighting import stage_fixture_lighting
    from renderer_fixture_rend2 import stage_fixture_rend2
    from renderer_fixture_vulkan import stage_fixture_vulkan
    stage_fixture_lighting(tree, backends)
    if "rd-rend2" in backends:
        stage_fixture_rend2(tree)
    if "rd-vulkan" in backends:
        stage_fixture_vulkan(tree)


if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree",type=Path)
    parser.add_argument("backends",nargs="*",choices=("rd-rend2","rd-vulkan"))
    args=parser.parse_args()
    stage_daylight(args.tree,args.backends or ("rd-rend2","rd-vulkan"))
