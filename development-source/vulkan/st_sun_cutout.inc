// Alpha coverage for stationary BSP shadow casters. Keep only one small alpha
// plane per material image in this world. Opaque surfaces do not allocate UVs.
struct SunCutout {
    int width = 0, height = 0;
    bool clamp = false;
    std::vector<byte> alpha;
};
struct SunTexcoords { vec2_t st[3]; };
std::unordered_map<const image_t *, SunCutout> sunCutouts;
std::vector<SunTexcoords> sunCutoutCoords;
size_t sunCutoutBytes = 0;

void ClearSunCutouts() {
    sunCutouts.clear();
    sunCutoutCoords.clear();
    sunCutoutBytes = 0;
}

const SunCutout *GetSunCutout(const shaderStage_t &stage) {
    const auto &bundle = stage.bundle[0];
    const auto *image = bundle.image[0];
    if (!image || !image->imgName || image->imgName[0] == '*' || bundle.isLightmap ||
        bundle.isVideoMap || bundle.isScreenMap || bundle.numImageAnimations > 1 ||
        bundle.numTexMods || bundle.tcGen != TCGEN_TEXTURE ||
        (bundle.alphaGen != AGEN_SKIP && bundle.alphaGen != AGEN_IDENTITY)) return nullptr;

    auto slot = sunCutouts.emplace(image, SunCutout{});
    auto &mask = slot.first->second;
    if (slot.second) {
        constexpr int maxSide = 256;
        constexpr size_t budget = 8 * 1024 * 1024;
        if (sunCutoutBytes >= budget) return nullptr;
        byte *rgba = nullptr;
        int w = 0, h = 0;
        R_LoadImage(image->imgName, &rgba, &w, &h);
        if (rgba) {
            if (w > 0 && h > 0) {
                mask.width = std::min(w, maxSide);
                mask.height = std::min(h, maxSide);
                size_t size = size_t(mask.width) * mask.height;
                if (size <= budget - sunCutoutBytes) {
                    mask.clamp = (image->flags & IMGFLAG_CLAMPTOEDGE) != 0;
                    mask.alpha.resize(size);
                    // Average the source footprint to preserve thin metal bars
                    // when a high-resolution leaf or grate is minified.
                    for (int y = 0; y < mask.height; ++y) for (int x = 0; x < mask.width; ++x) {
                        const int x0 = x * w / mask.width, x1 = (x+1) * w / mask.width;
                        const int y0 = y * h / mask.height, y1 = (y+1) * h / mask.height;
                        unsigned long long sum = 0;
                        for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i)
                            sum += rgba[4 * (size_t(j) * w + i) + 3];
                        mask.alpha[y * mask.width + x] = byte(sum / ((x1-x0) * (y1-y0)));
                    }
                    sunCutoutBytes += size;
                }
            }
            ri.Z_Free(rgba);
        }
    }
    return mask.alpha.empty() ? nullptr : &mask;
}

bool SunCutoutCasts(const SunCutout &mask, uint32_t test, const SunTexcoords &uv, float u, float v) {
    int pos[2], next[2];
    float frac[2];
    for (int i = 0; i < 2; ++i) {
        float coord = uv.st[0][i] + u*(uv.st[1][i]-uv.st[0][i]) + v*(uv.st[2][i]-uv.st[0][i]);
        const int len = i ? mask.height : mask.width;
        coord = mask.clamp ? Com_Clamp(0.f, 1.f, coord) : coord - std::floor(coord);
        const float sample = coord * len - 0.5f;
        const int base = int(std::floor(sample));
        frac[i] = sample - base;
        pos[i] = base < 0 ? (mask.clamp ? 0 : len-1) : base;
        next[i] = base+1 >= len ? (mask.clamp ? len-1 : 0) : base+1;
    }
    const byte *r0 = mask.alpha.data() + pos[1] * mask.width;
    const byte *r1 = mask.alpha.data() + next[1] * mask.width;
    const float a0 = r0[pos[0]] + frac[0] * (r0[next[0]] - r0[pos[0]]);
    const float a1 = r1[pos[0]] + frac[0] * (r1[next[0]] - r1[pos[0]]);
    const float alpha = a0 + frac[1] * (a1 - a0);
    switch (test) {
    case GLS_ATEST_GT_0:  return alpha > 0.f;
    case GLS_ATEST_LT_80: return alpha < 127.5f;
    case GLS_ATEST_GE_80: return alpha >= 127.5f;
    case GLS_ATEST_GE_C0: return alpha >= 191.25f;
    default: return false;
    }
}
