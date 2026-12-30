#pragma once

#include <algorithm>
#include <cmath>

// The Vulkan direct-light pass submits world and MD3 surfaces. Ghoul2 meshes
// use the character's light grid, so add nearby visible lights in its units.
template<class Light, class Visible>
static void ST_LightCharacter(const Light *lights, int count, const float *origin, float scale,
                              float *ambient, float *directed, float *direction, Visible visible) {
    struct Sample {
        const Light *light;
        float source[3], strength, priority;
    };
    Sample best[4]{};
    for (int i = 0; i < count; ++i) {
        const auto &light = lights[i];
        if (!(light.radius > 0)) continue;
        Sample sample{};
        sample.light = &light;
        std::copy(light.origin, light.origin + 3, sample.source);
        if (light.linear) {
            float along = 0, squared = 0, segment[3];
            for (int c = 0; c < 3; ++c) {
                segment[c] = light.origin2[c] - light.origin[c];
                along += (origin[c] - light.origin[c]) * segment[c];
                squared += segment[c] * segment[c];
            }
            float t = squared > 0 ? std::max(0.f, std::min(1.f, along / squared)) : 0;
            for (int c = 0; c < 3; ++c) sample.source[c] += segment[c] * t;
        }
        float squared = 0;
        for (int c = 0; c < 3; ++c) {
            const float difference = sample.source[c] - origin[c];
            squared += difference * difference;
        }
        const float relative = squared / (light.radius * light.radius);
        if (relative >= 2.25f) continue;
        const float edge = 1.f - relative / 2.25f;
        sample.strength = 96.f * scale * edge * edge / (1.f + 3.f * relative);
        sample.priority = sample.strength * std::max(light.color[0], std::max(light.color[1], light.color[2]));
        for (auto &slot : best) {
            if (sample.priority > slot.priority) std::swap(slot, sample);
        }
    }
    for (const auto &s : best) {
        if (!s.light) break;
        if (!visible(origin, s.source, s.light)) continue;
        float dir[3], squared = 0;
        for (int c = 0; c < 3; ++c) {
            dir[c] = s.source[c] - origin[c];
            squared += dir[c] * dir[c];
        }
        const float distance = std::max(1.f, std::sqrt(squared));
        for (int c = 0; c < 3; ++c) {
            const float color = s.strength * s.light->color[c];
            directed[c] += .85f * color;
            ambient[c] += .15f * color;
            direction[c] += s.priority * dir[c] / distance;
        }
    }
}
