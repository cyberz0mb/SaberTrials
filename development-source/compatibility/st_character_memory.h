#pragma once

// Limits apply only to new character materials. An unknown budget must not
// force reduced detail. The OS budget is available commit, not free RAM.
#include <cmath>
#include <cstddef>
#include <climits>

namespace st_character_memory {
constexpr unsigned long long MiB = 1024ull * 1024ull;
constexpr unsigned long long unknown = ~0ull;

inline int edgeLimit(unsigned long long commit, unsigned long long video) {
    // Leave room for a 4K source file, its decoded RGBA, and driver staging.
    if (commit < 256 * MiB) return 0;
    if (commit < 512 * MiB || video < 128 * MiB) return 256;
    if (commit < 1024 * MiB || video < 512 * MiB) return 512;
    if (commit < 2048 * MiB || video < 1024 * MiB) return 1024;
    if (commit < 4096 * MiB || video < 2048 * MiB) return 2048;
    return INT_MAX;
}

// Average each footprint into the front of the caller's disposable RGBA
// buffer. The write cursor never passes the first unread pixel. Include
// odd edges and one-dimensional maps. Normals here are still unswizzled.
inline void fit(unsigned char *pixels, int &width, int &height, int limit, bool normal) {
    if (!pixels || width < 1 || height < 1 || limit < 1) return;
    while (width > limit || height > limit) {
        const int w = width > 1 ? width / 2 : 1;
        const int h = height > 1 ? height / 2 : 1;
        unsigned char *out = pixels;
        for (int y = 0; y < h; ++y) {
            const int bottom = y == h - 1 ? height : 2*y + 2;
            for (int x = 0; x < w; ++x, out += 4) {
                const int right = x == w - 1 ? width : 2*x + 2;
                unsigned int sum[4] = {};
                const int count = (bottom - 2*y) * (right - 2*x);
                for (int row = 2*y; row < bottom; ++row) {
                    const unsigned char *in = pixels + 4 * (std::size_t(row) * width + 2*x);
                    for (int col = 2*x; col < right; ++col, in += 4)
                        for (int c = 0; c < 4; ++c) sum[c] += in[c];
                }
                for (int c = 0; c < 4; ++c)
                    out[c] = static_cast<unsigned char>((sum[c] + count/2) / count);
                if (normal) {
                    const float nx = float(sum[0]) - 127.5f * count;
                    const float ny = float(sum[1]) - 127.5f * count;
                    const float nz = float(sum[2]) - 127.5f * count;
                    const float length = std::sqrt(nx*nx + ny*ny + nz*nz);
                    if (length > 0.f) {
                        const float scale = 127.5f / length;
                        out[0] = static_cast<unsigned char>(128.f + nx * scale);
                        out[1] = static_cast<unsigned char>(128.f + ny * scale);
                        out[2] = static_cast<unsigned char>(128.f + nz * scale);
                    } else {
                        out[0] = out[1] = 128;
                        out[2] = 255;
                    }
                }
            }
        }
        width = w;
        height = h;
    }
}
} // namespace st_character_memory
