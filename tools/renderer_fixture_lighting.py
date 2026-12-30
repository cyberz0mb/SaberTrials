"""Stage material-based world lamps in the two enhanced renderer backends."""
import argparse
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "development-source" / "compatibility"


def stage_fixture_lighting(tree, backends=("rd-rend2", "rd-vulkan")):
    for backend in backends:
        folder = Path(tree) / "codemp" / backend
        rend2 = backend == "rd-rend2"

        def edit(file, old, new):
            path = folder / file
            content = path.read_text()
            if new in content:
                return
            if content.count(old) != 1:
                raise ValueError(f"Unexpected {backend}/{file} around {old!r}")
            path.write_text(content.replace(old, new), newline="\n")

        for name in ("st_fixture_lights.h","st_fixture_settings.inc","st_fixture_material.inc","st_fixture_world.inc"):
            data = (SOURCE / name).read_bytes()
            dest = folder / name
            if not dest.exists() or dest.read_bytes() != data:
                dest.write_bytes(data)
        define = "#define ST_FIXTURE_REND2\n" if rend2 else ""
        edit("tr_local.h", "void R_RegisterDaylight();", '#include "st_fixture_lights.h"\nvoid R_RegisterDaylight();')
        edit("tr_local.h", "float stLampWatts;", "image_t *stLampImage;\n    vec3_t stLampTint;\n    float stLampWatts;")
        edit("tr_init.cpp", "R_RegisterDaylight();", "R_RegisterDaylight();\n    R_STRegisterFixtureLighting();")
        edit("tr_init.cpp", '#include "tr_local.h"', '#include "tr_local.h"\n' + define + '#include "st_fixture_settings.inc"')
        edit("tr_shader.cpp", '#include "tr_local.h"', '#include "tr_local.h"\n#include <cmath>\n' + define + '#include "st_fixture_material.inc"')
        finish = "stage.stFixtureEmission = true;\n    }" if rend2 else "shader.stEmissionImage = layer.image[0];\n        break;\n    }"
        edit("tr_shader.cpp", finish, finish + "\n    ST_FindFixtureMaterial(shader, stages);")
        edit("tr_bsp.cpp", '#include "../rd-common/st_bsp_read.h"', '#include "../rd-common/st_bsp_read.h"\n#include "st_fixture_world.inc"')
        if rend2:
            marker = "// create static VBOS from the world"
            edit("tr_bsp.cpp", marker, "if (!bspIndex) ST_BuildMapFixtures(*worldData, *header, fileBase);\n\t" + marker)
        else:
            marker = "tr.world = &worldData;"
            call = "ST_BuildMapFixtures(worldData, *header, fileBase);"
            if call not in (folder / "tr_bsp.cpp").read_text():
                edit("tr_bsp.cpp", marker, marker + "\n        " + call)
        if rend2:
            anchor = "sceneBlock.daylightShadow = refdef->stDaylight.active ? refdef->stDaylight.shadow : -1.f;"
            edit("tr_backend.cpp", anchor, anchor + "\n    sceneBlock.pad0 = R_STShadowSoftness();")
            anchor = "float u_STDaylightShadow;"
            edit("glsl/lightall.glsl", anchor, anchor + "\n    float u_STShadowSoftness;")
            # Skip skinned actors only for directional sun cascades. Point-light
            # depth maps and the player's chosen ground shadow are independent.
            anchor = "trRefEntity_t *ent = refdef->entities + i;\n\t\tR_AddEntitySurface(refdef, ent, i);"
            edit("tr_main.cpp", anchor, anchor.replace("R_AddEntitySurface", "if ((tr.viewParms.flags & VPF_SHADOWCASCADES) && ent->e.ghoul2 && !R_STActorSunShadows()) continue;\n\t\tR_AddEntitySurface"))
        else:
            edit("st_sun_world.inc", "const float light[12]=", "const float light[16]=")
            end = "actorFit[2],actorFit[3]};"
            edit("st_sun_world.inc", end, "actorFit[2],actorFit[3],R_STShadowSoftness(),SunRadius,R_STWorldSunShadows() ? 1.f : 0.f,0.f};")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path)
    parser.add_argument("backends", nargs="+", choices=("rd-vulkan", "rd-rend2"))
    args = parser.parse_args()
    stage_fixture_lighting(args.tree, args.backends)

