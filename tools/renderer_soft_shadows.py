"""Stage the native daylight shadow filters and animated Vulkan sun casters."""
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "development-source"


def stage_soft_shadows(tree, backends=("rd-rend2", "rd-vulkan")):
    for backend in backends:
        root = Path(tree) / "codemp" / backend

        def copy(source):
            output = root / source.name
            data = source.read_bytes()
            if not output.exists() or output.read_bytes() != data:
                output.write_bytes(data)

        def edit(filename, old, new):
            path = root / filename
            text = path.read_text()
            if new in text:
                return
            if text.count(old) != 1:
                raise ValueError(f"Unexpected {backend}/{filename} at {old!r}")
            path.write_text(text.replace(old, new), newline="\n")

        copy(SOURCE / "compatibility/st_shadow_footprint.inc")
        anchor = "void DrawContactShadows(const refdef_t &view,"
        edit("st_daylight_scene.inc", anchor, '#include "st_shadow_footprint.inc"\n' + anchor)
        anchor = "WeatherQuad(material,center,across,along,18,17,21,(byte)(190.f*sun.shadow*sun.daylight));"
        edit("st_daylight_scene.inc", anchor,
             "const float heightFade = Com_Clamp(0.f, 1.f, 1.f - Q_max(0.f, e.origin[2] - ground[2] - 24.f * scale) / 100.f);\n"
             "        DrawShadowFootprint(material, center, across, along, normal, (byte)(178.f * sun.shadow * sun.daylight * heightFade), sample);")
        if backend == "rd-rend2":
            lighting = "glsl/lightall.glsl"
            anchor = "float sunShadow(in vec3 viewOrigin,"
            snippet = (SOURCE / "compatibility/st_soft_cascade.glsl").read_text().rstrip()
            path = root / lighting
            current = path.read_text()
            start = current.find("// Native Rend2 comparison textures")
            if start >= 0:
                end = current.index(anchor, start)
                result = current[:start] + snippet + "\n\n" + current[end:]
                if result != current:
                    path.write_text(result, newline="\n")
            else:
                edit(lighting, anchor, snippet + "\n\n" + anchor)
            anchor = "vec4 biasPos = vec4(viewOrigin - viewDir + biasOffset, 1.0);"
            edit(lighting, anchor, "#if defined(USE_SHADOW_FILTER)\n"
                 "    if (u_STDaylightShadow >= 0.0) return ST_SoftSun(viewOrigin - viewDir, viewDir);\n"
                 "#endif\n\t" + anchor)
            anchor = "shadowValue = visibility * max(NPL,0.0);"
            if "shadowValue = mix(1.0, visibility, max(NPL,0.0));" not in (root / lighting).read_text():
                edit(lighting, anchor, """#if defined(SHADOWMAP_MODULATE)
        shadowValue = mix(1.0, visibility, max(NPL,0.0));
      #else
        """ + anchor + """
      #endif""")
            # The old static locals remember cascade zero's size even after changing
            # field of view. Use the selected cascade's current size for local daylight.
            anchor = "tr.viewParms.world.modelViewMatrix[12] = floorf("
            edit("tr_main.cpp", anchor, """if (refdef->stDaylight.active) {
                    worldUnitsPerTexel = 2.f * lightviewBounds[1][0] / (float)tr.sunShadowFbo[level]->width;
                    invWorldUnitsPerTexel = 1.f / worldUnitsPerTexel;
                }
                """ + anchor)
            # Do not write the static authored values when using fixed/cycle.
            for name in ("worldUnitsPerTexel", "invWorldUnitsPerTexel"):
                line = "static float " + name + " = "
                original = (root / "tr_main.cpp").read_text()
                if "static const float legacy_" + name not in original:
                    start = original.index(line)
                    end = original.index(";", start) + 1
                    definition = original[start:end]
                    edit("tr_main.cpp", definition, definition.replace(line, "static const float legacy_" + name + " = ")
                         + "\n                float " + name + " = legacy_" + name + ";")
            continue

        for name in ("st_actor_sun.inc", "st_actor_caster.inc"):
            copy(SOURCE / "vulkan" / name)
        scene_anchor = "if (sample || !r_sunlightMode->integer || !r_depthPrepass->integer)\n#endif"
        edit("st_daylight_scene.inc", scene_anchor, scene_anchor.replace("#endif", "#else\n    if (sample)\n#endif"))
        anchor = "void R_SunImagesReset();"
        edit("tr_local.h", anchor, anchor + """
bool ST_ActorShadowRoom(int vertices);
void ST_AddActorShadowMesh(const float *positions, int vertices, const int *indices, int triangles);""")
        anchor = '#include "tr_cache.h"'
        edit("tr_ghoul2.cpp", anchor, anchor + "\n#include <array>")
        anchor = "void RenderSurfaces(CRenderSurface &RS) //also"
        g2_source = (root / "tr_ghoul2.cpp").read_text()
        declaration = "static bool ST_SubmitActorShadow(const CRenderSurface &, const shader_t *);"
        old_declaration = declaration.replace("static bool", "static void")
        if old_declaration in g2_source:
            edit("tr_ghoul2.cpp", old_declaration, declaration)
        elif declaration not in g2_source:
            edit("tr_ghoul2.cpp", anchor, declaration + "\n\n" + anchor)
        anchor = "// don't add third_person objects if not viewing through a portal\n\t\tif ( !RS.personalModel )"
        call = "ST_SubmitActorShadow(RS, shader);"
        submit = "const bool castsSunShadow = " + call
        if call in g2_source:
            edit("tr_ghoul2.cpp", call, submit)
        else:
            edit("tr_ghoul2.cpp", anchor, submit + "\n\t\t" + anchor)
        anchor = '#include "../rd-common/st_motion_render.inc"'
        edit("tr_ghoul2.cpp", anchor, anchor + '\n#include "st_actor_caster.inc"')
        if "{VK_SHADER_STAGE_FRAGMENT_BIT,64,64}" not in (root / "vk_pipelines.cpp").read_text():
            edit("vk_pipelines.cpp", "{VK_SHADER_STAGE_FRAGMENT_BIT,64,32}", "{VK_SHADER_STAGE_FRAGMENT_BIT,64,48}")
        world = "st_sun_world.inc"
        anchor = "void FlushSunReceivers() {"
        edit(world, anchor, '}\n#include "st_actor_sun.inc"\nnamespace {\n' + anchor)
        anchor = "vk_update_mvp(nullptr); vk_bind(sunDepthImage);"
        edit(world, anchor, """vk_update_mvp(nullptr);
    vk_select_texture(1); vk_bind(actorSunImage ? actorSunImage : sunDepthImage);
    vk_select_texture(0); vk_bind(sunDepthImage);""")
        edit(world, "const float light[8]=", "const float light[12]=")
        anchor = "sun.direct[2],sun.daylight};"
        edit(world, anchor, "sun.direct[2],sun.daylight,actorFit[0],actorFit[1],actorFit[2],actorFit[3]};")
        anchor = "sunDepthImage=nullptr; sunAtlasReady=false;"
        edit(world, anchor, anchor + " actorSunImage=nullptr; actorFit[2]=0.f; ClearActorGeometry();")
        anchor = "requestedSun=sun; VectorCopy(eye,requestedEye); sunRequested=sun.active;"
        edit(world, anchor, "ClearActorGeometry();\n    " + anchor)
        anchor = "UpdateSunAtlas(requestedSun,requestedEye);"
        edit(world, anchor, anchor + "\n    UpdateActorSun();")
        # Fresh preparations already embed this shader. Replace only its named array
        # for an incremental build, leaving the other program in this include intact.
        fragment = (SOURCE / "vulkan/st_sun_receiver.spv").read_bytes()
        if fragment[:4] != bytes.fromhex("03022307") or len(fragment) % 4:
            raise ValueError("Invalid solar receiver fragment shader")
        data = ",\n".join(",".join(map(str, fragment[i:i + 24])) for i in range(0, len(fragment), 24))
        embedded = root / "st_sun_shader.inc"
        text = embedded.read_text()
        start = text.index("alignas(4) static const uint8_t st_sun_frag[]={")
        end = text.index("\n};", start) + 3
        result = text[:start] + "alignas(4) static const uint8_t st_sun_frag[]={\n" + data + "\n};" + text[end:]
        if result != text:
            embedded.write_text(result, newline="\n")
