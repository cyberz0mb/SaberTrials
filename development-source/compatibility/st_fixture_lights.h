#pragma once

struct stFixtureLight_t {
    vec3_t origin, normal, color;
    float radius;
};

extern cvar_t *r_stLampLights, *r_stLampReach, *r_stLampShadows, *r_stModelPixelLight;
extern cvar_t *r_stSunShadowQuality, *r_stShadowDistance;
void R_STRegisterFixtureLighting();
int R_STFixtureLights(const stFixtureLight_t **lights);
bool R_STFFA3Lighting();
float R_STLampReach();
bool R_STLampsEnabled();
bool R_STLampShadowsEnabled();
bool R_STModelPixelLightEnabled();
float R_STIndirectLight();
float R_STEmissionStrength();
float R_STAmbientFill();
float R_STSunBrightness();
float R_STShadowSoftness();
float R_STShadowDistance();
bool R_STActorSunShadows();
bool R_STWorldSunShadows();
bool R_STRayBounceEnabled();

