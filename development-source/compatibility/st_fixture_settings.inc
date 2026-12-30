cvar_t *r_stLampLights, *r_stLampReach, *r_stLampShadows, *r_stModelPixelLight;
cvar_t *r_stSunShadowQuality, *r_stShadowDistance;
namespace {
struct STLightSetting {
    cvar_t *saved = nullptr, *preview = nullptr;
    void bind(const char *name, const char *draft, const char *initial, float lo, float hi, qboolean integer, const char *help) {
        saved = ri.Cvar_Get(name, initial, CVAR_ARCHIVE, help);
        ri.Cvar_CheckRange(saved, lo, hi, integer);
        preview = ri.Cvar_Get(draft, "-1", CVAR_ROM | CVAR_TEMP | CVAR_INTERNAL, "Temporary lighting preview");
        ri.Cvar_CheckRange(preview, -1, hi, integer);
    }
    float value() const { return preview->value >= 0.f ? preview->value : saved->value; }
};
STLightSetting lamps, reach, lampShadows, modelPixels, bounce, indirect, softness, actorSun;
STLightSetting sunBrightness, ambientFill, emissionPower;
#ifndef ST_FIXTURE_REND2
STLightSetting shadowDistance, worldSun, rayBounce;
#endif
}
void R_STRegisterFixtureLighting() {
    lamps.bind("r_stLampLights","st_setupLampLightsPreview","1",0,1,qtrue,"Let map fixtures light nearby surfaces");
    reach.bind("r_stLampReach","st_setupLampReachPreview","4",0,8,qfalse,"Reach of light cast by map fixtures");
    lampShadows.bind("r_stLampShadows","st_setupLampShadowsPreview","1",0,1,qtrue,"Let nearby fixtures cast shadows");
    modelPixels.bind("r_stModelPixelLight","st_setupModelPixelLightPreview","1",0,1,qtrue,"Light model pixels from nearby fixtures");
    bounce.bind("r_stBouncedLight","st_setupBouncedLightPreview","1",0,1,qtrue,"Preserve baked indirect fill and local reflected lamplight");
    indirect.bind("r_stIndirectLight","st_setupIndirectLightPreview","1",0,2,qfalse,"Strength of indirect lamp and actor lighting");
    softness.bind("r_stShadowSoftness","st_setupShadowSoftnessPreview","75",0,100,qfalse,"Softness of filtered sunlight shadows");
    actorSun.bind("r_stActorSunShadows","st_setupActorSunShadowsPreview","1",0,1,qtrue,"Cast sunlight shadows from characters");
    sunBrightness.bind("r_stSunBrightness","st_setupSunBrightnessPreview","1",0,2,qfalse,"Brightness of the local sun");
    ambientFill.bind("r_stAmbientFill","st_setupAmbientFillPreview",".025",0,.2f,qfalse,"Minimum ambient fill for world-lit characters");
    emissionPower.bind("r_stEmissionLight","st_setupEmissionLightPreview","1",0,2,qfalse,"Brightness of light cast by emissive map fixtures");
#ifndef ST_FIXTURE_REND2
    rayBounce.bind("r_stRayBounce","st_setupRayBouncePreview","1",0,1,qtrue,"Ray-traced diffuse interreflection on mp/ffa3");
    ri.Cvar_Get("r_stRayHardware","1",CVAR_ARCHIVE,"Use hardware ray queries on a compatible Vulkan device");
    ri.Cvar_Get("r_stRayVerify","0",CVAR_TEMP,"Compare hardware ray hit distances with CPU geometry during development");
    shadowDistance.bind("r_stShadowDistance","st_setupShadowDistancePreview","1536",768,3072,qfalse,"Range of detailed sun shadows in world units");
    worldSun.bind("r_stWorldSunShadows","st_setupWorldSunShadowsPreview","1",0,1,qtrue,"Cast sunlight shadows from map geometry");
    r_stSunShadowQuality = ri.Cvar_Get("r_stSunShadowQuality","1",CVAR_ARCHIVE | CVAR_LATCH,"Sun shadow texture resolution");
    ri.Cvar_CheckRange(r_stSunShadowQuality,0,3,qtrue);
    r_stShadowDistance = shadowDistance.saved;
#endif
    r_stLampLights = lamps.saved; r_stLampReach = reach.saved;
    r_stLampShadows = lampShadows.saved; r_stModelPixelLight = modelPixels.saved;
}
float R_STLampReach() { return reach.value(); }
bool R_STLampsEnabled() { return lamps.value() != 0.f; }
bool R_STLampShadowsEnabled() { return lampShadows.value() != 0.f; }
bool R_STModelPixelLightEnabled() { return modelPixels.value() != 0.f; }
float R_STIndirectLight() { return bounce.value() > 0.f ? indirect.value() : 0.f; }
float R_STEmissionStrength() { return emissionPower.value(); }
float R_STSunBrightness() { return sunBrightness.value(); }
float R_STAmbientFill() { return ambientFill.value(); }
float R_STShadowSoftness() { return softness.value() * .01f; }
bool R_STActorSunShadows() { return actorSun.value() != 0.f; }
#ifndef ST_FIXTURE_REND2
bool R_STRayBounceEnabled() { return rayBounce.value() > 0.f && R_STIndirectLight() > 0.f; }
float R_STShadowDistance() { return shadowDistance.value(); }
bool R_STWorldSunShadows() { return worldSun.value() != 0.f; }
#endif

