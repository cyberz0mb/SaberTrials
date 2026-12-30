#version 450
// From DevoJK by Devoted and the DevoJK contributors (commit 91d3b66), GPL-2.0.
// https://github.com/DevoAG/DevoJK - adapted for Saber Trials.
#extension GL_GOOGLE_include_directive : require

#include "st_motion_blur_common.glsl"

// Motion blur, pass 2: the longest motion within each tile of params.z x params.z pixels

layout(set = 0, binding = 0) uniform sampler2D velocity_texture;

layout(location = 0) in vec2 frag_tex_coord;
layout(location = 0) out vec2 out_velocity;

layout(push_constant) uniform MotionBlurParams {
	vkMotionBlur_t push;
};

void main()
{
	int k = int( push.params.z );
	ivec2 base = ivec2( gl_FragCoord.xy ) * k;
	ivec2 size = textureSize( velocity_texture, 0 );
	ivec2 end = min( base + ivec2( k ), size );

	vec2 best = vec2( 0.0 );
	float bestLen = 0.0;
	for ( int y = base.y; y < end.y; y++ ) {
		for ( int x = base.x; x < end.x; x++ ) {
			vec2 v = texelFetch( velocity_texture, ivec2( x, y ), 0 ).rg;
			float l = dot( v, v );
			if ( l > bestLen ) {
				bestLen = l;
				best = v;
			}
		}
	}

	out_velocity = best;
}
