// The low-cost model setting samples direct light at the entity's lighting
// origin. Keep the original baked grid contributions and its ambient floor.
static void R_STFixtureEntitySample(const trRefdef_t *scene, trRefEntity_t *entity,
                                    const vec3_t point, vec3_t weightedDirection)
{
    if (!scene->stFixtureLightMask || R_STModelPixelLightEnabled() || entity->e.reType != RT_MODEL)
        return;
    const model_t *model = R_GetModelByHandle(entity->e.hModel);
    if (model && model->type == MOD_BRUSH)
        return;
    for (int i = 0; i < scene->num_dlights; ++i) {
        const dlight_t &light = scene->dlights[i];
        if (!light.stFixture)
            continue;
        vec3_t towardLight;
        VectorSubtract(light.origin, point, towardLight);
        const float distance = VectorNormalize(towardLight);
        const float x = (distance * distance) / (light.radius * light.radius);
        if (x >= 1.f)
            continue;
        float weight = (1.f - x) * (1.f - x) / (1.f + 1.35f * x);
        if (DotProduct(light.stFixtureNormal, light.stFixtureNormal) > .25f) {
            const float cosine = -DotProduct(towardLight, light.stFixtureNormal);
            const float t = Com_Clamp(0.f, 1.f, (cosine + .55f) / .90f);
            weight *= t * t * (3.f - 2.f * t);
        }
        if (weight <= .001f)
            continue;
        if (R_STLampShadowsEnabled()) {
            trace_t hit = {};
            ri.CM_BoxTrace(&hit, light.origin, point, vec3_origin, vec3_origin, 0,
                           CONTENTS_SOLID | CONTENTS_TERRAIN, 0);
            if (hit.startsolid || hit.allsolid || hit.fraction < 1.f)
                continue;
        }
        const float amount = 255.f * weight;
        VectorMA(entity->ambientLight, amount * .09f * R_STIndirectLight(), light.color, entity->ambientLight);
        VectorMA(entity->directedLight, amount, light.color, entity->directedLight);
        VectorMA(weightedDirection, amount * VectorLength(light.color), towardLight, weightedDirection);
    }
}
