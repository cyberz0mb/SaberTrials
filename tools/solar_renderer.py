"""Stage the private Solar shadow preview in independent, current Windows source trees."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
SOLAR = ROOT / "development-source/solar"
PROGRAMS = (
    ("st_sun_receiver.spv", "st_solar_world_frag", "st_sun_frag"),
    ("st_sun_emission.spv", "st_solar_emission_frag", "st_sun_emission_frag"),
)


def change(file, before, after):
    source = file.read_text()
    if after in source:
        return
    if source.count(before) != 1:
        raise ValueError(f"Unexpected source in {file.name}: {before[:65]}")
    file.write_text(source.replace(before, after), newline="\n")


def stage_engine(tree):
    from solar_setup import stage_engine as stage_setup
    shutil.copyfile(ROOT / "development-source/vulkan/cl_st_renderer.inc",
                    tree / "codemp/client/cl_st_renderer.inc")
    stage_setup(tree)


def stage_module(tree):
    from solar_skinning import stage_skinning
    renderer = tree / "codemp/rd-vulkan"
    # Model draw, GPU palettes and both shadow caster paths must share the live pose.
    actors = (renderer / "st_actor_caster.inc").read_text()
    ghoul2 = (renderer / "tr_ghoul2.cpp").read_text()
    if any(marker not in actors for marker in ("ST_VisualPose(",
            "ST_AddActorShadowMesh(", "R_AddFixtureActor(")) or ghoul2.count("ST_VisualPose(") < 2:
        raise ValueError("The staged renderer does not contain current Ghoul2 visual motion")
    shutil.copyfile(ROOT / "development-source/vulkan/st_solar_motion_trace.inc",
                    renderer / "st_solar_motion_trace.inc")
    bones = renderer / "tr_ghoul2.cpp"
    change(bones, '#include "st_actor_caster.inc"',
           '#include "st_solar_motion_trace.inc"\n#include "st_actor_caster.inc"')
    stage_skinning(renderer, ROOT)
    change(bones, "PAD(sizeof(mat3x4_t) * bc->mBones.size(), (VkDeviceSize)vk.uniform_alignment)",
           "PAD(sizeof(vkUniformBones_t), (VkDeviceSize)vk.uniform_alignment)")
    change(bones, "RB_AddModelRange(surface->vbo, surface->ibo, SF_MDX,",
           "ST_SolarTraceGpuMesh(surf->boneCache, surface->numIndexes);\n\t\t\tRB_AddModelRange(surface->vbo, surface->ibo, SF_MDX,")
    change(bones, "ST_DrawBone(bc,motion,(int)bone)", "ST_SolarDrawBone(1,bc,motion,(int)bone)")
    for index in ("0", "1", "k", "iNumWeights - 1"):
        lookup = f"bones,motion,piBoneReferences[G2_GetVertBoneIndex(v, {index})]"
        change(bones, f"ST_DrawBone({lookup})", f"ST_SolarDrawBone(2,{lookup})")
    change(renderer / "st_actor_caster.inc", "ST_DrawBone(draw.boneCache, pose,",
           "ST_SolarDrawBone((sunCaster ? 4u : 0u) | (fixtureCaster ? 8u : 0u), draw.boneCache, pose,")
    change(renderer / "tr_init.cpp", "R_STRegisterFixtureLighting();",
           "R_STRegisterFixtureLighting();\n    extern void ST_RegisterSolarMotionTrace();\n    ST_RegisterSolarMotionTrace();")
    change(renderer / "tr_init.cpp", "void RE_Shutdown( qboolean destroyWindow, qboolean restarting ) {",
           'void RE_Shutdown( qboolean destroyWindow, qboolean restarting ) {\n    ri.Cmd_RemoveCommand("solarMotionStats");')
    arrays = []
    for name, solar_symbol, original_symbol in PROGRAMS:
        data = (SOLAR / name).read_bytes()
        if data[:4] != bytes.fromhex("03022307") or len(data) < 20 or len(data) % 4:
            raise ValueError(f"Invalid SPIR-V module {name}")
        if data == (ROOT / "development-source/vulkan" / name).read_bytes():
            raise ValueError(f"Solar program matches the Vulkan program: {name}")
        rows = [",".join(map(str, data[i:i+24])) for i in range(0, len(data), 24)]
        arrays.append("alignas(4) static const uint8_t " + solar_symbol + "[] = {\n" +
                      ",\n".join(rows) + "\n};\n")
        change(renderer / "vk_shaders.cpp", f"SHADER_MODULE({original_symbol})", f"SHADER_MODULE({solar_symbol})")
        print(name, sha256(data).hexdigest())
    (renderer / "st_solar_shadow_programs.inc").write_text("".join(arrays), newline="\n")
    change(renderer / "vk_shaders.cpp", '#include "st_sun_shader.inc"',
           '#include "st_sun_shader.inc"\n#include "st_solar_shadow_programs.inc"')
    shutil.copyfile(ROOT / "development-source/vulkan/st_solar_capability.inc",
                    renderer / "st_solar_capability.inc")
    change(renderer / "tr_init.cpp", '#include "tr_st_vulkan_init.inc"',
           '#include "tr_st_vulkan_init.inc"\n#include "st_solar_capability.inc"')
    change(renderer / "tr_init.cpp", 'ri.Printf(PRINT_ALL, "----- R_Init -----\\n");',
           'ri.Printf(PRINT_ALL, "----- R_Init -----\\n");\n'
           '    ri.Printf(PRINT_ALL, "Solar shadow preview uses modified Sun JK code. Copyright (C) 2026 Sol-Vulpes, Bishop-R and the JKR contributors. GPL version 2; distributed WITHOUT ANY WARRANTY.\\n");')
    world = renderer / "st_sun_world.inc"
    change(world, "void FlushSunReceivers() {",
           "bool stSolarReceiverSeen[2];\nvoid FlushSunReceivers() {")
    change(world, "vk_draw_geometry(DEPTH_RANGE_NORMAL,qtrue);\n    tess.numVertexes=tess.numIndexes=0;",
           """vk_draw_geometry(DEPTH_RANGE_NORMAL,qtrue);
    const unsigned program = sunBatchEmission ? 1u : 0u;
    if (!stSolarReceiverSeen[program]) {
        stSolarReceiverSeen[program] = true;
        ri.Printf(PRINT_ALL, "Solar shadow preview: drew %s receiver\\n", program ? "emissive" : "world");
    }
    tess.numVertexes=tess.numIndexes=0;""")
    change(world, "void R_SunWorldLoaded() {",
           "void R_SunWorldLoaded() {\n    stSolarReceiverSeen[0] = stSolarReceiverSeen[1] = false;")
    # The project and output are separate from the normal renderer.
    cmake = renderer / "CMakeLists.txt"
    anchor = "add_library("
    exact = [line for line in cmake.read_text().splitlines() if line.lower().startswith(anchor)]
    if len(exact) != 1:
        raise ValueError("Unexpected Vulkan CMake target")
    if 'OUTPUT_NAME "rd-solar_' not in cmake.read_text():
        with cmake.open("a", newline="\n") as stream:
            stream.write('\nset_target_properties(${MPVulkanRenderer} PROPERTIES OUTPUT_NAME "rd-solar_${Architecture}")\n')


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("role", choices=("host", "module"))
    parser.add_argument("tree", type=Path)
    args = parser.parse_args()
    (stage_engine if args.role == "host" else stage_module)(args.tree.resolve())
