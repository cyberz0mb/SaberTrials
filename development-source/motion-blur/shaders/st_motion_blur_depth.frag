#version 450
// From DevoJK by Devoted and the DevoJK contributors (commit 91d3b66), GPL-2.0.
// https://github.com/DevoAG/DevoJK - adapted for Saber Trials.
#extension GL_GOOGLE_include_directive : require

#include "st_motion_blur_common.glsl"

#ifdef USE_MSAA
    layout(set = 0, binding = 0) uniform sampler2DMS depth_texture;
#else
    layout(set = 0, binding = 0) uniform sampler2D depth_texture;
#endif

layout(location = 0) out float out_depth;

layout(push_constant) uniform PushConst
{
    vkMotionBlur_t push;
};

float viewZFromDepth( in float depth )
{
    float denom = -depth - push.params.z;

    if (abs(denom) < 1e-6)
        return 0.0;

    return push.params.w / denom;
}

void main()
{
    ivec2 pixel = ivec2( gl_FragCoord.xy );
    float depth = texelFetch( depth_texture, pixel, 0 ).r;

    if ( depth >= 1.0 )
    {
        out_depth = 0.0;
        return;
    }

    out_depth = -viewZFromDepth( depth );
}
