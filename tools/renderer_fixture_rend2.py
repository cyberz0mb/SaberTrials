"""Stage Rend2's native point illumination and shadow receivers for map fixtures."""
import argparse
from pathlib import Path


SOURCES = Path(__file__).resolve().parents[1] / "development-source/compatibility"


def stage_fixture_rend2(tree):
    root = Path(tree) / "codemp/rd-rend2"

    def edit(filename, old, new):
        path = root / filename
        source = path.read_text()
        if new in source and (old in new or old not in source):
            return
        if source.count(old) != 1:
            raise ValueError(f"Unexpected rd-rend2/{filename} around {old!r}")
        path.write_text(source.replace(old, new), newline="\n")

    for name in ("st_fixture_r2_scene.inc", "st_fixture_r2_shadows.inc", "st_fixture_r2_model.inc"):
        data = (SOURCES / name).read_bytes()
        if not (root / name).exists() or (root / name).read_bytes() != data:
            (root / name).write_bytes(data)

    header = "tr_local.h"
    # Fix the inverted legacy flags on the benchmark and avoid submitting the
    # actor twice when the native cascades already render its posed mesh.
    old = "&& (RS.renderfx & (RF_NOSHADOW | RF_DEPTHHACK))\n\t\t\t&& shader->sort == SS_OPAQUE) {"
    edit("tr_ghoul2.cpp", old, """&& (R_STFFA3Lighting()
                ? (RS.renderfx & RF_SHADOW_PLANE) && !(RS.renderfx & (RF_NOSHADOW | RF_DEPTHHACK)) &&
                  !(R_STActorSunShadows() && r_sunlightMode->integer && r_depthPrepass->integer &&
                    tr.refdef.stDaylight.active && tr.refdef.stDaylight.daylight > 0.f &&
                    tr.refdef.stDaylight.shadow > 0.f)
                : (RS.renderfx & (RF_NOSHADOW | RF_DEPTHHACK)))
            && shader->sort == SS_OPAQUE) {""")
    edit(header, "bool stSaberSpill;", """bool stSaberSpill;
    bool stFixture;
    int stFixtureSlot;
    vec3_t stFixtureNormal;""")
    edit(header, "} dlight_t;", """} dlight_t;

constexpr int MAX_ST_FIXTURE_LIGHTS = 4;
inline int R_STPointShadowSlots()
{
    return r_dlightMode->integer >= 2 ? MAX_DLIGHTS : MAX_ST_FIXTURE_LIGHTS;
}
inline int R_STPointShadowSlot(const dlight_t &light, int index)
{
    return light.stFixture ? light.stFixtureSlot : (r_dlightMode->integer >= 2 ? index : -1);
}""")
    edit(header, "struct dlight_s\t*dlights;", "struct dlight_s\t*dlights;\n    unsigned stFixtureLightMask;")
    edit(header, "dlight_t\tdlights[MAX_DLIGHTS];", "dlight_t\tdlights[MAX_DLIGHTS];\n    dlight_t stFixtureSceneLights[MAX_DLIGHTS];")
    edit(header, "typedef struct trGlobals_s {", """typedef struct trGlobals_s {
    struct {
        vec3_t origin;
        float radius;
        unsigned movingFaces;
    } stFixtureShadowCache[MAX_DLIGHTS];""")
    edit(header, "VPF_NOCLEAR\t\t\t= 0x200,", "VPF_NOCLEAR\t\t\t= 0x200,\n    VPF_ST_FIXTURE_SHADOW = 0x400,")
    edit(header, "struct Attribute\n{", """inline bool R_STFixtureCutout(const shader_t *shader)
{
    const shaderStage_t *stage = shader->stages[0];
    return shader->sort == SS_SEE_THROUGH && stage && stage->alphaTestType != ALPHA_TEST_NONE &&
           (stage->stateBits & GLS_DEPTHMASK_TRUE);
}

struct Attribute
{""")
    # Keep the original light array offset and stride for custom GLSL programs.
    old_light_block = "int numLights;\n    float stFixtureIndirect;\n\tfloat pad0[2];"
    new_light_block = "int numLights;\n    float stFixtureIndirect;\n    float stFixtureSoftness;\n    float pad0;"
    if old_light_block in (root / header).read_text():
        edit(header, old_light_block, new_light_block)
    else:
        edit(header, "int numLights;\n\tfloat pad0[3];", new_light_block)
    edit(header, "Light lights[MAX_DLIGHTS];", "Light lights[MAX_DLIGHTS];\n    vec4_t stFixtureData[MAX_DLIGHTS];")

    edit("tr_scene.cpp", '#include "st_saber_spill.inc"', '#include "st_saber_spill.inc"\n#include "st_fixture_r2_scene.inc"')
    edit("tr_scene.cpp", "dl->stSaberSpill = false;", "dl->stFixture = false;\n\tdl->stSaberSpill = false;")
    anchor = "tr.refdef.num_dlights = 0;\n\t}\n\n\tif (fd->rdflags & RDF_SKYBOXPORTAL)"
    edit("tr_scene.cpp", anchor, anchor.replace("\n\n\tif", "\n    R_STAddFixtureLights(*fd);\n\n\tif"))

    edit("tr_image.cpp", "if (r_dlightMode->integer >= 2)\n\t{\n\t\ttr.pointShadowArrayImage",
         "{\n\t\ttr.pointShadowArrayImage")
    edit("tr_image.cpp", "\n\t\t\tMAX_DLIGHTS*6,", "\n\t\t\tR_STPointShadowSlots() * 6,")
    edit("tr_fbo.cpp", "if (r_dlightMode->integer >= 2)\n\t{\n\t\tfor (i = 0; i < MAX_DLIGHTS * 6; i++)",
         "if (tr.pointShadowArrayImage)\n\t{\n\t\tfor (i = 0; i < R_STPointShadowSlots() * 6; i++)")
    edit("tr_fbo.cpp", 'va("_shadowCubeFbo_%i", i), PSHADOW_MAP_SIZE, PSHADOW_MAP_SIZE',
         'va("_shadowCubeFbo_%i", i), DSHADOW_MAP_SIZE, DSHADOW_MAP_SIZE')
    edit("tr_bsp.cpp", "tr.worldMapLoaded = qtrue;\n\ttr.world = world;",
         "Com_Memset(tr.stFixtureShadowCache, 0, sizeof(tr.stFixtureShadowCache));\n\ttr.worldMapLoaded = qtrue;\n\ttr.world = world;")

    edit("tr_main.cpp", "void R_GatherFrameViews(trRefdef_t *refdef)\n{",
         '#include "st_fixture_r2_shadows.inc"\n\nvoid R_GatherFrameViews(trRefdef_t *refdef)\n{')
    edit("tr_main.cpp", "if (refdef->num_dlights && r_dlightMode->integer >= 2)",
         "if (refdef->num_dlights && tr.pointShadowArrayImage)")
    edit("tr_main.cpp", "for (int i = 0; i < refdef->num_dlights; i++)\n\t\t\t{\n\t\t\t\tviewParms_t",
         """for (int i = 0; i < refdef->num_dlights; i++)
			{
                const dlight_t &light = refdef->dlights[i];
                const int slot = R_STPointShadowSlot(light, i);
                if (slot < 0) continue;
                const unsigned faces = R_STPointShadowFaces(*refdef, light, slot);
                if (!faces) continue;
				viewParms_t""")
    anchor = "shadowParms.zFar = refdef->dlights[i].radius;"
    edit("tr_main.cpp", anchor, "if (light.stFixture) shadowParms.flags |= VPF_ST_FIXTURE_SHADOW;\n\t\t\t\t" + anchor)
    anchor = "for (j = 0; j < 6; j++)\n\t\t\t\t{\n\t\t\t\t\tswitch (j)"
    edit("tr_main.cpp", anchor, anchor.replace("switch (j)", "if (!(faces & (1u << j))) continue;\n\t\t\t\t\tswitch (j)"))
    edit("tr_main.cpp", "tr.shadowCubeFbo[i * 6 + j]", "tr.shadowCubeFbo[slot * 6 + j]")
    # The legacy immediate-mode entry point is unused by this engine but must
    # not index outside the smaller default shadow array if a caller adopts it.
    edit("tr_main.cpp", "for (i = 0; i < tr.refdef.num_dlights; i++)\n\t{\n\t\tviewParms_t",
         "for (i = 0; i < tr.refdef.num_dlights; i++)\n\t{\n        const int slot = R_STPointShadowSlot(tr.refdef.dlights[i], i);\n        if (slot < 0) continue;\n        tr.stFixtureShadowCache[slot].radius = 0.f;\n\t\tviewParms_t")
    edit("tr_main.cpp", "tr.shadowCubeFbo[i*6+j]", "tr.shadowCubeFbo[slot*6+j]")
    edit("tr_main.cpp", "shadowParms.zFar = tr.refdef.dlights[i].radius;",
         "if (tr.refdef.dlights[i].stFixture) shadowParms.flags |= VPF_ST_FIXTURE_SHADOW;\n\t\tshadowParms.zFar = tr.refdef.dlights[i].radius;")
    edit("tr_main.cpp", "if (numDrawSurfs < 1)\n\t\treturn;", """if (numDrawSurfs < 1) {
        if (tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW)
            R_AddDrawSurfCmd(nullptr, 0);
        return;
    }""")
    edit("tr_main.cpp", "(postRender == qtrue || shader->sort != SS_OPAQUE)",
         "(postRender == qtrue || (shader->sort != SS_OPAQUE &&\n         !((tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW) && R_STFixtureCutout(shader))))")
    edit("tr_main.cpp", "ent->needDlights = qfalse;\n\n\t//",
         "ent->needDlights = qfalse;\n    if ((tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW) &&\n        (ent->e.reType != RT_MODEL || (ent->e.renderfx & (RF_NOSHADOW | RF_DEPTHHACK)))) return;\n\n\t//")
    edit("tr_main.cpp", "if ( (ent->e.renderfx & RF_THIRD_PERSON) && !tr.viewParms.isPortal ) {\n\t\t\t\t\tbreak;",
         "if ( (ent->e.renderfx & RF_THIRD_PERSON) && !tr.viewParms.isPortal &&\n                    !(tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW)) {\n\t\t\t\t\tbreak;")
    edit("tr_world.cpp", "// Only true for SF_FACE, so treat like its own function",
         "// A single-sided wall or grate casts into neighboring rooms from either side.\n        if (tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW) return qfalse;\n\t\t// Only true for SF_FACE, so treat like its own function")
    for count in ("tr.refdef.num_dlights", "refdef->num_dlights"):
        edit("tr_world.cpp", f"(1 << {count}) - 1", f"({count} == 32 ? ~0u : (1u << {count}) - 1u)")
    edit("tr_shade.cpp", "assert(refEntity);\n\n\tcullType_t", "assert(refEntity);\n    if (viewParms->flags & VPF_ST_FIXTURE_SHADOW) return CT_TWO_SIDED;\n\n\tcullType_t")
    edit("tr_backend.cpp", "if (shader->sort != SS_OPAQUE || shader->useDistortion)",
         "if ((shader->sort != SS_OPAQUE && !((backEnd.viewParms.flags & VPF_ST_FIXTURE_SHADOW) && R_STFixtureCutout(shader))) || shader->useDistortion)")
    edit("tr_light.cpp", '#include "tr_local.h"', '#include "tr_local.h"\n#include "game/surfaceflags.h"\n#include "st_fixture_r2_model.inc"')
    edit("tr_light.cpp", "VectorScale( ent->lightDir, d, lightDir );",
         "VectorScale( ent->lightDir, d, lightDir );\n    R_STFixtureEntitySample(refdef, ent, lightOrigin, lightDir);")
    edit("tr_light.cpp", "currentDlight = tr.refdef.dlights[i];",
         "currentDlight = tr.refdef.dlights[i];\n        if (currentDlight.stFixture && !R_STModelPixelLightEnabled()) continue;")
    edit("tr_ghoul2.cpp", "radius = ent->e.radius * largestScale;",
         "radius = ent->e.radius * (largestScale > 0.f ? largestScale : 1.f);")
    edit("tr_ghoul2.cpp", "RS.fogNum,\n\t\t\t\tqfalse,\n\t\t\t\tR_IsPostRenderEntity(ent),",
         "RS.fogNum,\n\t\t\t\tdlightBits,\n\t\t\t\tR_IsPostRenderEntity(ent),")
    for filename in ("tr_animation.cpp", "tr_model_iqm.cpp"):
        anchor = "cubemapIndex = R_CubemapForPoint(ent->e.origin);"
        edit(filename, anchor, anchor + """
    vec3_t mins, maxs;
    R_ModelBounds(ent->e.hModel, mins, maxs);
    const int lampBits = tr.refdef.stFixtureLightMask & R_DLightsForPoint(ent->e.origin,
        Q_max(ent->e.radius, Q_max(VectorLength(mins), VectorLength(maxs))));""")
        previous = "qfalse" if filename == "tr_animation.cpp" else "0"
        anchor = f"entityNum, shader, fogNum, {previous}, R_IsPostRenderEntity(ent), cubemapIndex"
        edit(filename, anchor, anchor.replace(f"fogNum, {previous},", "fogNum, lampBits,"))
    edit("tr_model_iqm.cpp", "&& !tr.viewParms.isPortal);",
         "&& !tr.viewParms.isPortal && !(tr.viewParms.flags & VPF_ST_FIXTURE_SHADOW));")

    edit("tr_backend.cpp", "lightsBlock.numLights = MIN(refdef->num_dlights, MAX_DLIGHTS);",
         "lightsBlock.stFixtureIndirect = R_STIndirectLight();\n\tlightsBlock.numLights = MIN(refdef->num_dlights, MAX_DLIGHTS);")
    anchor = "lightsBlock.stFixtureIndirect = R_STIndirectLight();"
    edit("tr_backend.cpp", anchor, "lightsBlock.stFixtureSoftness = R_STFFA3Lighting() ? R_STShadowSoftness() : -1.f;\n    " + anchor)
    anchor = "lightData->radius = dlight->radius;"
    edit("tr_backend.cpp", anchor, anchor + """
        if (dlight->stFixture) {
            lightData->origin[3] = 3.f;
            VectorCopy(dlight->stFixtureNormal, lightsBlock.stFixtureData[i]);
        }
        lightsBlock.stFixtureData[i][3] = (refdef->rdflags & RDF_NOWORLDMODEL) ? -1.f :
            static_cast<float>(R_STPointShadowSlot(*dlight, i));""")
    edit("tr_glsl.cpp", 'if (r_dlightMode->integer >= 2)\n\t\t\t\tQ_strcat(extradefines, sizeof(extradefines), "#define USE_DSHADOWS\\n");',
         '// Fixture shadow maps can be enabled live at any gameplay light setting.\n\t\t\tQ_strcat(extradefines, sizeof(extradefines), "#define USE_DSHADOWS\\n");')
    edit("tr_shade.cpp", "&& !forceRefraction && r_dlightMode->integer > 1)", "&& !forceRefraction)")
    edit("tr_shade.cpp", "AddStaticImage(enableDLights && tr.pointShadowArrayImage ?",
         "AddStaticImage(!backEnd.depthFill && enableDLights && tr.pointShadowArrayImage ?")
    edit("tr_shade.cpp", "&& tess.shader->sort <= SS_OPAQUE\n\t\t\t\t\t\t\t\t&& !(tess.shader->surfaceFlags",
         "&& (tess.shader->sort <= SS_OPAQUE || R_STFixtureCutout(tess.shader))\n\t\t\t\t\t\t\t\t&& !(tess.shader->surfaceFlags")
    edit("tr_shade.cpp", "uniformDataWriter.SetUniformInt(UNIFORM_LIGHTMASK, tess.dlightBits);", """unsigned mask = tess.dlightBits;
            if (R_STFixtureCutout(tess.shader)) mask &= backEnd.refdef.stFixtureLightMask;
            if (pStage->stFixtureEmission || pStage->glow) mask &= ~backEnd.refdef.stFixtureLightMask;
            uniformDataWriter.SetUniformInt(UNIFORM_LIGHTMASK, mask);""")

    shader = "glsl/lightall.glsl"
    old_light_shader = "int u_NumLights;\n    float u_STFixtureIndirect;\n\tLight u_Lights[32];\n    vec4 u_STFixtureData[32];"
    new_light_shader = old_light_shader.replace("float u_STFixtureIndirect;", "float u_STFixtureIndirect;\n    float u_STFixtureSoftness;")
    if old_light_shader in (root / shader).read_text():
        edit(shader, old_light_shader, new_light_shader)
    else:
        edit(shader, "int u_NumLights;\n\tLight u_Lights[32];", new_light_shader)
    for direction in ("out", "in"):
        anchor = direction + " vec4 var_TexCoords;"
        edit(shader, anchor, "#if defined(USE_LIGHT) && defined(USE_FAST_LIGHT)\n" +
             direction + " vec3 var_STFixturePosition;\n" + direction + " vec3 var_STFixtureNormal;\n#endif\n" + anchor)
    anchor = "normal    = normalize(mat3(u_ModelMatrix) * normal);"
    edit(shader, anchor, anchor + """
#if defined(USE_LIGHT) && defined(USE_FAST_LIGHT)
    var_STFixturePosition = position;
    var_STFixtureNormal = normal;
#endif""")
    anchor = "vec3 CalcDynamicLightContribution("
    begin = "// Saber Trials fixture lighting\n"
    end = "// End Saber Trials fixture lighting\n"
    old = (root / shader).read_text()
    snippet = begin + (SOURCES / "st_fixture_r2_lighting.glsl").read_text().strip() + "\n" + end
    if begin in old:
        edit(shader, old[old.index(begin):old.index(end) + len(end)], snippet)
    else:
        edit(shader, anchor, snippet + "\n" + anchor)
    anchor = "float sqrLightDist = dot(L, L);\n\n\t\tfloat attenuation = light.origin.w"
    edit(shader, anchor, """float sqrLightDist = max(dot(L, L), .0001);
        if (light.origin.w > 2.5) {
            vec3 direction = L * inversesqrt(sqrLightDist);
            vec3 geometricNormal = normalize(vertexNormal);
            vec3 fixtureNormal = N;
#if defined(USE_NORMALMAP)
            if (u_EnableTextures.x < .5) fixtureNormal = geometricNormal;
#endif
            float incoming = ST_FixtureAttenuation(light, u_STFixtureData[i], direction, sqrLightDist, geometricNormal);
            if (incoming > 0.0) {
                float NL = clamp(dot(fixtureNormal, direction), 0.0, 1.0);
                vec3 H = normalize(direction + E);
                float NH = max(dot(fixtureNormal, H), 0.0);
                float LH = max(dot(direction, H), 0.0);
                float VH = max(dot(E, H), 0.0);
                vec3 spec = CalcSpecular(specular, NH, NL, NE, LH, VH, roughness);
                outColor += light.color * incoming * (ST_FixtureDiffuse(NL, diffuse) + NL * spec);
            }
            continue;
        }

		float attenuation = light.origin.w""")
    anchor = "sampleVector += L * tan(acos(dot(vertexNormal, -L)));"
    edit(shader, anchor, "if (u_STFixtureData[i].w >= 0.0) {\n\t\t\t" + anchor)
    edit(shader, "attenuation *= pcfShadow(u_ShadowMap2, L, distance, i);",
         "attenuation *= pcfShadow(u_ShadowMap2, L, distance, int(u_STFixtureData[i].w));\n            }")
    anchor = "out_Color.rgb = diffuse.rgb * lightColor;"
    edit(shader, anchor, anchor + """
  #if defined(USE_LIGHT) && defined(USE_FAST_LIGHT)
    vec3 fixtureNormal = normalize(var_STFixtureNormal) * (gl_FrontFacing ? -1.0 : 1.0) * u_NormalScale.z;
    out_Color.rgb += ST_FastFixtureContribution(var_STFixturePosition, fixtureNormal, diffuse.rgb);
  #endif""")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path)
    stage_fixture_rend2(parser.parse_args().tree)
