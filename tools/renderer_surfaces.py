"""Stage the shared environmental surface and sky passes in a renderer tree."""
from pathlib import Path
import shutil

BASE = Path(__file__).resolve().parents[1] / "development-source"


def replace(path, before, after):
    contents = path.read_text()
    if after in contents:
        return
    if contents.count(before) != 1:
        raise ValueError(f"Unexpected {path}: {before!r}")
    path.write_text(contents.replace(before, after), newline="\n")


def copy(source, target):
    if not target.exists() or target.read_bytes() != source.read_bytes():
        shutil.copyfile(source, target)


def stage_surface_renderer(tree, backends=("rd-rend2", "rd-vulkan")):
    for backend in backends:
        folder = Path(tree) / "codemp" / backend
        rend2 = backend == "rd-rend2"
        for name in ("st_cloud_field.h", "st_cloud_sky.inc", "st_surface_contacts.inc", "st_surface_preview.inc",
                     "st_surface_weather.inc", "st_world_receivers.inc", "tr_local_weather.inc", "st_weather_masks.h",
                     "st_atmospheric_fog.inc", "st_ffa3_storm.inc", "st_actor_weather.inc"):
            copy(BASE / "compatibility" / name, folder / name)
        copy(BASE / "setup/surface_settings.inc", folder / "surface_settings.inc")
        # These frontend includes are shared with the standalone weather fixture.
        for name in ("st_weather_control.inc", "st_weather_state.h", "st_weather_fields.inc", "st_weather_lens.inc"):
            copy(BASE / "weather" / name, folder / name)
        header = folder / "tr_local.h"
        stage_world_receivers(folder, rend2)
        stage_actor_weather(folder, rend2)
        replace(header, '#include "st_daylight.h"', '#include "st_daylight.h"\n#include "st_cloud_field.h"')
        replace(header, "STDaylight stDaylight;", "STDaylight stDaylight; STCloudField stClouds; qhandle_t stCloudMaterial;")
        replace(header, "bool R_MapHasSnow();", """bool R_WeatherContactCommand(const char *command);
void R_WeatherActorLighting(const refEntity_t &entity,int flags,vec3_t ambient,vec3_t direct,vec3_t direction);
bool R_MapHasSnow();""")
        light = folder / "tr_light.cpp"
        hook = "R_DaylightEntity(refdef,lightOrigin,ent->ambientLight,ent->directedLight,ent->lightDir);"
        replace(light, hook, hook+"\n    R_WeatherActorLighting(ent->e,refdef->rdflags,ent->ambientLight,ent->directedLight,ent->lightDir);")
        sky = folder / "tr_sky.cpp"
        anchor = "void RB_StageIteratorSky( void )"
        include = ('#define ST_CLOUD_REND2\n' if rend2 else '') + '#include "st_cloud_sky.inc"\n'
        replace(sky, anchor, include + anchor)
        if rend2:
            shader = folder / "tr_shade.cpp"
            replace(shader, "if ( shader->isSky )", "if ( shader->isSky || (backEnd.refdef.stCloudMaterial && shader->index==backEnd.refdef.stCloudMaterial) )")
            # Rend2 packs the integer shader layer and stage into its deferred
            # draw key. Fractional sky sorts alone cannot order this overlay.
            key = "uint32_t key = RB_CreateSortKey(item, stage, input->shader->sort);"
            replace(shader, key, """const bool weatherSky=backEnd.refdef.stCloudMaterial && input->shader->index==backEnd.refdef.stCloudMaterial;
        uint32_t key = RB_CreateSortKey(item, weatherSky ? 15 : stage, input->shader->sort);""")
            anchor = "// note that sky was drawn so we will draw a sun later"
            replace(sky, anchor, "RB_DrawWeatherClouds();\n\t" + anchor)
            native = folder / "tr_weather.cpp"
            # Overriding precipitation must leave the map's independent smoke,
            # wind and other effects running. A malformed map can enable both
            # precipitation slots. Rain takes precedence, matching the frontend.
            replace(native, "    if (R_LocalWeatherMode() != 0) return;\n\tassert(tr.weatherSystem);",
                    "    if (!tr.weatherSystem) return;\n\tassert(tr.weatherSystem);")
            anchor = "weatherObject_t *weatherObject = &ws.weatherSlots[weatherType];"
            replace(native, anchor, anchor + """
        if ((weatherType==WEATHER_RAIN || weatherType==WEATHER_SNOW) && R_LocalWeatherMode()!=0) continue;
        if (weatherType==WEATHER_SNOW && ws.weatherSlots[WEATHER_RAIN].active) continue;""")
        else:
            anchor = "// back to normal depth range\n\tvk_set_depthrange( DEPTH_RANGE_NORMAL );\n\n\t// note that sky was drawn"
            replace(sky, anchor, "RB_DrawWeatherClouds();\n\t" + anchor)
            native = folder / "tr_WorldEffects.cpp"
            anchor = "void RB_RenderWorldEffects(void)\n{\n    if (R_LocalWeatherMode() != 0) return;"
            replace(native, anchor, "void RB_RenderWorldEffects(void)\n{\n    const int localMode = R_LocalWeatherMode();")
            anchor = "mParticleClouds[i].Update();"
            replace(native, anchor, """const auto &cloud=mParticleClouds[i];
            if ((localMode!=0 && (cloud.mSnowParticles || (cloud.mWaterParticles && cloud.mOrientWithVelocity))) ||
                (cloud.mSnowParticles && R_MapRainMode())) continue;
            """+anchor)
        anchor = "void RE_WorldEffectCommand(const char *command)\n{"
        replace(native, anchor, anchor+"\n    if (R_WeatherContactCommand(command)) return;")


def stage_actor_weather(folder, rend2):
    ghoul = folder / "tr_ghoul2.cpp"
    signature = ("void RenderSurfaces( CRenderSurface &RS, const trRefEntity_t *ent, int entityNum )"
                 if rend2 else "void RenderSurfaces(CRenderSurface &RS) //also ended up just ripping right from SP.")
    replace(ghoul, signature, "shader_t *R_ActorWeatherFinish(trRefEntity_t *,const shader_t *,const char *);\n" + signature)
    if rend2:
        anchor = "\t\t\t\tR_IsPostRenderEntity(ent),\n\t\t\t\tcubemapIndex);"
        replace(ghoul, anchor, anchor + """
            if (!RS.cust_shader && !(tr.viewParms.flags & VPF_DEPTHSHADOW)) {
                if (auto *film=R_ActorWeatherFinish(const_cast<trRefEntity_t *>(ent),shader,surfInfo->name))
                    R_AddDrawSurf((surfaceType_t *)newSurf,entityNum,film,RS.fogNum,0,R_IsPostRenderEntity(ent),0);
            }""")
        # Existing skins retain their authored specular path. The wet material
        # sends a distinct alpha generator to select the model's real light.
        replace(folder / "tr_shade.cpp", "uniformDataWriter.SetUniformInt(UNIFORM_ALPHAGEN, forceAlphaGen);",
                """// Dedicated wet plate specular uses the direction that lights this entity.
        const bool plateFilm=forceAlphaGen==AGEN_LIGHTING_SPECULAR && !strncmp(tess.shader->name,"st/weather/actor/plate",22);
        uniformDataWriter.SetUniformInt(UNIFORM_ALPHAGEN, plateFilm ? -int(AGEN_LIGHTING_SPECULAR) : forceAlphaGen);""")
        generic = folder / "glsl/generic.glsl"
        replace(generic, "if (u_AlphaGen == AGEN_LIGHTING_SPECULAR)", "if (abs(u_AlphaGen) == AGEN_LIGHTING_SPECULAR)")
        replace(generic, "vec3 lightDir = normalize(vec3(-960.0, 1980.0, 96.0) - position);",
                "vec3 lightDir = u_AlphaGen < 0 ? normalize(u_ModelLightDir) : normalize(vec3(-960.0, 1980.0, 96.0) - position);")
    else:
        anchor = "R_AddDrawSurf( (surfaceType_t *)newSurf, (shader_t *)shader, RS.fogNum, qfalse );"
        replace(ghoul, anchor, anchor + """
            if (!RS.cust_shader) {
                if (auto *film=R_ActorWeatherFinish(tr.currentEntity,shader,surfInfo->name))
                    R_AddDrawSurf((surfaceType_t *)newSurf,film,RS.fogNum,qfalse);
            }""")


def stage_world_receivers(folder, rend2):
    scene = folder / "tr_scene.cpp"
    # Cgame polygons remain fans. The renderer can also submit a culled
    # group of independent world triangles as one native draw surface.
    header = folder / "tr_local.h"
    replace(header, "\n} srfPoly_t;", "\n\tbool triangleList;\n} srfPoly_t;")
    replace(header, "\n} srfPoly_t;", "\n} srfPoly_t;\n#define ST_WEATHER_WORLD_RECEIVERS 1")
    replace(scene, "poly->surfaceType = SF_POLY;", "poly->surfaceType = SF_POLY;\n\t\tpoly->triangleList = false;")
    surface = folder / "tr_surface.cpp"
    replace(surface, "RB_CHECKOVERFLOW( p->numVerts, 3*(p->numVerts - 2) );",
            "RB_CHECKOVERFLOW( p->numVerts, p->triangleList ? p->numVerts : 3*(p->numVerts - 2) );")
    indices = "// generate fan indexes into the tess array"
    replace(surface, indices, """if (p->triangleList) {
        for (i = 0; i < p->numVerts; ++i)
            tess.indexes[tess.numIndexes++] = tess.numVertexes + i;
        tess.numVertexes = numv;
        return;
    }
    """ + indices)
    # Early benchmark staging defined this between the fog and weather
    # includes. Restore their canonical order for stage_local_weather.
    scene_text = scene.read_text()
    if "#define ST_WEATHER_WORLD_RECEIVERS\n" in scene_text:
        scene.write_text(scene_text.replace("#define ST_WEATHER_WORLD_RECEIVERS\n", ""), newline="\n")
    if rend2:
        anchor = "void R_AddPolygonSurfaces( const trRefdef_t *refdef ) {"
    else:
        anchor = "tr.shiftedEntityNum = tr.currentEntityNum << QSORT_REFENTITYNUM_SHIFT;"
    replace(scene, anchor, anchor + "\n\tstReceivers::submit();")


def stage_surface_cgame(tree):
    folder = Path(tree) / "codemp/cgame"
    players, events = folder / "cg_players.c", folder / "cg_event.c"
    copy(BASE / "compatibility/cg_surface_contact.inc", folder / "cg_surface_contact.inc")
    anchor = "static void CG_PlayerFootsteps( centity_t *cent, footstepType_t footStepType )"
    replace(players, anchor, '#include "cg_surface_contact.inc"\n\n' + anchor)
    replace(players, anchor+"\n{", anchor+"""\n{
    ST_SurfaceFootEvent(cent,(footStepType==FOOTSTEP_R || footStepType==FOOTSTEP_HEAVY_R) ? 1 : 0,qtrue);""")
    header = folder / "cg_local.h"
    anchor = "void CG_EntityEvent("
    # Some generations put a tab between the declaration type and name.
    if "void ST_SurfaceFootEvent(" not in header.read_text():
        common = '#include "cg_local.h"'
        replace(events, common, common + """
void ST_SurfaceFootEvent(centity_t *cent,int side,qboolean animation);
void ST_SurfaceImpact(const vec3_t point);""")
    for event in ("EV_FOOTSTEP", "EV_FOOTSTEP_METAL", "EV_FOOTSPLASH", "EV_FOOTWADE"):
        anchor = f'DEBUGNAME("{event}");'
        replace(events, anchor, anchor+"\n        ST_SurfaceFootEvent(cent,0,qfalse);")
    for event in ("EV_MISSILE_MISS", "EV_MISSILE_MISS_METAL"):
        anchor=f'DEBUGNAME("{event}");'
        replace(events, anchor, anchor+"\n        ST_SurfaceImpact(position);")
