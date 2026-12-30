/*
Copyright (C) 2026, Saber Trials contributors. GPL-2.0, as the renderer it tests.

Runs st_motion_blur.inc, unchanged, on a real Vulkan device (a software one will do) over a
small picture: stripes on a wall, and a box where a character stands. Checks what gets blurred
and what stays sharp, with and without MSAA, under the Vulkan validation layer.
*/
#include "tr_local.h"
#include "st_motion_blur.inc"
#include <cstdio>
#include <cstdlib>
#include <vector>

refimport_t ri; backEndState_t backEnd; trGlobals_t tr; glconfig_t glConfig; Vk_Instance vk; int vkSamples = 1;
PFN_vkAllocateDescriptorSets qvkAllocateDescriptorSets;
PFN_vkAllocateMemory qvkAllocateMemory;
PFN_vkBindBufferMemory qvkBindBufferMemory;
PFN_vkBindImageMemory qvkBindImageMemory;
PFN_vkCmdBeginRenderPass qvkCmdBeginRenderPass;
PFN_vkCmdBindDescriptorSets qvkCmdBindDescriptorSets;
PFN_vkCmdBindPipeline qvkCmdBindPipeline;
PFN_vkCmdDraw qvkCmdDraw;
PFN_vkCmdEndRenderPass qvkCmdEndRenderPass;
PFN_vkCmdPipelineBarrier qvkCmdPipelineBarrier;
PFN_vkCmdPushConstants qvkCmdPushConstants;
PFN_vkCreateBuffer qvkCreateBuffer;
PFN_vkCreateDescriptorPool qvkCreateDescriptorPool;
PFN_vkCreateFramebuffer qvkCreateFramebuffer;
PFN_vkCreateGraphicsPipelines qvkCreateGraphicsPipelines;
PFN_vkCreateImage qvkCreateImage;
PFN_vkCreateImageView qvkCreateImageView;
PFN_vkCreatePipelineLayout qvkCreatePipelineLayout;
PFN_vkCreateRenderPass qvkCreateRenderPass;
PFN_vkCreateSampler qvkCreateSampler;
PFN_vkCreateShaderModule qvkCreateShaderModule;
PFN_vkDestroyBuffer qvkDestroyBuffer;
PFN_vkDestroyDescriptorPool qvkDestroyDescriptorPool;
PFN_vkDestroyFramebuffer qvkDestroyFramebuffer;
PFN_vkDestroyImage qvkDestroyImage;
PFN_vkDestroyImageView qvkDestroyImageView;
PFN_vkDestroyPipeline qvkDestroyPipeline;
PFN_vkDestroyPipelineLayout qvkDestroyPipelineLayout;
PFN_vkDestroyRenderPass qvkDestroyRenderPass;
PFN_vkDestroySampler qvkDestroySampler;
PFN_vkDestroyShaderModule qvkDestroyShaderModule;
PFN_vkFreeMemory qvkFreeMemory;
PFN_vkGetBufferMemoryRequirements qvkGetBufferMemoryRequirements;
PFN_vkGetImageMemoryRequirements qvkGetImageMemoryRequirements;
PFN_vkGetPhysicalDeviceFormatProperties qvkGetPhysicalDeviceFormatProperties;
PFN_vkGetPhysicalDeviceProperties qvkGetPhysicalDeviceProperties;
PFN_vkMapMemory qvkMapMemory;
PFN_vkUpdateDescriptorSets qvkUpdateDescriptorSets;

static shader_t blackBlade;
shader_t *R_GetShaderByHandle( qhandle_t ) { return &blackBlade; }

static int errors;
static cvar_t cvars[16]; static int numCvars;
static cvar_t *CvarGet( const char *name, const char *value, uint32_t, const char * ) {
	cvar_t *c = &cvars[numCvars++]; c->name = (char *)name; c->value = atof( value ); c->integer = atoi( value ); return c;
}
static void Print( int, const char *, ... ) {}
void vk_update_mvp( const float * ) {}
void vk_debug( const char *msg, ... ) { printf( "vulkan call failed: %s\n", msg ); errors++; }
const char *vk_result_string( VkResult ) { return "error"; }
static VkBool32 VKAPI_CALL OnMessage( VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *d, void * ) {
	printf( "VALIDATION %s\n", d->pMessage ); errors++; return VK_FALSE;
}
uint32_t vk_find_memory_type( uint32_t bits, VkMemoryPropertyFlags flags ) {
	VkPhysicalDeviceMemoryProperties p; vkGetPhysicalDeviceMemoryProperties( vk.physical_device, &p );
	for ( uint32_t i = 0; i < p.memoryTypeCount; i++ ) if ( ( bits & ( 1u << i ) ) && ( p.memoryTypes[i].propertyFlags & flags ) == flags ) return i;
	abort();
}
void vk_begin_render_pass( VkRenderPass rp, VkFramebuffer fb, qboolean clear, uint32_t w, uint32_t h ) {
	VkRenderPassBeginInfo i = {}; VkClearValue v[3] = {}; v[1].depthStencil.depth = 1.0f;
	i.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO; i.renderPass = rp; i.framebuffer = fb; i.renderArea.extent = { w, h };
	i.clearValueCount = clear ? 3 : 0; i.pClearValues = v;
	vkCmdBeginRenderPass( vk.cmd->command_buffer, &i, VK_SUBPASS_CONTENTS_INLINE );
}
void vk_end_render_pass( void ) { vkCmdEndRenderPass( vk.cmd->command_buffer ); }
void vk_begin_post_blend_render_pass( VkRenderPass rp, qboolean clear ) { vk_begin_render_pass( rp, vk.framebuffers.main[0], clear, glConfig.vidWidth, glConfig.vidHeight ); }

#define W 320
#define H 180
#define WALL 800.0f
#define BOX 400.0f
typedef std::vector<byte> Picture;
static VkImage msaaImage; static VkImageView msaaView; static VkBuffer readback; static VkDeviceMemory readbackMemory; static byte *readbackPtr;
static VkCommandPool cmdPool; static VkFence fence;

static VkImage MakeImage( VkFormat format, int samples, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImageView *view ) {
	VkImageCreateInfo c = {}; VkImage img; VkMemoryRequirements r;
	c.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; c.imageType = VK_IMAGE_TYPE_2D; c.format = format; c.extent = { W, H, 1 };
	c.mipLevels = c.arrayLayers = 1; c.samples = (VkSampleCountFlagBits)samples; c.usage = usage;
	VK_CHECK( vkCreateImage( vk.device, &c, NULL, &img ) );
	vkGetImageMemoryRequirements( vk.device, img, &r );
	vkBindImageMemory( vk.device, img, MB_Allocate( &r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT ), 0 );
	*view = MB_CreateView( img, format, aspect );
	return img;
}
static VkRenderPass MakeScenePass( bool load, int samples ) {
	const VkImageLayout colour = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, depth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	const VkAttachmentLoadOp op = load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
	const VkImageLayout none = VK_IMAGE_LAYOUT_UNDEFINED; const bool ms = samples > 1;
	VkAttachmentDescription a[3] = {
		{ 0, vk.color_format, VK_SAMPLE_COUNT_1_BIT, op, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, load ? read : none, read },
		{ 0, vk.depth_format, (VkSampleCountFlagBits)samples, op, VK_ATTACHMENT_STORE_OP_STORE, op, VK_ATTACHMENT_STORE_OP_STORE, load ? depth : none, depth },
		{ 0, vk.color_format, (VkSampleCountFlagBits)samples, op, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, load ? colour : none, colour } };
	VkAttachmentReference c = { ms ? 2u : 0u, colour }, d = { 1, depth }, res = { 0, colour };
	VkSubpassDescription s = {}; s.colorAttachmentCount = 1; s.pColorAttachments = &c; s.pDepthStencilAttachment = &d; s.pResolveAttachments = ms ? &res : NULL;
	VkSubpassDependency deps[2] = { vk.render_pass.subpass_deps.shader_to_color, vk.render_pass.subpass_deps.color_to_shader };
	VkRenderPassCreateInfo i = {}; VkRenderPass rp;
	i.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO; i.attachmentCount = ms ? 3 : 2; i.pAttachments = a; i.subpassCount = 1; i.pSubpasses = &s; i.dependencyCount = 2; i.pDependencies = deps;
	VK_CHECK( vkCreateRenderPass( vk.device, &i, NULL, &rp ) );
	return rp;
}
static void Clear( VkImageAspectFlags aspect, float value, int x, int y, int w, int h ) {
	VkClearAttachment a = {}; VkClearRect r = { { { x, y }, { (uint32_t)w, (uint32_t)h } }, 0, 1 };
	a.aspectMask = aspect;
	if ( aspect == VK_IMAGE_ASPECT_DEPTH_BIT ) a.clearValue.depthStencil.depth = value;
	else for ( int i = 0; i < 4; i++ ) a.clearValue.color.float32[i] = i == 3 ? 1.0f : value;
	vkCmdClearAttachments( vk.cmd->command_buffer, 1, &a, 1, &r );
}
static float DepthOf( float dist ) { const float *p = backEnd.viewParms.projectionMatrix; return -p[10] + p[14] / dist; }

static void SetView( float yaw ) {
	const float n = 4.0f, f = 4096.0f, a = DEG2RAD( yaw );
	float *p = backEnd.viewParms.projectionMatrix, *m = backEnd.viewParms.world.modelViewMatrix;
	const vec3_t fwd = { cosf( a ), sinf( a ), 0 }, left = { -sinf( a ), cosf( a ), 0 };
	memset( p, 0, 64 ); memset( m, 0, 64 );
	p[0] = 1.0f; p[5] = (float)W / H; p[12] = 1.0f; p[10] = -f / ( f - n ); p[14] = -f * n / ( f - n ); p[11] = -1.0f;	// as R_SetupProjection
	for ( int c = 0; c < 3; c++ ) { m[c * 4 + 0] = -left[c]; m[c * 4 + 1] = c == 2; m[c * 4 + 2] = -fwd[c]; }
	m[15] = 1.0f;
	VectorCopy( fwd, backEnd.viewParms.ori.axis[0] );
}
static bool bladeDrawn;
// p[14] is negative there, so the depth is -p[10] + p[14] / dist
static Picture Frame() {
	VkCommandBuffer cb = vk.cmd->command_buffer;
	VkCommandBufferBeginInfo b = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL };
	vkBeginCommandBuffer( cb, &b );
	vk_begin_render_pass( vk.render_pass.main.handle, vk.framebuffers.main[0], qtrue, W, H );
	for ( int x = 0; x < W; x += 16 ) Clear( VK_IMAGE_ASPECT_COLOR_BIT, 1.0f, x, 0, 8, H );
	Clear( VK_IMAGE_ASPECT_DEPTH_BIT, DepthOf( WALL ), 0, 0, W, H );
	if ( bladeDrawn ) Clear( VK_IMAGE_ASPECT_COLOR_BIT, 1.0f, W / 2 + 25, H / 2 - 30, 6, 60 );	// no depth, as the game draws it
	Clear( VK_IMAGE_ASPECT_DEPTH_BIT, DepthOf( BOX ), W / 2 - 8, H / 2 - 12, 16, 24 );
	ST_MotionBlur();
	vk_end_render_pass();
	VkImageMemoryBarrier i = {}; i.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER; i.image = vk.color_image; i.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	i.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; i.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; i.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; i.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	vkCmdPipelineBarrier( cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &i );
	VkBufferImageCopy c = {}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { W, H, 1 };
	vkCmdCopyImageToBuffer( cb, vk.color_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &c );
	vkEndCommandBuffer( cb );
	VkSubmitInfo s = {}; s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; s.commandBufferCount = 1; s.pCommandBuffers = &cb;
	VK_CHECK( vkQueueSubmit( vk.queue, 1, &s, fence ) );
	vkWaitForFences( vk.device, 1, &fence, VK_TRUE, ~0ull ); vkResetFences( vk.device, 1, &fence );
	backEnd.refdef.time += 8;
	return Picture( readbackPtr, readbackPtr + W * H * 4 );
}
static int Changed( const Picture &a, const Picture &b, int x0, int y0, int x1, int y1 ) {
	int n = 0;
	for ( int y = y0; y < y1; y++ ) for ( int x = x0; x < x1; x++ ) n += abs( a[( y * W + x ) * 4] - b[( y * W + x ) * 4] ) > 2;
	return n;
}
static void Check( bool ok, const char *what ) { printf( "  %s %s\n", ok ? "ok  " : "FAIL", what ); errors += !ok; }

static void Run( int samples ) {
	printf( "%dx MSAA\n", samples );
	vkSamples = samples; vk.msaaActive = samples > 1 ? qtrue : qfalse;
	const VkImageUsageFlags att = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	const VkImageUsageFlags usage = ST_MotionBlurDepthUsage( (VkSampleCountFlagBits)samples );
	Check( usage == VK_IMAGE_USAGE_SAMPLED_BIT, "scene depth is readable" );
	vk.color_image = MakeImage( vk.color_format, 1, att | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, &vk.color_image_view );
	vk.depth_image = MakeImage( vk.depth_format, samples, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | usage, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, &vk.depth_image_view );
	if ( samples > 1 ) msaaImage = MakeImage( vk.color_format, samples, att, VK_IMAGE_ASPECT_COLOR_BIT, &msaaView );
	vk.render_pass.main.handle = MakeScenePass( false, samples );
	vk.render_pass.refraction.extract.handle = MakeScenePass( true, samples );
	VkImageView views[3] = { vk.color_image_view, vk.depth_image_view, msaaView };
	VkFramebufferCreateInfo f = {}; f.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO; f.renderPass = vk.render_pass.main.handle; f.attachmentCount = samples > 1 ? 3 : 2; f.pAttachments = views; f.width = W; f.height = H; f.layers = 1;
	VK_CHECK( vkCreateFramebuffer( vk.device, &f, NULL, &vk.framebuffers.main[0] ) );

	static trRefEntity_t ent; static int model;
	Com_Memset( &ent, 0, sizeof( ent ) );
	ent.e.reType = RT_MODEL; ent.e.ghoul2 = &model; ent.e.origin[0] = BOX;
	backEnd.refdef.entities = &ent; backEnd.refdef.num_entities = 1; backEnd.refdef.time = 1000;
	SetView( 0 );

	mbCvar.enable->integer = 0;
	const Picture sharp = Frame();
	Check( mb.pool == VK_NULL_HANDLE, "off: nothing is created" );
	mbCvar.enable->integer = 1;
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "first frame stays sharp" );
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "nothing moves: identical picture" );
	SetView( 3 );
	const Picture turned = Frame();
	Check( Changed( turned, sharp, 0, 0, W, H ) > W * H / 4, "turning the camera blurs the view" );
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "sharp again when it stops" );
	SetView( 0 ); Frame(); Frame();
	ent.e.origin[1] += 30;
	const Picture walked = Frame();
	Check( Changed( walked, sharp, W / 2 - 24, H / 2 - 12, W / 2 + 24, H / 2 + 12 ) > 20, "a moving character blurs" );
	Check( Changed( walked, sharp, 0, 0, W / 4, H ) + Changed( walked, sharp, W * 3 / 4, 0, W, H ) == 0, "the rest of the view doesn't" );
	Frame(); backEnd.viewParms.ori.origin[0] += 5000; backEnd.viewParms.world.modelViewMatrix[14] += 5000;
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "a teleport doesn't blur" );
	backEnd.viewParms.ori.origin[0] = 0; SetView( 0 ); Frame();
	SetView( 3 ); backEnd.refdef.rdflags = RDF_NOWORLDMODEL;
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "menu models stay sharp" );
	backEnd.refdef.rdflags = 0; mbCvar.enable->integer = 0;
	Check( Changed( Frame(), sharp, 0, 0, W, H ) == 0, "switched off again: sharp" );
	mbCvar.enable->integer = 1; Frame(); SetView( 0 );
	Check( Changed( Frame(), sharp, 0, 0, W, H ) > W * H / 4, "switched on again: blurs" );

	// a blade in front of the wall, drawn without depth: columns W/2+25 to W/2+30 at 100 units
	static trRefEntity_t pair[2];
	Com_Memset( pair, 0, sizeof( pair ) );
	refEntity_t *blade = &pair[1].e;
	const float across = 27.5f * 2 / W * 100, half = 3.0f * 2 / W * 100;
	const auto place = [&]( float yaw ) {	// it turns with the camera, as your own does
		SetView( yaw );
		const float a = DEG2RAD( yaw ), x = across - 1.0f;	// the test camera's eye is a unit off
		VectorSet( blade->origin, 100 * cosf( a ) + x * sinf( a ), 100 * sinf( a ) - x * cosf( a ), -60 );
		VectorCopy( blade->origin, blade->oldorigin );
		blade->oldorigin[2] = 60;
	};
	backEnd.refdef.entities = pair; backEnd.refdef.num_entities = 2; bladeDrawn = true;
	blade->radius = half;
	place( 0 ); Frame(); const Picture bladeSharp = Frame();
	const int bx = W / 2 + 25, by = H / 2 - 20;
	place( 3 );
	Check( Changed( Frame(), bladeSharp, bx + 1, by, bx + 5, by + 40 ) > 40, "a blade nobody marks smears (the test can see it)" );
	blade->reType = RT_LINE;
	place( 0 ); Frame(); place( 3 );
	const Picture bladeTurned = Frame();
	Check( Changed( bladeTurned, bladeSharp, bx + 1, by, bx + 5, by + 40 ) == 0, "turning keeps a blade sharp" );
	Check( Changed( bladeTurned, bladeSharp, 0, 0, W / 4, H ) > W * H / 16, "and still blurs the view behind it" );
	blade->reType = RT_SABER_GLOW; VectorSet( blade->axis[0], 0, 0, 1 ); blade->saberLength = 120;
	place( 0 ); Frame(); place( 3 );
	Check( Changed( Frame(), bladeSharp, bx + 1, by, bx + 5, by + 40 ) == 0, "the same for its glow" );
	blade->reType = RT_MODEL; blade->customShader = 1; strcpy( blackBlade.name, "gfx/st_crystals/blackVolume" );
	VectorSet( blade->axis[0], half / 4.6f, 0, 0 ); VectorSet( blade->axis[2], 0, 0, 3 );
	place( 0 ); Frame(); place( 3 );
	Check( Changed( Frame(), bladeSharp, bx + 1, by, bx + 5, by + 40 ) == 0, "and for the black blade" );
	bladeDrawn = false;

	// who is the player's own model
	refEntity_t *man = &pair[0].e;
	const auto watch = [&]( float x, float y, float step, int frames ) {
		const void *own = NULL;
		mbPrev.ownKey = NULL;
		for ( int i = 0; i < frames; i++ ) {
			VectorSet( man->origin, x, y + i * step, -50 );
			backEnd.refdef.time += 8;
			own = MB_FindOwn();
		}
		return own;
	};
	SetView( 0 );
	VectorClear( backEnd.viewParms.ori.origin );
	man->reType = RT_MODEL; man->ghoul2 = &model;
	Check( watch( 80, 0, 0, 60 ) == &model, "third person: the model the camera follows is the player's own" );
	Check( watch( 150, 100, 0, 60 ) == NULL, "a character to the side isn't" );
	bool never = true;
	for ( int i = 1; i <= 60; i++ ) never = never && watch( 150, -60, 2, i ) == NULL;
	Check( never, "nor is one running past" );
	static int body;
	blade->reType = RT_MODEL; blade->ghoul2 = &body; blade->renderfx = RF_THIRD_PERSON;
	Check( watch( 80, 0, 0, 60 ) == NULL, "first person: nobody is" );
	vkDeviceWaitIdle( vk.device );
	ST_MotionBlurShutdown();
	Check( mb.pool == VK_NULL_HANDLE, "shutdown clears everything" );
}

int main() {
	const char *layers[] = { "VK_LAYER_KHRONOS_validation" }, *ext[] = { VK_EXT_DEBUG_UTILS_EXTENSION_NAME };
	VkDebugUtilsMessengerCreateInfoEXT dbg = {}; dbg.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
	dbg.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; dbg.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; dbg.pfnUserCallback = OnMessage;
	VkValidationFeatureEnableEXT sync = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
	VkValidationFeaturesEXT features = { VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT, &dbg, 1, &sync, 0, NULL };
	VkApplicationInfo app = {}; app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO; app.apiVersion = VK_API_VERSION_1_1;
	VkInstanceCreateInfo i = {}; i.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO; i.pNext = &features; i.pApplicationInfo = &app; i.enabledLayerCount = 1; i.ppEnabledLayerNames = layers; i.enabledExtensionCount = 1; i.ppEnabledExtensionNames = ext;
	if ( vkCreateInstance( &i, NULL, &vk.instance ) ) { puts( "no Vulkan with validation" ); return 2; }
	VkDebugUtilsMessengerEXT messenger;
	( (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr( vk.instance, "vkCreateDebugUtilsMessengerEXT" ) )( vk.instance, &dbg, NULL, &messenger );
	uint32_t one = 1; vkEnumeratePhysicalDevices( vk.instance, &one, &vk.physical_device );
	float priority = 1; VkDeviceQueueCreateInfo q = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, 0, 1, &priority };
	VkDeviceCreateInfo d = {}; d.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO; d.queueCreateInfoCount = 1; d.pQueueCreateInfos = &q;
	VK_CHECK( vkCreateDevice( vk.physical_device, &d, NULL, &vk.device ) );
	vkGetDeviceQueue( vk.device, 0, 0, &vk.queue );
	qvkAllocateDescriptorSets = vkAllocateDescriptorSets;
	qvkAllocateMemory = vkAllocateMemory;
	qvkBindBufferMemory = vkBindBufferMemory;
	qvkBindImageMemory = vkBindImageMemory;
	qvkCmdBeginRenderPass = vkCmdBeginRenderPass;
	qvkCmdBindDescriptorSets = vkCmdBindDescriptorSets;
	qvkCmdBindPipeline = vkCmdBindPipeline;
	qvkCmdDraw = vkCmdDraw;
	qvkCmdEndRenderPass = vkCmdEndRenderPass;
	qvkCmdPipelineBarrier = vkCmdPipelineBarrier;
	qvkCmdPushConstants = vkCmdPushConstants;
	qvkCreateBuffer = vkCreateBuffer;
	qvkCreateDescriptorPool = vkCreateDescriptorPool;
	qvkCreateFramebuffer = vkCreateFramebuffer;
	qvkCreateGraphicsPipelines = vkCreateGraphicsPipelines;
	qvkCreateImage = vkCreateImage;
	qvkCreateImageView = vkCreateImageView;
	qvkCreatePipelineLayout = vkCreatePipelineLayout;
	qvkCreateRenderPass = vkCreateRenderPass;
	qvkCreateSampler = vkCreateSampler;
	qvkCreateShaderModule = vkCreateShaderModule;
	qvkDestroyBuffer = vkDestroyBuffer;
	qvkDestroyDescriptorPool = vkDestroyDescriptorPool;
	qvkDestroyFramebuffer = vkDestroyFramebuffer;
	qvkDestroyImage = vkDestroyImage;
	qvkDestroyImageView = vkDestroyImageView;
	qvkDestroyPipeline = vkDestroyPipeline;
	qvkDestroyPipelineLayout = vkDestroyPipelineLayout;
	qvkDestroyRenderPass = vkDestroyRenderPass;
	qvkDestroySampler = vkDestroySampler;
	qvkDestroyShaderModule = vkDestroyShaderModule;
	qvkFreeMemory = vkFreeMemory;
	qvkGetBufferMemoryRequirements = vkGetBufferMemoryRequirements;
	qvkGetImageMemoryRequirements = vkGetImageMemoryRequirements;
	qvkGetPhysicalDeviceFormatProperties = vkGetPhysicalDeviceFormatProperties;
	qvkGetPhysicalDeviceProperties = vkGetPhysicalDeviceProperties;
	qvkMapMemory = vkMapMemory;
	qvkUpdateDescriptorSets = vkUpdateDescriptorSets;

	ri.Cvar_Get = CvarGet; ri.Printf = Print;
	glConfig.vidWidth = W; glConfig.vidHeight = H; glConfig.stencilBits = 8;
	vk.color_format = VK_FORMAT_R8G8B8A8_UNORM; vk.depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
	vk.fboActive = vk.refractionActive = qtrue; tr.world = (world_t *)&vk; vk.cmd = &vk.tess[0]; vk.cmd_index = 1;

	// as vk_create_subpass_depenencies
	const VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	const VkAccessFlags reads = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	const VkPipelineStageFlags fs = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, xfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
	vk.render_pass.subpass_deps.shader_to_color = { VK_SUBPASS_EXTERNAL, 0, stages | fs | xfer, stages | fs, writes | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, reads | writes | VK_ACCESS_SHADER_READ_BIT, 0 };
	vk.render_pass.subpass_deps.color_to_shader = { 0, VK_SUBPASS_EXTERNAL, stages | fs, stages | fs | xfer, writes | VK_ACCESS_SHADER_READ_BIT, reads | writes | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT, 0 };

	VkDescriptorSetLayoutBinding bind = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL };
	VkDescriptorSetLayoutCreateInfo l = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 1, &bind };
	vkCreateDescriptorSetLayout( vk.device, &l, NULL, &vk.set_layout_sampler );
	bind.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC; bind.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
	vkCreateDescriptorSetLayout( vk.device, &l, NULL, &vk.set_layout_storage );
#include "gamma_vs.inc"
	VkShaderModuleCreateInfo sm = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sizeof( gammaVertex ), gammaVertex };
	vkCreateShaderModule( vk.device, &sm, NULL, &vk.shaders.gamma_vs );
	VkCommandPoolCreateInfo cp = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0 };
	vkCreateCommandPool( vk.device, &cp, NULL, &cmdPool );
	VkCommandBufferAllocateInfo ca = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, cmdPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
	vkAllocateCommandBuffers( vk.device, &ca, &vk.cmd->command_buffer );
	VkFenceCreateInfo fc = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0 }; vkCreateFence( vk.device, &fc, NULL, &fence );
	VkBufferCreateInfo bc = {}; bc.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; bc.size = W * H * 4; bc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; vkCreateBuffer( vk.device, &bc, NULL, &readback );
	VkMemoryRequirements r; vkGetBufferMemoryRequirements( vk.device, readback, &r ); readbackMemory = MB_Allocate( &r, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT );
	vkBindBufferMemory( vk.device, readback, readbackMemory, 0 ); vkMapMemory( vk.device, readbackMemory, 0, VK_WHOLE_SIZE, 0, (void **)&readbackPtr );

	ST_MotionBlurRegister();
	Run( 1 );
	Run( 4 );
	printf( errors ? "FAILED: %d problems\n" : "PASSED\n", errors );
	return errors != 0;
}
