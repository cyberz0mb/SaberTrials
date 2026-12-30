// Cube faces are ordered -X,+X,-Y,+Y,-Z,+Z in the native point shadow array.
// Refresh the faces that contain potentially moving models, and once more when
// a caster leaves. Empty rooms then reuse their rendered depths on later frames.
static unsigned R_STFixtureMovingFaces(const trRefdef_t &scene, const dlight_t &lamp)
{
    unsigned faces = 0;
    for (int i = 0; i < scene.num_entities && faces != 63; ++i) {
        const refEntity_t &e = scene.entities[i].e;
        if (e.reType != RT_MODEL || (e.renderfx & (RF_FIRST_PERSON | RF_DEPTHHACK | RF_NOSHADOW)))
            continue;
        vec3_t center;
        VectorCopy(e.origin, center);
        float radius;
        if (e.ghoul2) {
            const float scale = Q_max(fabsf(e.modelScale[0]), Q_max(fabsf(e.modelScale[1]), fabsf(e.modelScale[2])));
            radius = Q_max(e.radius, 80.f) * Q_max(scale, 1.f);
        } else {
            vec3_t mins, maxs, halfSize;
            R_ModelBounds(e.hModel, mins, maxs);
            for (int k = 0; k < 3; ++k) {
                VectorMA(center, (mins[k] + maxs[k]) * .5f, e.axis[k], center);
                halfSize[k] = (maxs[k] - mins[k]) * .5f * VectorLength(e.axis[k]);
            }
            radius = Q_max(16.f, Q_max(e.radius, VectorLength(halfSize)));
        }
        vec3_t delta;
        VectorSubtract(center, lamp.origin, delta);
        if (DotProduct(delta, delta) > (lamp.radius + radius) * (lamp.radius + radius))
            continue;
        for (int k = 0; k < 3; ++k) {
            const float across = Q_max(fabsf(delta[(k + 1) % 3]), fabsf(delta[(k + 2) % 3]));
            for (int side = 0; side < 2; ++side) {
                const float front = side ? delta[k] : -delta[k];
                if (front >= -radius && across <= front + 1.415f * radius)
                    faces |= 1u << (2 * k + side);
            }
        }
    }
    return faces;
}

static unsigned R_STPointShadowFaces(const trRefdef_t &scene, const dlight_t &light, int slot)
{
    auto &cache = tr.stFixtureShadowCache[slot];
    if (!light.stFixture) {
        cache.radius = 0.f;
        return 63;
    }
    const unsigned moving = R_STFixtureMovingFaces(scene, light);
    const bool reused = cache.radius == light.radius && VectorCompare(cache.origin, light.origin);
    const unsigned update = reused ? moving | cache.movingFaces : 63;
    VectorCopy(light.origin, cache.origin);
    cache.radius = light.radius;
    cache.movingFaces = moving;
    return update;
}
