// Preserve the game's submitted lights and add the strongest nearby map fixtures
// to a private array for this scene. HUD scenes can follow the world in a frame.
static void R_STAddFixtureLights(const refdef_t &view)
{
    tr.refdef.stFixtureLightMask = 0;
    if (!tr.world || !R_STLampsEnabled() || !r_dynamiclight->integer ||
        (view.rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP | RDF_HYPERSPACE)))
        return;

    const float reach = R_STLampReach() * .25f;
    const float emission = R_STEmissionStrength();
    const int budget = Q_min(MAX_ST_FIXTURE_LIGHTS, MAX_DLIGHTS - tr.refdef.num_dlights);
    if (reach <= 0.f || emission <= 0.f || budget <= 0)
        return;
    const stFixtureLight_t *fixtures = nullptr;
    const int count = R_STFixtureLights(&fixtures);
    if (!count)
        return;

    const byte *vis = nullptr;
    if (tr.world->vis) {
        const int cluster = ri.CM_LeafCluster(ri.CM_PointLeafnum(view.vieworg));
        if (cluster >= 0 && cluster < tr.world->numClusters)
            vis = tr.world->vis + cluster * tr.world->clusterBytes;
    }

    struct Candidate {
        const stFixtureLight_t *source;
        float score;
        float fade;
    };
    Candidate selected[MAX_ST_FIXTURE_LIGHTS] = {};
    for (int i = 0; i < count; ++i) {
        const stFixtureLight_t &fixture = fixtures[i];
        const float radius = fixture.radius * reach;
        const float distanceSquared = DistanceSquared(view.vieworg, fixture.origin);
        const float cutoff = radius + 960.f;
        if (radius <= 2.f || distanceSquared >= cutoff * cutoff)
            continue;
        if (vis && distanceSquared > radius * radius) {
            const int cluster = ri.CM_LeafCluster(ri.CM_PointLeafnum(fixture.origin));
            if (cluster >= 0 && cluster < tr.world->numClusters && !(vis[cluster >> 3] & (1 << (cluster & 7))))
                continue;
        }
        const float distance = sqrtf(distanceSquared);
        const float fade = Com_Clamp(0.f, 1.f, (cutoff - distance) / 240.f);
        const float power = Q_max(fixture.color[0], Q_max(fixture.color[1], fixture.color[2]));
        Candidate candidate = {&fixture, fade * power * radius / (radius + distance), fade};
        for (int j = 0; j < budget; ++j) {
            if (candidate.score > selected[j].score) {
                const Candidate displaced = selected[j];
                selected[j] = candidate;
                candidate = displaced;
            }
        }
    }
    if (!selected[0].source)
        return;

    const int gameLights = tr.refdef.num_dlights;
    dlight_t *scene = backEndData->stFixtureSceneLights;
    Com_Memcpy(scene, tr.refdef.dlights, gameLights * sizeof(*scene));
    tr.refdef.dlights = scene;
    const int slots = R_STPointShadowSlots();
    bool occupied[MAX_DLIGHTS] = {};
    for (int i = 0; i < gameLights && r_dlightMode->integer >= 2; ++i)
        occupied[i] = true;

    // Preserve the assignment of a visible fixture as the camera moves. A newly
    // selected light can reuse the depth storage of one that left the selection.
    int assigned[MAX_ST_FIXTURE_LIGHTS];
    for (int i = 0; i < budget; ++i) {
        assigned[i] = -1;
        if (!selected[i].source || !R_STLampShadowsEnabled())
            continue;
        for (int slot = slots - 1; slot >= 0; --slot) {
            const auto &cache = tr.stFixtureShadowCache[slot];
            if (!occupied[slot] && cache.radius > 0.f && VectorCompare(cache.origin, selected[i].source->origin)) {
                assigned[i] = slot;
                occupied[slot] = true;
                break;
            }
        }
    }
    for (int i = 0; i < budget && selected[i].source; ++i) {
        if (assigned[i] < 0 && R_STLampShadowsEnabled()) {
            for (int slot = slots - 1; slot >= 0; --slot) {
                if (!occupied[slot]) {
                    assigned[i] = slot;
                    occupied[slot] = true;
                    break;
                }
            }
        }
        const stFixtureLight_t &source = *selected[i].source;
        const int index = tr.refdef.num_dlights++;
        dlight_t &light = scene[index];
        light = {};
        VectorCopy(source.origin, light.origin);
        VectorCopy(source.normal, light.stFixtureNormal);
        VectorScale(source.color, selected[i].fade * emission, light.color);
        light.radius = source.radius * reach;
        light.stFixture = true;
        light.stFixtureSlot = assigned[i];
        tr.refdef.stFixtureLightMask |= 1u << index;
    }
}
