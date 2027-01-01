"""Stage Vulkan fixture lighting on the existing daylight and character renderer."""
import argparse
from pathlib import Path
import runpy
import subprocess


SOURCE = Path(__file__).resolve().parents[1] / "development-source" / "vulkan"
DEFAULT_TREE = SOURCE.parents[1] / "dist/vk-world/character-world-build/engine"
PROGRAMS = (
    ("st_fixture_world_vert", "vert", ()),
    ("st_fixture_model_vert", "vert", ("ST_MODEL",)),
    ("st_fixture_skinned_vert", "vert", ("ST_MODEL", "USE_VBO_GHOUL2")),
    ("st_fixture_light_frag", "frag", ()),
)


def stage_fixture_programs(folder,compiler=None):
    embedded = []
    for name, stage, defines in PROGRAMS:
        path = SOURCE / (name + ".spv")
        if compiler:
            subprocess.run([str(compiler), "-V", "-S", stage, "-I" + str((folder / "shaders/glsl").resolve()),
                            *("-D" + flag for flag in defines), "-o", str(path),
                            str(SOURCE / ("st_fixture_receiver." + stage))], check=True)
        shader = path.read_bytes()
        if len(shader) % 4 or shader[:4] != bytes.fromhex("03022307"):
            raise ValueError(f"Invalid shader bytecode {path}")
        groups = ",\n".join(",".join(map(str, shader[i:i+24])) for i in range(0,len(shader),24))
        embedded.append(f"alignas(4) static const uint8_t {name}[]={{\n{groups}\n}};\n")
    destination=folder / "st_fixture_programs.inc"
    data="".join(embedded).encode()
    if not destination.exists() or destination.read_bytes()!=data:
        destination.write_bytes(data)


def stage_blade_receivers(folder):
    def replace(name, old, new):
        path = folder / name
        text = path.read_text()
        if new in text:
            return
        if text.count(old) != 1:
            raise ValueError(f"Unexpected {name} near {old!r}")
        path.write_text(text.replace(old, new), newline="\n")

    replace("tr_local.h", "qboolean\tlightingCalculated;",
            "qboolean\tlightingCalculated;\n\tint stBladeCount;\n\tconst dlight_t *stBlades[2];")
    replace("tr_scene.cpp", "backEndData->entities[r_numentities].lightingCalculated = qfalse;",
            "backEndData->entities[r_numentities].lightingCalculated = qfalse;\n\tbackEndData->entities[r_numentities].stBladeCount = 0;")
    replace("tr_light.cpp", "lightDir, [](const float *a, const float *b) {",
            "lightDir, [ent](const float *a, const float *b, const dlight_t *source) {")
    replace("tr_light.cpp", "return !hit.startsolid && !hit.allsolid && hit.fraction == 1.f;",
            """if (hit.startsolid || hit.allsolid || hit.fraction < 1.f) return false;
                    if (source->stSaberSpill && ent->stBladeCount < ARRAY_LEN(ent->stBlades))
                        ent->stBlades[ent->stBladeCount++] = source;
                    return true;""")
    replace("vk_shade_geometry.cpp", "backEnd.currentEntity != &tr.worldEntity && RB_FixtureWorldActive() &&",
            "backEnd.currentEntity != &tr.worldEntity && (RB_FixtureWorldActive() || backEnd.currentEntity->stBladeCount) &&")
    replace("tr_decals.cpp", "assert(decalShader);",
            "if (decalShader <= 0 || decalShader >= tr.numShaders) return;")
    replace("tr_scene.cpp", r'''if ( !hShader ) {
		ri.Printf( PRINT_ALL, S_COLOR_YELLOW  "WARNING: RE_AddPolyToScene: NULL poly shader\n");''',
            r'''if (hShader <= 0 || hShader >= tr.numShaders || !verts ||
        numVerts < 3 || numVerts > max_polyverts || numPolys <= 0 || numPolys > max_polys) {
        static bool reported = false;
        if (!reported) ri.Printf(PRINT_DEVELOPER, "Unavailable polygon material %d (%d vertices, %d polygons)\n", hShader, numVerts, numPolys);
        reported = true;''')


def stage_fixture_vulkan(tree, compiler=None):
    folder = Path(tree) / "codemp/rd-vulkan"
    def write(path, data):
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)

    def edit(name, old, new):
        path = folder / name
        contents = path.read_text()
        if new in contents:
            return
        if contents.count(old) != 1:
            raise ValueError(f"Unexpected rd-vulkan/{name} at {old!r}")
        path.write_text(contents.replace(old, new), newline="\n")

    for name in ("st_fixture_vk_world.inc", "st_fixture_cube.inc", "st_fixture_material.h",
                 "st_ray_scene.h", "st_ray_bounce.inc"):
        write(folder / name, (SOURCE / name).read_bytes())
    stage_fixture_programs(folder,compiler)
    from vulkan_rays import stage as stage_rays
    stage_rays(folder,compiler)

    edit("tr_local.h", "void RB_PrepareSunAtlas();", """void RB_PrepareSunAtlas();
void R_ResetFixtureWorld(bool images);
void R_RequestFixtures(const vec3_t eye);
bool R_FixtureCasterNear(const trRefEntity_t *ent);
bool R_FixtureShadowRoom(int count);
void R_AddFixtureActor(const float *positions, int vertices, const int *indices, int triangles);
void RB_PrepareFixtures();
bool RB_FixtureWorldActive();
void RB_DrawFixtureModel(const textureBundle_t *material, unsigned stateBits);""")
    edit("tr_bsp.cpp", "R_SunWorldLoaded();", "R_SunWorldLoaded();\n        R_ResetFixtureWorld(false);")
    edit("vk_image.cpp", "R_SunImagesReset();", "R_SunImagesReset();\n    R_ResetFixtureWorld(true);")
    edit("vk_frame.cpp", "RB_PrepareSunAtlas();", "RB_PrepareSunAtlas();\n    RB_PrepareFixtures();")
    edit("st_sun_world.inc", "    ClearActorGeometry();\n    requestedSun=",
         "    ClearActorGeometry();\n    R_RequestFixtures(eye);\n    requestedSun=")
    edit("st_sun_world.inc", '#include "game/surfaceflags.h"',
         '#include "game/surfaceflags.h"\n#include "st_fixture_material.h"')
    edit("st_sun_world.inc", "\n    sunRequested=false;\n}",
         '\n    sunRequested=false;\n}\n#include "st_fixture_vk_world.inc"')

    edit("st_sun_world.inc", "    size_t firstUV;", """    size_t firstUV;
    const textureBundle_t *fixtureMaterial;
    size_t firstFixtureUV;
    unsigned fixtureViewStamp;""")
    edit("st_sun_world.inc", "std::vector<SunTexcoords> sunEmissionCoords;",
         "std::vector<SunTexcoords> sunEmissionCoords, fixtureWorldCoords;")
    edit("st_sun_world.inc", "    sunTriangles.push_back(t);", """    sunTriangles.push_back(t);
    if (s.fixtureMaterial)
        fixtureWorldCoords.push_back({{{stA[0],stA[1]}, {stB[0],stB[1]}, {stC[0],stC[1]}}});""")
    edit("st_sun_world.inc", "    const auto &world=tr.world->bmodels[0];",
         "    fixtureWorldCoords.clear();\n    const auto &world=tr.world->bmodels[0];")
    edit("st_sun_world.inc", "        SunSurface range{};", """        SunSurface range{};
        range.fixtureMaterial = ST_FixtureMaterial(shader);
        range.firstFixtureUV = fixtureWorldCoords.size();""")

    edit("st_actor_caster.inc",
         "    if (!tr.currentEntity || !tr.refdef.stDaylight.active || tr.refdef.stDaylight.daylight <= 0.f ||\n"
         "        tr.refdef.stDaylight.shadow <= 0.f || tr.viewParms.portalView != PV_NONE ||",
         "    if (!tr.currentEntity || tr.viewParms.portalView != PV_NONE ||")
    edit("st_actor_caster.inc", "    if (DistanceSquared(entity.e.origin, tr.refdef.vieworg) > 950.f * 950.f) return false;",
         """    bool fixtureCaster = R_FixtureCasterNear(&entity);
    const auto &sun = tr.refdef.stDaylight;
    bool sunCaster = &entity != stFixtureOffscreenEntity && R_STActorSunShadows() &&
                     sun.active && sun.daylight > 0.f && sun.shadow > 0.f &&
                     DistanceSquared(entity.e.origin,tr.refdef.vieworg) <= 950.f*950.f;
    if (!sunCaster && !fixtureCaster) return false;""")
    edit("st_actor_caster.inc", "    if (!surface || !surface->numVerts || !surface->numTriangles || !ST_ActorShadowRoom(surface->numVerts)) return false;",
         """    if (!surface || !surface->numVerts || !surface->numTriangles) return false;
    fixtureCaster = fixtureCaster && R_FixtureShadowRoom(surface->numVerts);
    sunCaster = sunCaster && ST_ActorShadowRoom(surface->numVerts);
    if (!sunCaster && !fixtureCaster) return false;""")
    anchor = "    ST_AddActorShadowMesh(positions[0].data(), surface->numVerts, triangles[0].indexes, surface->numTriangles);\n    return true;"
    edit("st_actor_caster.inc", anchor, """    if (sunCaster) ST_AddActorShadowMesh(positions[0].data(),surface->numVerts,triangles[0].indexes,surface->numTriangles);
    if (fixtureCaster) R_AddFixtureActor(positions[0].data(),surface->numVerts,triangles[0].indexes,surface->numTriangles);
    return sunCaster;""")
    anchor = "static bool ST_SubmitActorShadow(const CRenderSurface &, const shader_t *);"
    edit("tr_ghoul2.cpp", anchor, "static const trRefEntity_t *stFixtureOffscreenEntity;\n" + anchor)
    # Ground projection is an entity-level fallback. Projecting the layers
    # excluded from the depth atlas (cutout skirts, clones and translucent
    # effects) still stamps their full opaque silhouette onto the floor.
    anchor = "if ( r_shadows->integer == 3"
    old_guard = anchor + " && !(castsSunShadow && R_STFFA3Lighting())"
    if old_guard in (folder / "tr_ghoul2.cpp").read_text():
        anchor = old_guard
    guard = """if ( r_shadows->integer == 3 && !(R_STFFA3Lighting() &&
            (castsSunShadow || (RS.renderfx & (RF_NOSHADOW | RF_DEPTHHACK | RF_FORCE_ENT_ALPHA | RF_DISTORTION)) ||
             (R_STActorSunShadows() && tr.refdef.stDaylight.active && tr.refdef.stDaylight.daylight > 0.f &&
              tr.refdef.stDaylight.shadow > 0.f && tr.currentEntity &&
              DistanceSquared(tr.currentEntity->e.origin,tr.refdef.vieworg) <= 950.f*950.f)))"""
    edit("tr_ghoul2.cpp", anchor, guard)
    edit("tr_ghoul2.cpp", "cull = R_GCullModel (ent );\n\tif ( cull == CULL_OUT )",
         """cull = R_GCullModel (ent );
    const bool fixtureCasterOnly = cull == CULL_OUT && R_FixtureCasterNear(ent);
    if (cull == CULL_OUT && !fixtureCasterOnly)""")
    edit("tr_ghoul2.cpp", "personalModel = (qboolean)((ent->e.renderfx & RF_THIRD_PERSON) && (tr.viewParms.portalView == PV_NONE));",
         "personalModel = (qboolean)(fixtureCasterOnly || ((ent->e.renderfx & RF_THIRD_PERSON) && (tr.viewParms.portalView == PV_NONE)));")
    edit("tr_ghoul2.cpp", "if (!personalModel && (RS.renderfx & RF_SHADOW_PLANE)",
         "if (fixtureCasterOnly) RS.renderfx &= ~RF_SHADOW_PLANE;\n            if (!personalModel && (RS.renderfx & RF_SHADOW_PLANE)")
    edit("tr_ghoul2.cpp", "HackadelicOnClient=true;\n\t// are any of these models",
         "stFixtureOffscreenEntity = fixtureCasterOnly ? ent : nullptr;\n    HackadelicOnClient=true;\n\t// are any of these models")
    edit("tr_ghoul2.cpp", "HackadelicOnClient=false;\n\n#ifdef G2_PERFORMANCE_ANALYSIS",
         "stFixtureOffscreenEntity = nullptr;\n    HackadelicOnClient=false;\n\n#ifdef G2_PERFORMANCE_ANALYSIS")

    edit("tr_backend.cpp", "bool sunPending=backEnd.refdef.stDaylight.active;",
         "bool sunPending=backEnd.refdef.stDaylight.active;\n    bool fixturePending=RB_FixtureWorldActive();")
    edit("tr_backend.cpp", "if (backEnd.refdef.numLitSurfs && oldShaderSort < INSERT_POINT",
         """if (fixturePending && shader->sort > SS_OPAQUE) {
                DrawFixtureWorld(drawSurfs,i);
                fixturePending=false;
                oldEntityNum=-1;
            }
            if (backEnd.refdef.numLitSurfs && oldShaderSort < INSERT_POINT""")
    end_draw_list = "#endif\n}\n\n#ifdef USE_PMLIGHT\n/*\n=================\nRB_BeginDrawingLitView"
    edit("tr_backend.cpp", end_draw_list, end_draw_list.replace("#endif\n}",
         "#endif\n    if (fixturePending) DrawFixtureWorld(drawSurfs,numDrawSurfs);\n}"))
    anchor = "if ( vk.vboGhoul2Active ) \n\t{\n\t\tvk_update_entity_constants( refdef );"
    edit("tr_backend.cpp", anchor, """if (vk.vboGhoul2Active || (fixtureActive && !(refdef->rdflags & RDF_NOWORLDMODEL)))
        vk_update_entity_constants(refdef);
    if ( vk.vboGhoul2Active )
    {""")
    edit("vk_shade_geometry.cpp", '#include "tr_local.h"',
         '#include "tr_local.h"\n#include "st_fixture_material.h"')
    edit("vk_shade_geometry.cpp", "\t// now do fog\n", """    if (backEnd.currentEntity && backEnd.currentEntity != &tr.worldEntity && (RB_FixtureWorldActive() || backEnd.currentEntity->stBladeCount) &&
        tess.shader->stages[0] && !r_lightmap->integer)
        RB_DrawFixtureModel(ST_FixtureMaterial(tess.shader),tess.shader->stages[0]->stateBits);

\t// now do fog
""")

    edit("vk_local.h", "qboolean sun_receiver;", "qboolean sun_receiver;\n    int fixture_receiver;")
    edit("vk_local.h", "uint32_t sun_emission;", "uint32_t fixture_world, fixture_model[3];\n        uint32_t sun_emission;")
    edit("vk_local.h", "VkShaderModule sun_emission_fs;",
         "VkShaderModule fixture_vs[3],fixture_fs;\n        VkShaderModule sun_emission_fs;")
    edit("vk_shaders.cpp", '#include "st_saber_spill_shader.inc"',
         '#include "st_saber_spill_shader.inc"\n#include "st_fixture_programs.inc"')
    anchor = "vk.shaders.sun_emission_fs = SHADER_MODULE(st_sun_emission_frag);"
    edit("vk_shaders.cpp", anchor, anchor + """
    vk.shaders.fixture_vs[0] = SHADER_MODULE(st_fixture_world_vert);
    vk.shaders.fixture_vs[1] = SHADER_MODULE(st_fixture_model_vert);
    vk.shaders.fixture_vs[2] = SHADER_MODULE(st_fixture_skinned_vert);
    vk.shaders.fixture_fs = SHADER_MODULE(st_fixture_light_frag);""")
    anchor = "qvkDestroyShaderModule(vk.device, vk.shaders.sun_emission_fs, NULL);"
    edit("vk_shaders.cpp", anchor, anchor + """
    for (auto shader : vk.shaders.fixture_vs) qvkDestroyShaderModule(vk.device,shader,NULL);
    qvkDestroyShaderModule(vk.device,vk.shaders.fixture_fs,NULL);""")
    edit("vk_pipelines.cpp", "{VK_SHADER_STAGE_FRAGMENT_BIT,64,48}", "{VK_SHADER_STAGE_FRAGMENT_BIT,64,64}")
    anchor = "    switch ( def->shader_type ) {\n        case TYPE_FOG_ONLY:\n        case TYPE_DOT:"
    edit("vk_pipelines.cpp", anchor, """    if (def->fixture_receiver) {
        vk_push_bind(0,sizeof(vec4_t));
        vk_push_bind(2,sizeof(vec2_t));
        vk_push_bind(5,sizeof(vec4_t));
        vk_push_attr(0,0,VK_FORMAT_R32G32B32A32_SFLOAT);
        vk_push_attr(2,2,VK_FORMAT_R32G32_SFLOAT);
        vk_push_attr(5,5,VK_FORMAT_R32G32B32A32_SFLOAT);
        if (def->vbo_ghoul2) {
            vk_push_bind(8,sizeof(vec4_t));
            vk_push_bind(9,sizeof(vec4_t));
            vk_push_attr(8,8,VK_FORMAT_R8G8B8A8_UINT);
            vk_push_attr(9,9,VK_FORMAT_R8G8B8A8_UNORM);
        }
        return;
    }
""" + anchor)
    anchor = "            fs_module = def->sun_receiver ? &vk.shaders.sun_fs : &vk.shaders.frag.gen[vbo][0][0][0];"
    edit("vk_pipelines.cpp", anchor, anchor + """
            if (def->fixture_receiver) {
                vs_module = &vk.shaders.fixture_vs[def->fixture_receiver-1];
                fs_module = &vk.shaders.fixture_fs;
            }""")
    anchor = "vk.std_pipeline.sun_emission=vk_find_pipeline_ext(0,&def,qfalse);"
    edit("vk_pipelines.cpp", anchor, anchor + """
        def.sun_receiver=qfalse;
        def.shader_type=TYPE_SINGLE_TEXTURE;
        def.state_bits=GLS_DEPTHFUNC_EQUAL|GLS_SRCBLEND_ONE|GLS_DSTBLEND_ONE;
        def.fixture_receiver=1;
        vk.std_pipeline.fixture_world=vk_find_pipeline_ext(0,&def,qfalse);
        def.fixture_receiver=2;
        vk.std_pipeline.fixture_model[0]=vk_find_pipeline_ext(0,&def,qfalse);
        def.vbo_ghoul2=qtrue;
        def.fixture_receiver=3;
        vk.std_pipeline.fixture_model[1]=vk_find_pipeline_ext(0,&def,qfalse);
        def.vbo_ghoul2=qfalse;
        def.vbo_mdv=qtrue;
        def.fixture_receiver=2;
        vk.std_pipeline.fixture_model[2]=vk_find_pipeline_ext(0,&def,qfalse);""")

    stage_blade_receivers(folder)
    if "ST_FitsGpuBonePalette(" in (folder/"tr_ghoul2.cpp").read_text():
        from vulkan_skinning import stage_skinning
        stage_skinning(folder,SOURCE.parents[1],compiler)
    # Last: it hooks into the finished frame, after everything the renderer draws.
    runpy.run_path(str(SOURCE.parent/"motion-blur/motion_blur.py"))["stage"](folder)
    # These build on motion blur's images, and screenshot_max on all of it.
    runpy.run_path(str(SOURCE.parent/"soft-effects/soft_effects.py"))["stage"](folder)
    runpy.run_path(str(SOURCE.parent/"max-screenshot/max_screenshot.py"))["stage"](folder)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path, nargs="?", default=DEFAULT_TREE)
    parser.add_argument("--compiler", type=Path, help="Rebuild the checked-in SPIR-V using glslangValidator")
    args = parser.parse_args()
    stage_fixture_vulkan(args.tree, args.compiler)
