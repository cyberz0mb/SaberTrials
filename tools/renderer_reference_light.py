"""Stage local saber spill and preserve mapped lamp emission in optional daylight."""
import argparse
from pathlib import Path
import subprocess


BASE = Path(__file__).resolve().parents[1] / "development-source"
COMMON = BASE / "compatibility"
VULKAN = BASE / "vulkan"


def stage_reference_light(tree, backends=("rd-rend2", "rd-vulkan"), compiler=None):
    falloff = (COMMON / "st_saber_falloff.glsl").read_text().strip()
    for backend in backends:
        folder = Path(tree) / "codemp" / backend

        def edit(file, old, new):
            path = folder / file
            source = path.read_text()
            if new in source:
                return
            if source.count(old) != 1:
                raise ValueError(f"Unexpected {backend}/{file} around {old!r}")
            path.write_text(source.replace(old, new), newline="\n")

        def write(path, data):
            if not path.exists() or path.read_bytes() != data:
                path.write_bytes(data)

        include = "st_saber_spill.inc"
        write(folder / include, (COMMON / include).read_bytes())
        edit("tr_local.h", "typedef struct dlight_s {", "typedef struct dlight_s {\n    bool stSaberSpill;")
        edit("tr_scene.cpp", '#include "st_daylight_scene.inc"', '#include "st_daylight_scene.inc"\n#include "st_saber_spill.inc"')
        edit("tr_scene.cpp", "dl->additive = additive;", "dl->stSaberSpill = false;\n\tdl->additive = additive;")
        edit("tr_scene.cpp", "R_AddLocalWeather(fd);", "R_AddLocalWeather(fd);\n\tR_SoftenSaberLights(*fd);")

        # Remember an explicitly emissive, additive layer before either renderer
        # folds lightmaps and material stages together. Only static base UVs are
        # accepted on Vulkan, where the daylight receiver samples the same mask.
        fields = "bool stFixtureRadiant;\n    "
        if backend == "rd-vulkan":
            fields += "image_t *stEmissionImage;\n    "
        edit("tr_local.h", "qboolean\texplicitlyDefined;", fields + "qboolean\texplicitlyDefined;")
        edit("tr_local.h", "bool stFixtureRadiant;", "float stLampWatts;\n    bool stFixtureRadiant;")
        radiant = 'else if (!Q_stricmp(token, "surfacelight") || !Q_stricmp(token, "q3map_surfacelight"))'
        if backend == "rd-rend2":
            radiant = 'else if ( !Q_stricmp( token, "surfacelight" ) || !Q_stricmp( token, "q3map_surfacelight" ) )'
            anchor = radiant + "\n\t\t{\n\t\t\tSkipRestOfLine( text );"
            body = "shader.stFixtureRadiant = (shader.stLampWatts = atof(COM_ParseExt(text, qfalse))) > 0.f;"
            previous = "shader.stFixtureRadiant = atof(COM_ParseExt(text, qfalse)) > 0.f;"
            if previous in (folder / "tr_shader.cpp").read_text():
                edit("tr_shader.cpp", previous, body)
            else:
                edit("tr_shader.cpp", anchor, radiant + "\n\t\t{\n            " + body + "\n\t\t\tSkipRestOfLine( text );")
            edit("tr_local.h", "qboolean\t\tglow;", "bool stFixtureEmission;\n    qboolean\t\tglow;")
        else:
            anchor = "tr.sunSurfaceLight = atoi(token);"
            radiant_value = anchor + "\n            shader.stFixtureRadiant = tr.sunSurfaceLight > 0;"
            edit("tr_shader.cpp", anchor, radiant_value)
            edit("tr_shader.cpp", radiant_value, radiant_value + "\n            shader.stLampWatts = tr.sunSurfaceLight;")

        anchor = ("static shader_t *FinishShader( void ) {" if backend == "rd-rend2" else
                  "shader_t *FinishShader( void )\n{")
        select = """for (int i = 0; i < MAX_SHADER_STAGES && stages[i].active; ++i) {
        auto &stage = stages[i];
        const auto &layer = stage.bundle[0];
        const unsigned blend = stage.stateBits & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);
        if (blend != (GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE) || !(shader.stFixtureRadiant || stage.glow) ||
            !layer.image[0] || layer.isLightmap || layer.isVideoMap) continue;
        """
        if backend == "rd-rend2":
            select += "stage.stFixtureEmission = true;\n    }"
        else:
            select += """if (layer.numImageAnimations > 1 || layer.numTexMods || layer.isScreenMap ||
            (layer.tcGen != TCGEN_BAD && layer.tcGen != TCGEN_TEXTURE) ||
            (layer.rgbGen != CGEN_IDENTITY && layer.rgbGen != CGEN_IDENTITY_LIGHTING)) continue;
        shader.stEmissionImage = layer.image[0];
        break;
    }"""
        edit("tr_shader.cpp", anchor, anchor + "\n    " + select)

        if backend == "rd-rend2":
            anchor = "if ((backEnd.refdef.colorScale != 1.0f) && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL))"
            edit("tr_shade.cpp", anchor, """float stageColorScale = backEnd.refdef.colorScale;
            if (pStage->stFixtureEmission && backEnd.refdef.stDaylight.active &&
                backEnd.currentEntity == &tr.worldEntity && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL))
                stageColorScale /= .47f + .53f * backEnd.refdef.stDaylight.daylight;
            if ((stageColorScale != 1.f) && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL))""")
            for color in ("baseColor", "vertColor"):
                edit("tr_shade.cpp", f"VectorScale({color}, backEnd.refdef.colorScale, {color});",
                     f"VectorScale({color}, stageColorScale, {color});")
            edit("tr_backend.cpp", "lightData->radius = dlight->radius;",
                 "lightData->origin[3] = dlight->stSaberSpill ? 2.f : 1.f;\n\t\tlightData->radius = dlight->radius;")
            edit("glsl/lightall.glsl", "float CalcLightAttenuation(float normDist)",
                 falloff + "\n\nfloat CalcLightAttenuation(float normDist)")
            edit("glsl/lightall.glsl", "float attenuation = CalcLightAttenuation(light.radius * light.radius / sqrLightDist);",
                 "float attenuation = light.origin.w > 1.5\n"
                 "            ? ST_SaberFalloff(sqrLightDist / (light.radius * light.radius))\n"
                 "            : CalcLightAttenuation(light.radius * light.radius / sqrLightDist);")
            continue

        edit("tr_scene.cpp", "dl->additive = 0;", "dl->stSaberSpill = false;\n\tdl->additive = 0;")
        # Only world scenes reset each light's surface list. A scene without a world,
        # such as the head portrait, would otherwise draw a list left in the same
        # light slot by an earlier scene, whose entity numbers are not valid here.
        anchor = "parms.num_dlights = tr.refdef.num_dlights;"
        edit("tr_scene.cpp", anchor, anchor + "\n\tfor (unsigned int light = 0; light < parms.num_dlights; ++light)\n"
             "\t\tparms.dlights[light].head = parms.dlights[light].tail = NULL;")
        edit("vk_shade_geometry.cpp", "uniform->lightPos[3] = 0.0f;", "uniform->lightPos[3] = dl->stSaberSpill ? 1.f : 0.f;")
        shader = "shaders/glsl/light_frag.tmpl"
        edit(shader, "void main() {", falloff + "\n\nvoid main() {")
        anchor = "if (intensFactor <= 0.0)"
        edit(shader, anchor, "if (lightPos.w > 0.5)\n\t\tintensFactor = ST_SaberFalloff(1.0 - intensFactor);\n\t" + anchor)
        encoded = ""
        for suffix, defines in (("", []), ("_fog", ["-DUSE_FOG"])):
            name = "st_saber_spill" + suffix
            spv = VULKAN / (name + ".spv")
            if compiler:
                subprocess.run([compiler, "-V", "-S", "frag", *defines, "-o", str(spv), shader], cwd=folder, check=True)
            data = spv.read_bytes()
            if data[:4] != bytes.fromhex("03022307") or len(data) % 4:
                raise ValueError(f"Invalid shader {spv}")
            words = ",\n".join(",".join(map(str, data[i:i+24])) for i in range(0, len(data), 24))
            encoded += f"alignas(4) static const uint8_t {name}[]={{\n{words}\n}};\n"
            edit("vk_shaders.cpp", f"SHADER_MODULE(frag_light{suffix});", f"SHADER_MODULE({name});")
        name = "st_sun_emission_frag"
        if compiler:
            subprocess.run([compiler, "-V", "-S", "frag", "-DST_FIXTURE_EMISSION", "-o",
                            str(VULKAN / "st_sun_emission.spv"), str(VULKAN / "st_sun_receiver.frag")], check=True)
        data = (VULKAN / "st_sun_emission.spv").read_bytes()
        if data[:4] != bytes.fromhex("03022307") or len(data) % 4:
            raise ValueError("Invalid solar fixture shader")
        words = ",\n".join(",".join(map(str, data[i:i+24])) for i in range(0, len(data), 24))
        encoded += f"alignas(4) static const uint8_t {name}[]={{\n{words}\n}};\n"
        edit("vk_local.h", "uint32_t sun_receiver, sun_sky;", "uint32_t sun_emission;\n        uint32_t sun_receiver, sun_sky;")
        edit("vk_local.h", "VkShaderModule sun_fs;", "VkShaderModule sun_emission_fs;\n        VkShaderModule sun_fs;")
        anchor = "vk.shaders.sun_fs = SHADER_MODULE(st_sun_frag);"
        edit("vk_shaders.cpp", anchor, anchor + "\n    vk.shaders.sun_emission_fs = SHADER_MODULE(st_sun_emission_frag);")
        anchor = "qvkDestroyShaderModule(vk.device, vk.shaders.sun_fs, NULL);"
        edit("vk_shaders.cpp", anchor, anchor + "\n    qvkDestroyShaderModule(vk.device, vk.shaders.sun_emission_fs, NULL);")
        anchor = "case TYPE_MULTI_TEXTURE_ADD2:\n            vs_module = &vk.shaders.vert.gen[vbo][1][0][0][0];\n            fs_module = &vk.shaders.frag.gen[vbo][1][0][0];"
        edit("vk_pipelines.cpp", anchor, anchor.replace("fs_module = &", "fs_module = def->sun_receiver ? &vk.shaders.sun_emission_fs : &"))
        anchor = "vk.std_pipeline.sun_receiver=vk_find_pipeline_ext(0,&def,qfalse);"
        edit("vk_pipelines.cpp", anchor, anchor + "\n        def.shader_type=TYPE_MULTI_TEXTURE_MUL2;\n        vk.std_pipeline.sun_emission=vk_find_pipeline_ext(0,&def,qfalse);")
        write(folder / "st_saber_spill_shader.inc", encoded.encode())
        edit("vk_shaders.cpp", '#include "st_sun_shader.inc"', '#include "st_sun_shader.inc"\n#include "st_saber_spill_shader.inc"')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path)
    parser.add_argument("backends", nargs="+", choices=("rd-rend2", "rd-vulkan"))
    parser.add_argument("--compiler", type=Path, help="Recompile the checked-in Vulkan fragments with glslangValidator")
    args = parser.parse_args()
    stage_reference_light(args.tree, args.backends, args.compiler)
