"""Stage the same client precipitation and blade contact code on Rend2 and Vulkan."""
from pathlib import Path
import shutil


OVERLAY = Path(__file__).resolve().parents[1] / "development-source/compatibility/tr_local_weather.inc"


def edit(path, replacements):
    original = path.read_text()
    source = original
    for old, new in replacements:
        if new in source:
            continue
        if source.count(old) != 1:
            raise ValueError(f"Unexpected source in {path.name} around {old!r}")
        source = source.replace(old, new)
    if source != original:
        path.write_text(source)


def stage_local_weather(tree):
    from stage_weather_efx import renderers
    renderers(tree)
    directory = tree / "codemp/rd-rend2"
    weather = directory / "tr_weather.cpp"
    source = weather.read_text()
    # Accept the earlier Rend2-only map-load implementation as well as the
    # original engine checkpoint. Restore native map commands and resources.
    if '#include "tr_local_weather.inc"' in source:
        for old, new in (
            ('#include "tr_local_weather.inc"\n', ''),
            ('\tR_RegisterLocalWeather();\n', ''),
            ('\tR_SetupLocalWeather();\n', ''),
            ('static void R_ApplyWeatherCommand(const char *command)', 'void RE_WorldEffectCommand(const char *command)'),
            ('stWeatherMode->integer >= 2 ? ws.particleCount : (int)(maxParticleCount * (float)mapExtentZ / CHUNK_EXTENDS)',
             '(int)(maxParticleCount * mapExtentZ / CHUNK_EXTENDS)'),
        ):
            if source.count(old) != 1:
                raise ValueError(f"Unexpected earlier Rend2 weather patch around {old!r}")
            source = source.replace(old, new)
        weather.write_text(source)
    edit(weather, (
        ('const int PARTICLE_COUNT = (int)(maxParticleCount * mapExtentZ / CHUNK_EXTENDS);',
         'const int PARTICLE_COUNT = Q_max(ws.particleCount, (int)(maxParticleCount * (float)mapExtentZ / CHUNK_EXTENDS));'),
    ))
    if "if (!tr.weatherSystem) return;" not in weather.read_text().split("void RE_WorldEffectCommand(const char *command)",1)[1][:190]:
        edit(weather, (('void RE_WorldEffectCommand(const char *command)\n{',
             'void RE_WorldEffectCommand(const char *command)\n{\n\tif (!tr.weatherSystem) return;'),))
    if "int R_MapRainMode()" not in weather.read_text():
        edit(weather, (('void R_AddWeatherSurfaces()\n{', '''int R_MapRainMode() {
    if (!tr.weatherSystem) return 0;
    const auto &rain = tr.weatherSystem->weatherSlots[WEATHER_RAIN];
    return !rain.active ? 0 : rain.particleCount <= 1000 ? 2 : 3;
}

void R_AddWeatherSurfaces()
{
    if (R_LocalWeatherMode() != 0) return;'''),))
    vulkan = tree / "codemp/rd-vulkan"
    world_effects = vulkan / "tr_WorldEffects.cpp"
    if "int R_MapRainMode()" not in world_effects.read_text():
        edit(world_effects, (('void RB_RenderWorldEffects(void)\n{', '''int R_MapRainMode() {
    for (int i = 0; i < mParticleClouds.size(); ++i) {
        const auto &cloud = mParticleClouds[i];
        // Snow and dust are also tagged as water in the original engine.
        if (cloud.mWaterParticles && cloud.mOrientWithVelocity) return cloud.mParticleCount <= 500 ? 2 : 3;
    }
    return 0;
}

void RB_RenderWorldEffects(void)
{
    if (R_LocalWeatherMode() != 0) return;'''),))
    edit(world_effects, (
        ('bool R_IsRaining()\n{', '''bool R_IsRaining()
{
    const int local = R_LocalWeatherMode();
    if (local != 0) return local == 2 || local == 3;'''),
    ))
    edit(directory / 'tr_bsp.cpp', (('tr.world = world;\n\n\tR_InitWeatherForMap();',
                                    'tr.world = world;\n\tR_LocalWeatherMapLoaded();\n\n\tR_InitWeatherForMap();'),))
    vulkan_bsp = vulkan / 'tr_bsp.cpp'
    if 'R_LocalWeatherMapLoaded();' not in vulkan_bsp.read_text():
        edit(vulkan_bsp, (('tr.world = &worldData;', 'tr.world = &worldData;\n\t\tR_LocalWeatherMapLoaded();'),))
    declarations = '''void R_RegisterLocalWeather();
void R_LocalWeatherMapLoaded();
int R_LocalWeatherMode();
int R_MapRainMode();
const char *R_LocalWeatherShader(const char *name);
'''
    overlay = OVERLAY.read_bytes()
    for directory in (directory, vulkan):
        deployed = directory / OVERLAY.name
        if not deployed.exists() or deployed.read_bytes() != overlay:
            deployed.write_bytes(overlay)
        edit(directory / 'tr_local.h', (('void RE_ClearScene( void );', declarations + 'void RE_ClearScene( void );'),))
        edit(directory / 'tr_init.cpp', (('void R_Register( void )\n{', 'void R_Register( void )\n{\n\tR_RegisterLocalWeather();'),))
        find = 'static const char *FindShaderInShaderText( const char *shadername ) {'
        edit(directory / 'tr_shader.cpp', ((find, find + '''
    if (!Q_stricmpn(shadername, "st/weather/", 11)) {
        const char *builtin = R_LocalWeatherShader(shadername);
        if (builtin) return builtin;
    }'''),))
        # Both frontends set the scene's entity window and add decals before
        # snapshotting the polygons, including the mini-refentity saber path.
        next_frame = 'void R_InitNextFrame( void ) {'
        polygons = 'tr.refdef.numPolys = r_numpolys - r_firstScenePoly;'
        scene = directory / 'tr_scene.cpp'
        weather_include = '#include "tr_local_weather.inc"'
        if weather_include not in scene.read_text():
            edit(scene, ((next_frame, weather_include + '\n\n' + next_frame),))
        if 'R_AddLocalWeather(fd);' not in scene.read_text():
            edit(scene, ((polygons, 'R_AddLocalWeather(fd);\n\t' + polygons),))
    stage_weather_materials(tree)
    from renderer_daylight import stage_daylight
    stage_daylight(tree)
    from renderer_surfaces import stage_surface_renderer
    stage_surface_renderer(tree)


def stage_weather_materials(tree):
    rend2 = tree / "codemp/rd-rend2"
    vulkan = tree / "codemp/rd-vulkan"
    for folder, filename, create in (
        (rend2, "tr_image.cpp", "R_CreateImage(name, pixels, STWeatherMaskSize, STWeatherMaskSize, type, flags, 0)"),
        (vulkan, "vk_image.cpp", "R_CreateImage(name, pixels, STWeatherMaskSize, STWeatherMaskSize, flags)"),
    ):
        masks = OVERLAY.with_name("st_weather_masks.h")
        for include in (masks, OVERLAY.with_name("st_atmospheric_fog.inc"), OVERLAY.with_name("st_fog_map_lights.inc"),
                        OVERLAY.parent.parent / "setup/st_setup_preview_scene.h"):
            dest = folder / include.name
            if not dest.exists() or dest.read_bytes() != include.read_bytes():
                shutil.copyfile(include, dest)
        load = "R_LoadImage(name, &pic, &width, &height);"
        edit(folder / filename, (
            ('#include "tr_local.h"', '#include "tr_local.h"\n#include "st_weather_masks.h"'),
            (load, '''if (!Q_stricmpn(name, "gfx/stweather/", 14)) {
            byte pixels[4 * STWeatherMaskSize * STWeatherMaskSize];
            if (ST_FillWeatherMask(name, pixels)) return ''' + create + ''';
        }
        ''' + load),
        ))
        declarations = folder / "tr_local.h"
        if "bool R_MapHasSnow();" not in declarations.read_text():
            edit(declarations, (("void R_RegisterLocalWeather();", "bool R_MapHasSnow();\nvoid R_RegisterLocalWeather();"),))
        local = '#include "tr_local_weather.inc"'
        fog = ('#define ST_WEATHER_REND2\n' if folder == rend2 else '') + '#include "st_fog_map_lights.inc"\n'
        edit(folder / "tr_scene.cpp", ((local, fog + local),))
    edit(rend2 / "tr_weather.cpp", (("int R_MapRainMode() {", '''bool R_MapHasSnow() {
    return tr.weatherSystem && tr.weatherSystem->weatherSlots[WEATHER_SNOW].active;
}

int R_MapRainMode() {'''),))
    edit(vulkan / "tr_WorldEffects.cpp", (
        ("bool\t\tmWaterParticles;", "bool mSnowParticles;\n\tbool\t\tmWaterParticles;"),
        ("mWaterParticles\t\t= false;", "mSnowParticles = false;\n\t\tmWaterParticles\t\t= false;"),
        ('nCloud.Initialize(1000, "gfx/effects/snowflake1.bmp");',
         'nCloud.Initialize(1000, "gfx/stweather/native_flake");\n\t\tnCloud.mSnowParticles = true;'),
        ("int R_MapRainMode() {", '''bool R_MapHasSnow() {
    for (int i = 0; i < mParticleClouds.size(); ++i)
        if (mParticleClouds[i].mSnowParticles) return true;
    return false;
}

int R_MapRainMode() {'''),
    ))
    # Preserve the map's authored colour, wind and rain intensity in its native pass.
    # Quads give the Vulkan mask its full UV range, including both soft edges.
    for path, changes in (
        (vulkan / "tr_WorldEffects.cpp", [
            ('"gfx/world/rain.jpg", 3)', '"gfx/stweather/native_drop", 4)', 4),
            ("nCloud.mHeight\t\t= 80.0f;", "nCloud.mHeight\t\t= 12.0f;", 4),
        ]),
        (rend2 / "tr_weather.cpp", [
            ('R_FindImageFile("gfx/world/rain.jpg", type, flags)', 'R_FindImageFile("gfx/stweather/native_drop", type, flags)', 3),
            ('R_FindImageFile("gfx/world/rain", type, flags)', 'R_FindImageFile("gfx/stweather/native_drop", type, flags)', 1),
            ('R_FindImageFile("gfx/effects/snowflake1", type, flags)', 'R_FindImageFile("gfx/stweather/native_flake", type, flags)', 1),
        ]),
    ):
        source = path.read_text()
        for old, new, expected in changes:
            if old in source:
                if source.count(old) != expected:
                    raise ValueError(f"Unexpected number of weather material references in {path.name}")
                source = source.replace(old, new)
            elif new not in source:
                raise ValueError(f"Missing weather material in {path.name}")
        if source != path.read_text():
            path.write_text(source)
    source = OVERLAY.parents[1] / "vulkan/cl_st_renderer.inc"
    dest = tree / "codemp/client/cl_st_renderer.inc"
    if not dest.exists() or dest.read_bytes() != source.read_bytes():
        shutil.copyfile(source, dest)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', type=Path)
    stage_local_weather(parser.parse_args().engine)
