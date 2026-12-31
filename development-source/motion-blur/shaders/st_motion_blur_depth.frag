#version 450
// From DevoJK by Devoted and the DevoJK contributors (commit 91d3b66), GPL-2.0.
// https://github.com/DevoAG/DevoJK - adapted for Saber Trials.
#extension GL_GOOGLE_include_directive : require

#include "st_motion_blur_common.glsl"

#ifdef USE_MSAA
    layout(set = 0, binding = 0) uniform sampler2DMS depth_texture;
    #define SAMPLES
#else
    #define SAMPLES , 0
    layout(set = 0, binding = 0) uniform sampler2D depth_texture;
#endif

layout(set = 1, binding = 0) readonly buffer MotionBlurModels {
	MB_MODELS
} models;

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

/*
Lightsaber blades are drawn without depth, so the depth here is that of whatever is behind
them. They are thin and very bright: moved with the background, or sampled at all, they
break up into a wide row of dots. Where this pixel looks at a blade in front of the scene,
write the blade's depth, negative to mark it.
*/
float bladeDepth( vec2 ndc, float scene )
{
	vec3 eye = vec3( push.eye.y, 0.0, 0.0 );
	vec3 ray = vec3( push.eye.x * ndc.x, push.eye.z * ndc.y, -1.0 );	// one unit of depth long
	float rr = dot( ray, ray );
	float best = scene > 0.0 ? scene + 1.0 : 1e30;
	bool found = false;

	for ( int i = 0; i < int( push.params.x ); i++ ) {
		vec4 screen = models.blade[i * 3 + 2];
		if ( any( lessThan( ndc, screen.xy ) ) || any( greaterThan( ndc, screen.zw ) ) )
			continue;
		vec3 start = models.blade[i * 3].xyz;
		vec3 along = models.blade[i * 3 + 1].xyz - start;
		vec3 w = eye - start;
		float rs = dot( ray, along );
		float det = rr * dot( along, along ) - rs * rs;
		float t = det > 1e-6 ? clamp( ( rr * dot( along, w ) - rs * dot( ray, w ) ) / det, 0.0, 1.0 ) : 0.0;
		vec3 spot = start + along * t;
		float d = dot( ray, spot - eye ) / rr;
		if ( d > 0.0 && d < best && distance( eye + ray * d, spot ) < models.blade[i * 3].w ) {
			best = d;
			found = true;
		}
	}
	return found ? -best : scene;
}

void main()
{
    ivec2 pixel = ivec2( gl_FragCoord.xy );
    float depth = texelFetch( depth_texture, pixel, 0 ).r;

    float scene = depth >= 1.0 ? 0.0 : -viewZFromDepth( depth );

    out_depth = bladeDepth( ( gl_FragCoord.xy / vec2( textureSize( depth_texture SAMPLES ) ) ) * 2.0 - 1.0, scene );
}
