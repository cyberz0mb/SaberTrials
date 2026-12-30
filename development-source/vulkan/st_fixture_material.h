#ifndef ST_FIXTURE_MATERIAL_H
#define ST_FIXTURE_MATERIAL_H

// The original opaque pass supplies depth, including animated poses and alpha
// coverage. Sample its diffuse image independently of baked light and emission.
static const textureBundle_t *ST_FixtureMaterial(const shader_t *shader) {
    if (!shader || shader->isSky || shader->useDistortion || shader->numDeforms ||
        (shader->sort != SS_OPAQUE && shader->sort != SS_SEE_THROUGH)) return nullptr;
    auto usable = [](const textureBundle_t &b) {
        return b.image[0] && !b.isLightmap && !b.isVideoMap && !b.isScreenMap && !b.glow &&
               b.tcGen == TCGEN_TEXTURE && !b.numTexMods;
    };
    if (shader->lightingStage >= 0 && shader->stages[shader->lightingStage]) {
        const auto &b = shader->stages[shader->lightingStage]->bundle[shader->lightingBundle];
        if (usable(b)) return &b;
    }
    for (int i = 0; i < shader->numUnfoggedPasses && shader->stages[i]; ++i) {
        const auto &stage = *shader->stages[i];
        if ((stage.stateBits & GLS_BLEND_BITS) == (GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE)) continue;
        for (int k = 0; k < stage.numTexBundles; ++k)
            if (usable(stage.bundle[k])) return &stage.bundle[k];
    }
    return nullptr;
}

static int ST_FixtureAlphaTest(unsigned bits) {
    switch (bits & GLS_ATEST_BITS) {
    case GLS_ATEST_GT_0:  return 1;
    case GLS_ATEST_LT_80: return 2;
    case GLS_ATEST_GE_80: return 3;
    case GLS_ATEST_GE_C0: return 4;
    default: return 0;
    }
}
#endif
