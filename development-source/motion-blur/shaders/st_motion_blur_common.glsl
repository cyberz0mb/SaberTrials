// From DevoJK by Devoted and the DevoJK contributors (commit 91d3b66), GPL-2.0.
// https://github.com/DevoAG/DevoJK - adapted for Saber Trials.
// Must match STMotionBlurPush in st_motion_blur.inc.
#define MB_MAX_SPHERES 64
struct vkMotionBlur_t {
	vec4 prev_x;	// rows of this frame's eye space to the previous frame's clip space
	vec4 prev_y;
	vec4 prev_w;
	vec4 eye;		// ax, cx, ay, number of moving-model spheres
	vec4 strength;	// camera, other characters, the player's own model
	vec4 params;	// unused, blur scale, tile size, samples (depth pass: z and w from the projection)
};
