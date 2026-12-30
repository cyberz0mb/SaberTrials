// Inspect the authored passes before multitexture, vertex-light or material collapsing.
static void ST_FindFixtureMaterial(shader_t &material, const shaderStage_t *passes) {
    if (material.isSky || material.numDeforms || (material.surfaceFlags & (SURF_SKY | SURF_NODRAW))) return;
    bool hasLightmap = false;
    for (int i = 0; i < MAX_SHADER_STAGES && passes[i].active; ++i)
        hasLightmap |= passes[i].bundle[0].isLightmap != 0;
    int best = 0;
    for (int i = 0; i < MAX_SHADER_STAGES && passes[i].active; ++i) {
        const auto &stage = passes[i];
        const auto &layer = stage.bundle[0];
        const auto *image = layer.image[0];
        if (!image || !image->imgName[0] || image->imgName[0] == '*' || layer.isLightmap ||
            layer.isVideoMap || layer.numTexMods || layer.numImageAnimations > 1 ||
            (layer.tcGen != TCGEN_TEXTURE && layer.tcGen != TCGEN_BAD)) continue;
        const unsigned blend = stage.stateBits & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS);
        const bool additive = blend == (GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE) ||
                              blend == (GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ONE);
        // A luminous overlay on a baked surface is also used by older maps
        // whose author omitted the optional "glow" marker.
        const int priority = additive && (stage.glow || hasLightmap || material.stFixtureRadiant) ? 3 :
                             stage.glow ? 2 : material.stFixtureRadiant && !best ? 1 : 0;
        if (priority <= best) continue;
#ifdef ST_FIXTURE_REND2
        const auto &generation = stage;
        const float constantScale = 1.f;
#else
        const auto &generation = layer;
        const float constantScale = 1.f / 255.f;
#endif
        vec3_t tint = {1,1,1};
        if (generation.rgbGen == CGEN_CONST) {
            for (int k=0;k<3;++k) tint[k]=constantScale*generation.constantColor[k];
        } else if (generation.rgbGen == CGEN_WAVEFORM) {
            const float mean = Com_Clamp(.0f, 1.f, generation.rgbWave.base + .25f * std::fabs(generation.rgbWave.amplitude));
            VectorSet(tint, mean, mean, mean);
        } else if (generation.rgbGen == CGEN_LIGHTING_DIFFUSE || generation.rgbGen == CGEN_ONE_MINUS_ENTITY) continue;
        material.stLampImage = layer.image[0];
        VectorCopy(tint, material.stLampTint);
        best = priority;
    }
}

