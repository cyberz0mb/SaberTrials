#version 450
layout(location=0) in vec4 receiver;
layout(location=1) in vec2 lightUV;
layout(location=0) out vec4 factor;
layout(set=1,binding=0) uniform sampler2D shadowMap;
layout(set=2,binding=0) uniform sampler2D actorMap;
#ifdef ST_FIXTURE_EMISSION
layout(location=2) in vec2 materialUV;
layout(set=3,binding=0) uniform sampler2D emissionMap;
#endif
layout(push_constant) uniform SolarLighting {
    layout(offset=64) vec4 ambient;
    vec4 direct;
    vec4 actors; // UV translation, UV scale, world units per moving-caster texel
    vec4 filterSettings; // softness, half-width in world units, world shadow enabled
} sun;

float filteredShadow(sampler2D atlas, vec2 uv, float depth, vec2 slope, float texelUnits) {
    ivec2 size = textureSize(atlas, 0);
    vec2 pixel = uv * vec2(size) - 0.5;
    ivec2 base = ivec2(floor(pixel));
    if (any(lessThan(base, ivec2(2))) || any(greaterThanEqual(base, size - 3))) return 1.0;
    vec2 fraction = fract(pixel);
    float gapSum = 0.0, blockers = 0.0;
    float compact = 0.0, wide = 0.0, totalWeight = 0.0;
    for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {
        vec2 offset = vec2(x, y) - fraction;
        vec2 packedDepth = texelFetch(atlas, base + ivec2(x, y), 0).rg;
        float caster = dot(packedDepth, vec2(65280.0, 255.0));
        float gap = caster - (depth + dot(slope, offset)) - 1.25;
        float blocked = float(gap > 0.0);
        vec2 tent = max(vec2(1.0) - abs(offset), 0.0);
        float weight = max(0.0, 1.0 - dot(offset, offset) * mix(0.38, 0.14, sun.filterSettings.x));
        weight *= weight;
        compact += tent.x * tent.y * blocked;
        wide += weight * blocked;
        totalWeight += weight;
        gapSum += min(max(gap, 0.0), 400.0) * weight;
        blockers += blocked * weight;
    }
    // A wall touching the floor retains the subtexel edge. Elevated roofs and
    // limbs gradually spread across the surrounding texels. Only visibility is
    // filtered; grain, baked light and painted details stay in the surface pass.
    float separation = gapSum / max(blockers, 0.0001);
    float widen = smoothstep(0.15, 1.7, separation * 0.025 / texelUnits);
    float shade = mix(compact, wide / totalWeight, sun.filterSettings.x * (0.3 + 0.7 * widen));
    vec2 edge = min(uv, 1.0 - uv);
    return 1.0 - shade * smoothstep(0.007, 0.04, min(edge.x, edge.y));
}

void main() {
    vec2 dimensions = vec2(textureSize(shadowMap, 0));
    vec2 pixel = lightUV * dimensions;
    float depth = dot(receiver.rg, vec2(65280.0, 255.0));
    vec2 dx = dFdx(pixel), dy = dFdy(pixel);
    float zx = dFdx(depth), zy = dFdy(depth);
    float determinant = dx.x * dy.y - dx.y * dy.x;
    vec2 plane = abs(determinant) > 0.000001
        ? clamp(vec2(zx * dy.y - zy * dx.y, dx.x * zy - dy.x * zx) / determinant, -64.0, 64.0)
        : vec2(0.0);
    float visible = 1.0;
    if (sun.direct.w > 0.0 && sun.ambient.w > 0.0 && receiver.b > 0.0) {
        float units = 2.0 * sun.filterSettings.y / dimensions.x;
        if (sun.filterSettings.z > 0.5)
            visible = filteredShadow(shadowMap, lightUV, depth, plane, units);
        if (sun.actors.z > 0.0 && visible > 0.0)
            visible *= filteredShadow(actorMap, lightUV * sun.actors.z + sun.actors.xy, depth,
                                      plane * (sun.actors.w / units), sun.actors.w);
    }
    float lit = mix(1.0, visible, sun.ambient.w);
    vec3 illumination = sun.ambient.rgb + sun.direct.rgb * sun.direct.w * receiver.b * lit;
#ifdef ST_FIXTURE_EMISSION
    // Protect the lamp's emitted channels at their authored material UVs.
    // A black housing texel retains the same daylight as adjacent plaster.
    vec3 emission = texture(emissionMap, materialUV).rgb;
    illumination = mix(illumination, vec3(1.0), smoothstep(vec3(0.02), vec3(0.86), emission));
#endif
    factor = vec4(0.5 * illumination, 1.0);
}
