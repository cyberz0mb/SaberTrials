// The stock Tatooine sky contains a photographed sun. Supply a second top face
// for Fixed and Cycle so the light source can travel across the original sky.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

static bool ST_IsStockDesertSky(const char *name, int width, int height) {
    if (width != 1024 || height != 1024 || Q_stricmp(name, "textures/skies/desert_up"))
        return false;

    // R_LoadImage resolves an extensionless sky face to JPG first. Verify that
    // exact file before using its coordinates. Replacement art keeps its sky.
    void *file = nullptr;
    const int size = ri.FS_ReadFile("textures/skies/desert_up.jpg", &file);
    if (!file) return false;
    std::uint32_t hash = 2166136261u;
    if (size == 30503) {
        const auto *bytes = static_cast<const byte *>(file);
        for (int i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    }
    ri.FS_FreeFile(file);
    return size == 30503 && hash == 0x6a1162b4u;
}

template<typename CreateImage>
static image_t *ST_CreateDaylightSky(const char *name, const byte *pixels, int width, int height,
                                    CreateImage createImage) {
    if (!ST_IsStockDesertSky(name, width, height)) return nullptr;

    constexpr int cx = 581, cy = 520, radius = 169, samples = 48;
    struct RingSample { float x, y; const byte *color; };
    RingSample ring[samples];
    for (int i = 0; i < samples; ++i) {
        const float angle = 6.28318531f * i / samples;
        const float x = std::cos(angle), y = std::sin(angle);
        const int sx = cx + (int)std::lround(radius * x);
        const int sy = cy + (int)std::lround(radius * y);
        ring[i] = {x, y, &pixels[4 * (sy * width + sx)]};
    }

    std::vector<byte> sky(pixels, pixels + 4 * width * height);
    for (int y = cy - radius; y <= cy + radius; ++y) {
        for (int x = cx - radius; x <= cx + radius; ++x) {
            const float u = (x - cx) / (float)radius, v = (y - cy) / (float)radius;
            const float r2 = u * u + v * v;
            if (r2 >= 1.f) continue;

            // Harmonic interpolation matches the surrounding blue and cloud
            // colours around the full circumference, including the wispy edge.
            float total = 0.f, rgb[3] = {};
            for (const auto &sample : ring) {
                const float dx = u - sample.x, dy = v - sample.y;
                const float weight = 1.f / (dx * dx + dy * dy + .00001f);
                total += weight;
                for (int c = 0; c < 3; ++c) rgb[c] += weight * sample.color[c];
            }
            float fill = Com_Clamp(0.f, 1.f, (1.f - std::sqrt(r2)) * 5.f);
            fill *= fill * (3.f - 2.f * fill);
            byte *dst = &sky[4 * (y * width + x)];
            for (int c = 0; c < 3; ++c)
                dst[c] = (byte)std::lround(dst[c] + fill * (rgb[c] / total - dst[c]));
        }
    }
    return createImage(sky.data());
}
