// Standalone native checks for the character texture pressure policy.
#include "../../development-source/compatibility/st_character_memory.h"
#include <cassert>
#include <vector>
#include <cstdio>

using namespace st_character_memory;

int main() {
    assert(edgeLimit(unknown, unknown) == INT_MAX);
    assert(edgeLimit(4096*MiB, 2048*MiB) == INT_MAX);
    assert(edgeLimit(4096*MiB - 1, unknown) == 2048);
    assert(edgeLimit(2048*MiB - 1, unknown) == 1024);
    assert(edgeLimit(1024*MiB - 1, unknown) == 512);
    assert(edgeLimit(256*MiB, unknown) == 256);
    assert(edgeLimit(256*MiB - 1, unknown) == 0);
    assert(edgeLimit(unknown, 1400*MiB) == 2048);
    assert(edgeLimit(unknown, 700*MiB) == 1024);
    assert(edgeLimit(unknown, 300*MiB) == 512);
    assert(edgeLimit(unknown, 100*MiB) == 256);
    assert(edgeLimit(800*MiB, 1500*MiB) == 512);

    int w = 2, h = 2;
    unsigned char pixels[] = {0,4,8,0, 4,8,12,255, 8,12,16,0, 12,16,20,255};
    fit(pixels, w, h, 1, false);
    assert(w == 1 && h == 1 && pixels[0] == 6 && pixels[1] == 10 &&
           pixels[2] == 14 && pixels[3] == 128);
    unsigned char normal[] = {255,128,128,0, 128,255,128,255};
    w = 1; h = 2;
    fit(normal, w, h, 1, true);
    assert(normal[0] == 218 && normal[1] == 218 && normal[2] == 128 && normal[3] == 128);
    unsigned char odd[] = {0,0,0,0, 0,0,0,0, 255,255,255,255};
    w = 3; h = 1;
    fit(odd, w, h, 1, false);
    assert(w == 1 && h == 1 && odd[0] == 85 && odd[3] == 85);

    for (int width : {1, 3, 16, 2048, 4096}) {
        for (int height : {1, 5, 32, 2048, 4096}) {
            w = width; h = height;
            std::vector<unsigned char> buffer(4*w*h + 2, 123);
            buffer.front() = 42;
            buffer.back() = 21;
            fit(buffer.data()+1, w, h, INT_MAX, false);
            assert(w == width && h == height);
            fit(buffer.data()+1, w, h, 512, false);
            assert(w > 0 && h > 0 && w <= 512 && h <= 512);
            assert(buffer.front() == 42 && buffer.back() == 21);
            for (int i = 1; i <= 4*w*h; ++i) assert(buffer[i] == 123);
        }
    }
    std::puts("PASS: character budgets, pressure thresholds, RGBA, normals, odd edges and 1D to 4K buffers");
}
