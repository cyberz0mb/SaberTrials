#version 450
// SPDX-License-Identifier: GPL-2.0-only
// Solar visibility adapted from Sun JK, copyright (C) 2026 Sol-Vulpes,
// Bishop-R and the JKR contributors. See NOTICE and README.md.
// Saber Trials, 2026-12-05: packed orthographic depth, native receiver pass
// and fixed-cost quality settings for Jedi Academy.
layout(location=0) in vec4 receiver;
layout(location=1) in vec2 lightUV;
layout(location=0) out vec4 factor;
layout(set=1,binding=0) uniform sampler2D worldAtlas;
layout(set=2,binding=0) uniform sampler2D actorAtlas;
#ifdef ST_FIXTURE_EMISSION
layout(location=2) in vec2 materialUV;
layout(set=3,binding=0) uniform sampler2D emissionMap;
#endif
layout(push_constant) uniform SolarLighting {
    layout(offset=64) vec4 ambient;
    vec4 direct;
    vec4 actors;
    vec4 filterSettings;
} sun;

// Sun JK's fixed golden-angle directions. Constant expressions place the table
// in the compiled shader and keep the penumbra stable when the camera is still.
#define DIR(i) vec2(cos(float(i) * 2.39996323), sin(float(i) * 2.39996323))
const vec2 directions[32] = vec2[](
    DIR(0), DIR(1), DIR(2), DIR(3), DIR(4), DIR(5), DIR(6), DIR(7),
    DIR(8), DIR(9), DIR(10), DIR(11), DIR(12), DIR(13), DIR(14), DIR(15),
    DIR(16), DIR(17), DIR(18), DIR(19), DIR(20), DIR(21), DIR(22), DIR(23),
    DIR(24), DIR(25), DIR(26), DIR(27), DIR(28), DIR(29), DIR(30), DIR(31));
#undef DIR

// The native atlas stores signed light-axis distance biased by 32768 in RG.
// Higher values are nearer the sun. Depth zero is the empty texel.
float unpackDepth(vec2 rg) {
    return dot(rg, vec2(65280.0, 255.0));
}

// Return bilinear blocker separation and coverage independently. Interpolating
// packed depth before the comparison invents blockers along silhouette edges.
vec2 blockerSample(sampler2D atlas, ivec2 dimensions, vec2 center,
                   vec2 offset, vec2 slope, float depth) {
    vec2 at = center + offset;
    ivec2 base = ivec2(floor(at));
    ivec2 lo = clamp(base, ivec2(0), dimensions - 1);
    ivec2 hi = clamp(base + 1, ivec2(0), dimensions - 1);
    vec2 blend = fract(at);
    vec4 weights = vec4((1.0-blend.x)*(1.0-blend.y), blend.x*(1.0-blend.y),
                        (1.0-blend.x)*blend.y, blend.x*blend.y);
    vec4 casters = vec4(unpackDepth(texelFetch(atlas, lo, 0).rg),
                        unpackDepth(texelFetch(atlas, ivec2(hi.x,lo.y), 0).rg),
                        unpackDepth(texelFetch(atlas, ivec2(lo.x,hi.y), 0).rg),
                        unpackDepth(texelFetch(atlas, hi, 0).rg));
    vec2 delta = vec2(hi-lo)*slope;
    float receiverAtLo = depth + dot(vec2(lo)-center, slope);
    vec4 gap = max(casters - receiverAtLo - vec4(0.0,delta.x,delta.y,delta.x+delta.y), 0.0);
    return vec2(dot(weights,gap), dot(weights,sign(gap)));
}

// Upstream's truncated Gaussian disk, including a fractional final tap as the
// reconstruction radius changes. Compare each packed texel before interpolation
// to reproduce a linearly filtered depth-comparison sampler.
float reconstruct(sampler2D atlas, ivec2 dimensions, vec2 center, vec2 slope,
                  float depth, float radius, float baseTaps) {
    float taps = clamp(baseTaps * radius / 1.5, baseTaps, 4.0 * baseTaps);
    float visibility = 0.0;
    for (int i=0; i<int(ceil(taps)); ++i) {
        float quantile = min((float(i)+0.5)/taps, 1.0);
        float radial = sqrt(-log(1.0-quantile*0.98168436)*0.25);
        vec2 offset = directions[i]*radial*radius;
        float coverage = blockerSample(atlas,dimensions,center,offset,slope,depth).y;
        visibility += min(taps-float(i), 1.0)*(1.0-coverage);
    }
    return visibility/taps;
}

float solarVisibility(sampler2D atlas, vec2 uv, vec2 slope, float depth,
                      float texelUnits, bool moving) {
    vec2 edge = min(uv, 1.0-uv);
    if (min(edge.x,edge.y)<=0.0) return 1.0;
    ivec2 dimensions = textureSize(atlas,0);
    vec2 center = uv*vec2(dimensions)-0.5;
    // Packed depth quantizes both the receiver and the blocker to world units.
    depth += dot(abs(slope), vec2(1.0)) + 1.05;
    float softness = clamp(sun.filterSettings.x,0.0,1.0);
    float visibility;
    if (softness<=0.0) {
        visibility = 1.0-blockerSample(atlas,dimensions,center,vec2(0),slope,depth).y;
    } else {
        float footprint = texelUnits*mix(0.35,1.2,softness);
        float radius = footprint*1.41421356/texelUnits;
        if (!moving) {
            float reach = max(24.0, footprint*1.41421356);
            vec2 blocked = vec2(0.0);
            for (int i=0; i<16; ++i) {
                vec2 disk = sqrt((float(i)+0.5)/16.0)*directions[i];
                vec2 shift = i==0 ? vec2(0.0) : disk*reach/texelUnits;
                blocked += blockerSample(atlas,dimensions,center,shift,slope,depth);
            }
            float gap = blocked.x/max(blocked.y, 0.000001);
            radius = min(max(footprint, gap*0.0093*softness)*1.41421356,reach)/texelUnits;
        }
        visibility = reconstruct(atlas,dimensions,center,slope,depth,radius,mix(4.0,8.0,softness));
    }
    return mix(1.0,visibility,smoothstep(0.007,0.04,min(edge.x,edge.y)));
}

void main() {
    vec2 dimensions = vec2(textureSize(worldAtlas,0));
    vec2 pixel = lightUV * dimensions;
    float depth = unpackDepth(receiver.rg);
    vec2 dx = dFdx(pixel), dy = dFdy(pixel);
    float zx = dFdx(depth), zy = dFdy(depth);
    float determinant = dx.x*dy.y - dx.y*dy.x;
    vec2 slope = abs(determinant)>0.000001
        ? clamp(vec2(zx*dy.y-zy*dx.y, dx.x*zy-dy.x*zx)/determinant,-64.0,64.0)
        : vec2(0.0);
    float visibility = 1.0;
    if (sun.direct.w>0.0 && sun.ambient.w>0.0 && receiver.b>0.0) {
        float units = 2.0*sun.filterSettings.y/dimensions.x;
        if (sun.filterSettings.z>0.5)
            visibility = solarVisibility(worldAtlas,lightUV,slope,depth,units,false);
        if (sun.actors.z>0.0 && visibility>0.0) {
            vec2 actorUV = lightUV*sun.actors.z+sun.actors.xy;
            visibility *= solarVisibility(actorAtlas,actorUV,slope*(sun.actors.w/units),
                                          depth,sun.actors.w,true);
        }
    }
    float lit = mix(1.0,visibility,sun.ambient.w);
    vec3 illumination = sun.ambient.rgb + sun.direct.rgb*sun.direct.w*receiver.b*lit;
#ifdef ST_FIXTURE_EMISSION
    vec3 emission = texture(emissionMap, materialUV).rgb;
    illumination = mix(illumination,vec3(1.0),smoothstep(vec3(0.02),vec3(0.86),emission));
#endif
    factor = vec4(0.5*illumination,1.0);
}
