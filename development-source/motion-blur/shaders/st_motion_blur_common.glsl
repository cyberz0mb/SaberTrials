// From DevoJK by Devoted and the DevoJK contributors (commit 91d3b66), GPL-2.0.
// https://github.com/DevoAG/DevoJK - adapted for Saber Trials.
// Must match STMotionBlurPush in st_motion_blur.inc.
#define MB_MAX_SPHERES 64
#define MB_MAX_BLADES 64
struct vkMotionBlur_t {
	vec4 prev_x;	// rows of this frame's eye space to the previous frame's clip space
	vec4 prev_y;
	vec4 prev_w;
	vec4 eye;		// ax, cx, ay, number of moving-model spheres
	vec4 strength;	// camera, other characters, the player's own model
	vec4 params;	// unused, blur scale, tile size, samples
					// (depth pass: number of blades, unused, z and w from the projection)
};

// the MotionBlurModels buffer, all in eye space
#define MB_MODELS \
	vec4 sphere[MB_MAX_SPHERES];	/* centre, radius */ \
	vec4 move[MB_MAX_SPHERES];		/* motion, w: 1 = the player's own model */ \
	vec4 blade[MB_MAX_BLADES * 3];	/* start, radius; end; the part of the screen it covers */
