// Only an existing light emitted by cgame for a visible blade can be widened.
// Its RGB, jitter and all light-disable choices stay with the original emitter.
static void R_SoftenSaberLights(const refdef_t &view) {
    // The blade is a local emitter, including indoors and on unmodified maps.
    if (!r_dynamiclight->integer || !tr.refdef.num_dlights ||
        (view.rdflags & (RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_AUTOMAP | RDF_HYPERSPACE))) return;
#ifdef ST_WEATHER_REND2
    if (r_vertexLight->integer) return;
    const float radiusScale = 1.f;
#else
    if (r_dlightMode->integer != 2) return;
    const float radiusScale = r_dlightScale->value;
#endif
    for (int e = 0; e < tr.refdef.num_entities; ++e) {
        const auto &blade = tr.refdef.entities[e].e;
        if (blade.reType != RT_SABER_GLOW || !(blade.saberLength >= .5f && blade.saberLength <= 512.f)) continue;
        vec3_t midpoint;
        VectorMA(blade.origin, .5f * blade.saberLength, blade.axis[0], midpoint);
        // Retail uses length * 1.4 plus up to three units of flicker. Custom
        // crystals use the same midpoint/radius with no flicker.
        const float expected = 1.4f * blade.saberLength * radiusScale;
        for (int i = 0; i < tr.refdef.num_dlights; ++i) {
            auto &light = tr.refdef.dlights[i];
            if (light.stSaberSpill || light.additive || light.radius < expected - .06f ||
                light.radius > expected + 3.06f * radiusScale || DistanceSquared(light.origin, midpoint) > .0625f) continue;
            light.stSaberSpill = true;
            // With the default Vulkan scale a 40-unit blade used to light only
            // 45 units, often ending above the floor. Keep the peak and soften
            // the edge instead of raising the exposure of the whole scene.
            light.radius += Q_min(1.42f * light.radius, 88.f * radiusScale);
            break;
        }
    }
}
