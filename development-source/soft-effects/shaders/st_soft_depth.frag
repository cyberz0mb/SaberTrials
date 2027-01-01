#version 450
// Saber Trials, GPL-2.0. The distance of the scene from the eye, for st_soft_effects.inc.
// Zero means there is nothing there (the sky). With MSAA the farthest sample counts: the
// nearer ones along an edge are kept clear of the effect by the depth test itself.
#ifdef USE_MSAA
layout(set = 0, binding = 0) uniform sampler2DMS depth_texture;
#else
layout(set = 0, binding = 0) uniform sampler2D depth_texture;
#endif

layout(location = 0) out float out_depth;

layout(push_constant) uniform Push {
	vec4 unused[5];
	vec4 params;	// z, w: the projection's depth terms
};

void main() {
	ivec2 at = ivec2(gl_FragCoord.xy);
#ifdef USE_MSAA
	float depth = 0.0;
	for (int i = 0; i < textureSamples(depth_texture); i++)
		depth = max(depth, texelFetch(depth_texture, at, i).r);
#else
	float depth = texelFetch(depth_texture, at, 0).r;
#endif
	float denom = depth + params.z;
	out_depth = depth >= 1.0 || abs(denom) < 1e-6 ? 0.0 : params.w / denom;
}
