/*
===========================================================================
Copyright (C) 2013 - 2015, OpenJK contributors
Copyright (C) 2026, Devoted and the DevoJK contributors

This file is part of the OpenJK source code.

OpenJK is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, see <http://www.gnu.org/licenses/>.
===========================================================================
*/

/*
Motion blur for the player's view (r_motionBlur 1). The method, its shaders and the matching
of moving models are Devoted's work from DevoJK (https://github.com/DevoAG/DevoJK, commit
91d3b66), after "A Reconstruction Filter for Plausible Motion Blur" (McGuire, Hennessy,
Bukowski, Osman, I3D 2012). Saber Trials made it a self-contained module: it owns its images,
passes and pipelines, creates them the first time blur is switched on, and touches nothing
while it is off. It lives wholly in the client's renderer, so the server's mod doesn't matter.

0. depth     - the distance of each pixel from the eye; lightsaber blades are marked to stay sharp
1. velocity  - each pixel's motion on screen since the previous frame
2. tile      - the longest motion in each tile
3. neighbour - the longest of each tile and its eight neighbours
4. gather    - samples along that motion, weighted by depth and each sample's own motion
5. copy      - the result back into the main colour buffer

It runs after the world, its translucent surfaces and glow, and before the HUD, which stays
sharp. The blur is as long as the motion during r_motionBlurShutter milliseconds, so it looks
the same at any frame rate.
*/

#include "st_motion_blur_program.inc"

#define MB_MAX_ENTS		64
#define MB_MAX_SPHERES	64		// also in st_motion_blur_common.glsl
#define MB_MAX_BLADES	64		// the same

typedef struct {
	float prev_x[4], prev_y[4], prev_w[4];
	float eye[4];
	float strength[4];
	float params[4];
} STMotionBlurPush;
static_assert( sizeof( STMotionBlurPush ) == 96, "motion blur push block must match its shaders" );

typedef struct {
	VkImage			image;
	VkDeviceMemory	memory;
	VkImageView		view;
	VkFramebuffer	framebuffer;
	VkDescriptorSet	descriptor;
	uint32_t		width, height;
} STMotionBlurTarget;

static struct {
	qboolean				ready, failed;
	uint32_t				tileSize;
	STMotionBlurTarget		eyeDepth, velocity, tile, neighbor, result;
	VkRenderPass			depthPass, velocityPass, resultPass;
	VkSampler				sampler;
	VkDescriptorPool		pool;
	VkDescriptorSet			sceneDepthSet, sceneColorSet, modelsSet;
	VkImageView				sceneDepthView;
	VkPipelineLayout		imageLayout, velocityLayout;
	VkPipeline				depthPipe, velocityPipe, tilePipe, neighborPipe, gatherPipe, copyPipe;
	VkBuffer				models;
	VkDeviceMemory			modelsMemory;
	byte					*modelsPtr;
	uint32_t				modelsStride;
} mb;

static struct {
	qboolean		valid;
	const void		*world;
	int				time;
	vec3_t			origin;
	float			clip[16];		// previous projection * view (column-major)
	int				numEnts;
	const void		*entKey[MB_MAX_ENTS];
	vec3_t			entOrigin[MB_MAX_ENTS];
	const void		*ownKey;					// perhaps the player's own model, and since when
	int				ownSince;
} mbPrev;

static struct {
	cvar_t *enable, *shutter, *samples, *radius, *camera, *characters, *player;
} mbCvar;

void ST_MotionBlurRegister( void )
{
	mbCvar.enable = ri.Cvar_Get( "r_motionBlur", "0", CVAR_ARCHIVE, "Motion blur of the 3D view; the HUD stays sharp. Vulkan only, works on any server (0 = off, 1 = on)\nRequires " S_COLOR_CYAN "\\r_fbo 1" );
	mbCvar.shutter = ri.Cvar_Get( "r_motionBlurShutter", "8", CVAR_ARCHIVE, "Motion blur length: the motion during this many milliseconds, the same at any frame rate" );
	mbCvar.samples = ri.Cvar_Get( "r_motionBlurSamples", "12", CVAR_ARCHIVE, "Motion blur samples per pixel, 4 to 32: more is smoother and slower" );
	mbCvar.radius = ri.Cvar_Get( "r_motionBlurRadius", "32", CVAR_ARCHIVE | CVAR_LATCH, "Longest motion blur in pixels at 1080p (scaled with the resolution), 8 to 64" );
	mbCvar.camera = ri.Cvar_Get( "r_motionBlurCamera", "0.5", CVAR_ARCHIVE, "Motion blur from the camera's own moving and turning, 0 to 2" );
	mbCvar.characters = ri.Cvar_Get( "r_motionBlurCharacters", "3", CVAR_ARCHIVE, "Motion blur from other players' and NPCs' own motion, 0 to 6" );
	mbCvar.player = ri.Cvar_Get( "r_motionBlurPlayer", "0.1", CVAR_ARCHIVE, "Motion blur of your own character in third person, 0 to 2" );
}

// The scene depth has to be readable by a shader. Returns 0 where the device can't do that.
VkImageUsageFlags ST_MotionBlurDepthUsage( VkSampleCountFlagBits samples )
{
	VkPhysicalDeviceProperties props;
	VkFormatProperties format;

	qvkGetPhysicalDeviceProperties( vk.physical_device, &props );
	qvkGetPhysicalDeviceFormatProperties( vk.physical_device, vk.depth_format, &format );
	mb.failed = !( props.limits.sampledImageDepthSampleCounts & samples )
		|| !( format.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT ) ? qtrue : qfalse;
	return mb.failed ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT;
}

//
// resources
//
static VkDeviceMemory MB_Allocate( const VkMemoryRequirements *reqs, VkMemoryPropertyFlags flags )
{
	VkMemoryAllocateInfo info = {};
	VkDeviceMemory memory;
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = reqs->size;
	info.memoryTypeIndex = vk_find_memory_type( reqs->memoryTypeBits, flags );
	VK_CHECK( qvkAllocateMemory( vk.device, &info, NULL, &memory ) );
	return memory;
}

static VkRenderPass MB_CreatePass( VkFormat format )
{
	VkAttachmentDescription color = {};
	VkAttachmentReference ref = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
	VkSubpassDescription subpass = {};
	VkSubpassDependency deps[2] = { vk.render_pass.subpass_deps.shader_to_color, vk.render_pass.subpass_deps.color_to_shader };
	VkRenderPassCreateInfo info = {};
	VkRenderPass pass;

	color.format = format;
	color.samples = VK_SAMPLE_COUNT_1_BIT;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;		// every pass covers its whole image
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &ref;
	info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	info.attachmentCount = 1;
	info.pAttachments = &color;
	info.subpassCount = 1;
	info.pSubpasses = &subpass;
	info.dependencyCount = 2;
	info.pDependencies = deps;
	VK_CHECK( qvkCreateRenderPass( vk.device, &info, NULL, &pass ) );
	return pass;
}

static VkImageView MB_CreateView( VkImage image, VkFormat format, VkImageAspectFlags aspect )
{
	VkImageViewCreateInfo info = {};
	VkImageView view;
	info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	info.image = image;
	info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	info.format = format;
	info.subresourceRange.aspectMask = aspect;
	info.subresourceRange.levelCount = 1;
	info.subresourceRange.layerCount = 1;
	VK_CHECK( qvkCreateImageView( vk.device, &info, NULL, &view ) );
	return view;
}

static VkDescriptorSet MB_CreateImageSet( VkDescriptorPool pool, VkSampler sampler, VkImageView view, VkImageLayout layout )
{
	VkDescriptorSetAllocateInfo alloc = {};
	VkDescriptorImageInfo image = { sampler, view, layout };
	VkWriteDescriptorSet write = {};
	VkDescriptorSet set;
	alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	alloc.descriptorPool = pool;
	alloc.descriptorSetCount = 1;
	alloc.pSetLayouts = &vk.set_layout_sampler;
	VK_CHECK( qvkAllocateDescriptorSets( vk.device, &alloc, &set ) );
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = set;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	write.pImageInfo = &image;
	qvkUpdateDescriptorSets( vk.device, 1, &write, 0, NULL );
	return set;
}

static void MB_CreateTarget( STMotionBlurTarget *t, VkDescriptorPool pool, VkSampler sampler, VkRenderPass pass, VkFormat format,
	uint32_t width, uint32_t height )
{
	VkImageCreateInfo image = {};
	VkFramebufferCreateInfo fb = {};
	VkMemoryRequirements reqs;

	t->width = width;
	t->height = height;
	image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image.imageType = VK_IMAGE_TYPE_2D;
	image.format = format;
	image.extent.width = width;
	image.extent.height = height;
	image.extent.depth = 1;
	image.mipLevels = 1;
	image.arrayLayers = 1;
	image.samples = VK_SAMPLE_COUNT_1_BIT;
	image.tiling = VK_IMAGE_TILING_OPTIMAL;
	image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	VK_CHECK( qvkCreateImage( vk.device, &image, NULL, &t->image ) );
	qvkGetImageMemoryRequirements( vk.device, t->image, &reqs );
	t->memory = MB_Allocate( &reqs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT );
	VK_CHECK( qvkBindImageMemory( vk.device, t->image, t->memory, 0 ) );
	t->view = MB_CreateView( t->image, format, VK_IMAGE_ASPECT_COLOR_BIT );

	fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	fb.renderPass = pass;
	fb.attachmentCount = 1;
	fb.pAttachments = &t->view;
	fb.width = width;
	fb.height = height;
	fb.layers = 1;
	VK_CHECK( qvkCreateFramebuffer( vk.device, &fb, NULL, &t->framebuffer ) );
	t->descriptor = MB_CreateImageSet( pool, sampler, t->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL );
}

static VkPipeline MB_CreatePipeline( const uint32_t *code, size_t codeSize, VkPipelineLayout layout, VkRenderPass pass,
	uint32_t width, uint32_t height, VkSampleCountFlagBits samples )
{
	VkShaderModuleCreateInfo module = {};
	VkPipelineShaderStageCreateInfo stages[2] = {};
	VkPipelineVertexInputStateCreateInfo vertex = {};
	VkPipelineInputAssemblyStateCreateInfo assembly = {};
	VkViewport viewport = { 0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f };
	VkRect2D scissor = { { 0, 0 }, { width, height } };
	VkPipelineViewportStateCreateInfo view = {};
	VkPipelineRasterizationStateCreateInfo raster = {};
	VkPipelineMultisampleStateCreateInfo multisample = {};
	VkPipelineDepthStencilStateCreateInfo depth = {};
	VkPipelineColorBlendAttachmentState attachment = {};
	VkPipelineColorBlendStateCreateInfo blend = {};
	VkGraphicsPipelineCreateInfo info = {};
	VkShaderModule fs;
	VkPipeline pipeline;

	module.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	module.codeSize = codeSize;
	module.pCode = code;
	VK_CHECK( qvkCreateShaderModule( vk.device, &module, NULL, &fs ) );

	for ( int i = 0; i < 2; i++ ) {
		stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
		stages[i].module = i ? fs : vk.shaders.gamma_vs;
		stages[i].pName = "main";
	}
	vertex.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
	view.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	view.viewportCount = 1;
	view.pViewports = &viewport;
	view.scissorCount = 1;
	view.pScissors = &scissor;
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
	raster.lineWidth = 1.0f;
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = samples;
	multisample.minSampleShading = 1.0f;
	depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;	// everything off
	depth.depthCompareOp = VK_COMPARE_OP_ALWAYS;
	depth.maxDepthBounds = 1.0f;
	attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.attachmentCount = 1;
	blend.pAttachments = &attachment;

	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.stageCount = 2;
	info.pStages = stages;
	info.pVertexInputState = &vertex;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &view;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = &depth;
	info.pColorBlendState = &blend;
	info.layout = layout;
	info.renderPass = pass;
	info.basePipelineIndex = -1;
	VK_CHECK( qvkCreateGraphicsPipelines( vk.device, vk.pipelineCache, 1, &info, NULL, &pipeline ) );
	qvkDestroyShaderModule( vk.device, fs, NULL );
	return pipeline;
}

static VkPipelineLayout MB_CreateLayout( const VkDescriptorSetLayout *sets, uint32_t count )
{
	VkPushConstantRange range = { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof( STMotionBlurPush ) };
	VkPipelineLayoutCreateInfo info = {};
	VkPipelineLayout layout;
	info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	info.setLayoutCount = count;
	info.pSetLayouts = sets;
	info.pushConstantRangeCount = 1;
	info.pPushConstantRanges = &range;
	VK_CHECK( qvkCreatePipelineLayout( vk.device, &info, NULL, &layout ) );
	return layout;
}

static void MB_CreateModelsBuffer( void )
{
	const VkDeviceSize size = ( MB_MAX_SPHERES * 2 + MB_MAX_BLADES * 3 ) * 4 * sizeof( float );
	VkPhysicalDeviceProperties props;
	VkBufferCreateInfo buffer = {};
	VkMemoryRequirements reqs;
	VkDescriptorSetAllocateInfo alloc = {};
	VkDescriptorBufferInfo range = {};
	VkWriteDescriptorSet write = {};

	qvkGetPhysicalDeviceProperties( vk.physical_device, &props );
	mb.modelsStride = (uint32_t)PAD( size, props.limits.minStorageBufferOffsetAlignment );
	buffer.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer.size = (VkDeviceSize)mb.modelsStride * NUM_COMMAND_BUFFERS;
	buffer.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	VK_CHECK( qvkCreateBuffer( vk.device, &buffer, NULL, &mb.models ) );
	qvkGetBufferMemoryRequirements( vk.device, mb.models, &reqs );
	mb.modelsMemory = MB_Allocate( &reqs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT );
	VK_CHECK( qvkBindBufferMemory( vk.device, mb.models, mb.modelsMemory, 0 ) );
	VK_CHECK( qvkMapMemory( vk.device, mb.modelsMemory, 0, VK_WHOLE_SIZE, 0, (void **)&mb.modelsPtr ) );

	alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	alloc.descriptorPool = mb.pool;
	alloc.descriptorSetCount = 1;
	alloc.pSetLayouts = &vk.set_layout_storage;
	VK_CHECK( qvkAllocateDescriptorSets( vk.device, &alloc, &mb.modelsSet ) );
	range.buffer = mb.models;
	range.range = size;
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = mb.modelsSet;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
	write.pBufferInfo = &range;
	qvkUpdateDescriptorSets( vk.device, 1, &write, 0, NULL );
}

static void MB_Create( void )
{
	const uint32_t width = glConfig.vidWidth, height = glConfig.vidHeight;
	const float radius = Com_Clamp( 8.0f, 64.0f, mbCvar.radius->value );
	const VkFormat velocityFormat = VK_FORMAT_R16G16_SFLOAT;
	VkDescriptorSetLayout sets[4];
	VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1 } };
	VkDescriptorPoolCreateInfo pool = {};
	VkSamplerCreateInfo sampler = {};

	mb.tileSize = (uint32_t)Q_max( 4, (int)( radius * height / 1080.0f + 0.5f ) );
	const uint32_t tilesX = ( width + mb.tileSize - 1 ) / mb.tileSize, tilesY = ( height + mb.tileSize - 1 ) / mb.tileSize;

	pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool.maxSets = 8;
	pool.poolSizeCount = 2;
	pool.pPoolSizes = sizes;
	VK_CHECK( qvkCreateDescriptorPool( vk.device, &pool, NULL, &mb.pool ) );
	sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;	// nearest; the shaders only fetch texels
	sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK( qvkCreateSampler( vk.device, &sampler, NULL, &mb.sampler ) );

	mb.depthPass = MB_CreatePass( VK_FORMAT_R32_SFLOAT );
	mb.velocityPass = MB_CreatePass( velocityFormat );
	mb.resultPass = MB_CreatePass( vk.color_format );
	MB_CreateTarget( &mb.eyeDepth, mb.pool, mb.sampler, mb.depthPass, VK_FORMAT_R32_SFLOAT, width, height );
	MB_CreateTarget( &mb.velocity, mb.pool, mb.sampler, mb.velocityPass, velocityFormat, width, height );
	MB_CreateTarget( &mb.tile, mb.pool, mb.sampler, mb.velocityPass, velocityFormat, tilesX, tilesY );
	MB_CreateTarget( &mb.neighbor, mb.pool, mb.sampler, mb.velocityPass, velocityFormat, tilesX, tilesY );
	MB_CreateTarget( &mb.result, mb.pool, mb.sampler, mb.resultPass, vk.color_format, width, height );
	mb.sceneDepthView = MB_CreateView( vk.depth_image, vk.depth_format, VK_IMAGE_ASPECT_DEPTH_BIT );
	mb.sceneDepthSet = MB_CreateImageSet( mb.pool, mb.sampler, mb.sceneDepthView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL );
	mb.sceneColorSet = MB_CreateImageSet( mb.pool, mb.sampler, vk.color_image_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL );
	MB_CreateModelsBuffer();

	sets[0] = sets[1] = sets[2] = sets[3] = vk.set_layout_sampler;
	mb.imageLayout = MB_CreateLayout( sets, 4 );
	sets[1] = vk.set_layout_storage;
	mb.velocityLayout = MB_CreateLayout( sets, 2 );

	const VkSampleCountFlagBits one = VK_SAMPLE_COUNT_1_BIT;
	mb.depthPipe = vk.msaaActive
		? MB_CreatePipeline( stMotionBlurDepthMSCode, sizeof( stMotionBlurDepthMSCode ), mb.velocityLayout, mb.depthPass, width, height, one )
		: MB_CreatePipeline( stMotionBlurDepthCode, sizeof( stMotionBlurDepthCode ), mb.velocityLayout, mb.depthPass, width, height, one );
	mb.velocityPipe = MB_CreatePipeline( stMotionBlurVelocityCode, sizeof( stMotionBlurVelocityCode ), mb.velocityLayout, mb.velocityPass, width, height, one );
	mb.tilePipe = MB_CreatePipeline( stMotionBlurTileCode, sizeof( stMotionBlurTileCode ), mb.imageLayout, mb.velocityPass, tilesX, tilesY, one );
	mb.neighborPipe = MB_CreatePipeline( stMotionBlurNeighborCode, sizeof( stMotionBlurNeighborCode ), mb.imageLayout, mb.velocityPass, tilesX, tilesY, one );
	mb.gatherPipe = MB_CreatePipeline( stMotionBlurGatherCode, sizeof( stMotionBlurGatherCode ), mb.imageLayout, mb.resultPass, width, height, one );
	mb.copyPipe = MB_CreatePipeline( stMotionBlurCopyCode, sizeof( stMotionBlurCopyCode ), mb.imageLayout, vk.render_pass.refraction.extract.handle, width, height, (VkSampleCountFlagBits)vkSamples );
	mb.ready = qtrue;
	ri.Printf( PRINT_ALL, "Motion blur: %ux%u, %u pixel tiles, %ix MSAA\n", width, height, mb.tileSize, vkSamples );
}

// Called with the device idle, together with the scene's own images.
void ST_MotionBlurShutdown( void )
{
	if ( vk.device != VK_NULL_HANDLE && mb.pool != VK_NULL_HANDLE ) {
		STMotionBlurTarget *targets[] = { &mb.eyeDepth, &mb.velocity, &mb.tile, &mb.neighbor, &mb.result };
		VkPipeline pipelines[] = { mb.depthPipe, mb.velocityPipe, mb.tilePipe, mb.neighborPipe, mb.gatherPipe, mb.copyPipe };
		for ( VkPipeline p : pipelines )
			qvkDestroyPipeline( vk.device, p, NULL );
		qvkDestroyPipelineLayout( vk.device, mb.imageLayout, NULL );
		qvkDestroyPipelineLayout( vk.device, mb.velocityLayout, NULL );
		for ( STMotionBlurTarget *t : targets ) {
			qvkDestroyFramebuffer( vk.device, t->framebuffer, NULL );
			qvkDestroyImageView( vk.device, t->view, NULL );
			qvkDestroyImage( vk.device, t->image, NULL );
			qvkFreeMemory( vk.device, t->memory, NULL );
		}
		qvkDestroyImageView( vk.device, mb.sceneDepthView, NULL );
		qvkDestroyRenderPass( vk.device, mb.depthPass, NULL );
		qvkDestroyRenderPass( vk.device, mb.velocityPass, NULL );
		qvkDestroyRenderPass( vk.device, mb.resultPass, NULL );
		qvkDestroyBuffer( vk.device, mb.models, NULL );
		qvkFreeMemory( vk.device, mb.modelsMemory, NULL );
		qvkDestroySampler( vk.device, mb.sampler, NULL );
		qvkDestroyDescriptorPool( vk.device, mb.pool, NULL );
	}
	Com_Memset( &mb, 0, sizeof( mb ) );
	mbPrev.valid = qfalse;
}

//
// motion of the camera and the models
//
// column-major 4x4: out = a * b
static void MB_Mul( const float *a, const float *b, float *out )
{
	for ( int c = 0; c < 4; c++ ) {
		for ( int r = 0; r < 4; r++ ) {
			out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1]
				+ a[2 * 4 + r] * b[c * 4 + 2] + a[3 * 4 + r] * b[c * 4 + 3];
		}
	}
}

// inverse of a rotation + translation (the world-to-eye matrix)
static void MB_RigidInverse( const float *m, float *out )
{
	for ( int c = 0; c < 3; c++ ) {
		for ( int r = 0; r < 3; r++ )
			out[c * 4 + r] = m[r * 4 + c];
		out[c * 4 + 3] = 0.0f;
	}
	for ( int r = 0; r < 3; r++ )
		out[12 + r] = -( out[0 * 4 + r] * m[12] + out[1 * 4 + r] * m[13] + out[2 * 4 + r] * m[14] );
	out[15] = 1.0f;
}

static void MB_TransformPoint( const float *m, const vec3_t in, vec3_t out )
{
	for ( int r = 0; r < 3; r++ )
		out[r] = m[0 * 4 + r] * in[0] + m[1 * 4 + r] * in[1] + m[2 * 4 + r] * in[2] + m[12 + r];
}

static void MB_TransformDir( const float *m, const vec3_t in, vec3_t out )
{
	for ( int r = 0; r < 3; r++ )
		out[r] = m[0 * 4 + r] * in[0] + m[1 * 4 + r] * in[1] + m[2 * 4 + r] * in[2];
}

// the projection as the Vulkan pipelines use it (y flipped), times the world-to-eye matrix
static void MB_CurrentClip( float *out )
{
	float proj[16];
	Com_Memcpy( proj, backEnd.viewParms.projectionMatrix, sizeof( proj ) );
	proj[5] = -proj[5];
	MB_Mul( proj, backEnd.viewParms.world.modelViewMatrix, out );
}

static qboolean MB_IsMover( const refEntity_t *e )
{
	return e->reType == RT_MODEL && e->ghoul2 != NULL
		&& !( e->renderfx & ( RF_FIRST_PERSON | RF_DEPTHHACK | RF_THIRD_PERSON ) ) ? qtrue : qfalse;
}

typedef struct {
	const refEntity_t	*e;
	vec3_t				move;
	float				dist;
	qboolean			own;
} mbMover_t;

static int MB_CompareMovers( const void *a, const void *b )
{
	const float da = ( (const mbMover_t *)a )->dist, db = ( (const mbMover_t *)b )->dist;
	return da < db ? -1 : da > db ? 1 : 0;
}

static void MB_AddSphere( float *data, int *count, const float *mv, const vec3_t centre, float radius,
	const vec3_t moveEye, qboolean own )
{
	if ( *count >= MB_MAX_SPHERES )
		return;
	float *sphere = data + *count * 4;
	float *move = data + MB_MAX_SPHERES * 4 + *count * 4;
	vec3_t eye;
	MB_TransformPoint( mv, centre, eye );
	sphere[0] = eye[0]; sphere[1] = eye[1]; sphere[2] = eye[2]; sphere[3] = radius;
	move[0] = moveEye[0]; move[1] = moveEye[1]; move[2] = moveEye[2]; move[3] = own ? 1.0f : 0.0f;
	( *count )++;
}

/*
How far the middle of the view passes from a standing model, or -1 when the model isn't
close in front of the camera.
*/
static float MB_OffCentre( const refEntity_t *e )
{
	const float *axis = backEnd.viewParms.ori.axis[0];
	vec3_t dir;
	VectorSubtract( e->origin, backEnd.viewParms.ori.origin, dir );
	const float dist = VectorLength( dir ), ahead = DotProduct( dir, axis );
	if ( dist >= 256.0f || dist <= 1.0f || ahead <= 0.25f * dist )
		return -1.0f;

	// the nearest height above the model's origin, from its middle to well over its head
	const float level = axis[0] * axis[0] + axis[1] * axis[1];
	const float up = Com_Clamp( 0.0f, 80.0f, level > 0.01f ? ( axis[0] * dir[0] + axis[1] * dir[1] ) * axis[2] / level - dir[2] : 0.0f );
	dir[2] += up;
	VectorMA( dir, -DotProduct( dir, axis ), axis, dir );
	return VectorLength( dir );
}

/*
The player's own model in third person. The game's camera looks straight at a spot above it,
so it is the nearest model that stays in the middle of the view for a while. Someone who
only runs through the middle isn't it, and in first person nothing is: there the own model
is in the scene for mirrors only.
*/
static const void *MB_FindOwn( void )
{
	const refEntity_t *found = NULL;
	float foundDist = 0.0f;

	for ( int i = 0; i < backEnd.refdef.num_entities; i++ ) {
		const refEntity_t *e = &backEnd.refdef.entities[i].e;
		if ( e->reType == RT_MODEL && e->ghoul2 && ( e->renderfx & RF_THIRD_PERSON ) ) {
			found = NULL;
			break;
		}
		if ( !MB_IsMover( e ) )
			continue;
		const float off = MB_OffCentre( e ), dist = Distance( e->origin, backEnd.viewParms.ori.origin );
		if ( off < 0.0f )
			continue;
		if ( e->ghoul2 == mbPrev.ownKey && off < 48.0f ) {
			found = e;
			foundDist = -1.0f;		// kept
		} else if ( off < 32.0f && ( !found || dist < foundDist ) ) {
			found = e;
			foundDist = dist;
		}
	}

	const void *key = found ? found->ghoul2 : NULL;
	if ( key != mbPrev.ownKey || backEnd.refdef.time < mbPrev.ownSince ) {
		mbPrev.ownKey = key;
		mbPrev.ownSince = backEnd.refdef.time;
	}
	return backEnd.refdef.time - mbPrev.ownSince >= 400 ? key : NULL;
}

/*
The moving models of this frame, matched to the previous frame by their model instance,
nearest first, each as two spheres (body and legs) with its own motion. The player's own
model is kept even when standing still, so turning the camera around it, however fast,
doesn't blur it either.
*/
static int MB_SetMovers( float *data, const float *mv )
{
	static mbMover_t movers[MB_MAX_ENTS];
	const void *own = MB_FindOwn();
	int numMovers = 0;

	for ( int i = 0; i < backEnd.refdef.num_entities && numMovers < MB_MAX_ENTS; i++ ) {
		const refEntity_t *e = &backEnd.refdef.entities[i].e;
		if ( !MB_IsMover( e ) )
			continue;
		for ( int j = 0; j < mbPrev.numEnts; j++ ) {
			if ( mbPrev.entKey[j] != e->ghoul2 )
				continue;
			mbMover_t *m = &movers[numMovers];
			VectorSubtract( e->origin, mbPrev.entOrigin[j], m->move );
			const float len = VectorLength( m->move );
			m->e = e;
			m->own = e->ghoul2 == own ? qtrue : qfalse;
			m->dist = Distance( e->origin, backEnd.viewParms.ori.origin );
			// a longer step is a respawn or teleport
			if ( len <= 256.0f && ( len >= 0.25f || m->own ) )
				numMovers++;
			break;
		}
	}
	qsort( movers, numMovers, sizeof( movers[0] ), MB_CompareMovers );

	int count = 0;
	for ( int i = 0; i < numMovers && count + 2 <= MB_MAX_SPHERES; i++ ) {
		const mbMover_t *m = &movers[i];
		const float scale = m->e->modelScale[2] > 0.0f ? m->e->modelScale[2] : 1.0f;
		vec3_t moveEye, body, legs;
		MB_TransformDir( mv, m->move, moveEye );
		VectorCopy( m->e->origin, body );
		body[2] += 14.0f * scale;
		VectorCopy( m->e->origin, legs );
		legs[2] -= 12.0f * scale;
		MB_AddSphere( data, &count, mv, body, 30.0f * scale, moveEye, m->own );
		MB_AddSphere( data, &count, mv, legs, 18.0f * scale, moveEye, m->own );
	}
	return count;
}

/*
A blade between two eye-space points, and the part of the screen it covers, so that other
pixels can skip it.
*/
static void MB_AddBlade( float *blade, const vec3_t start, const vec3_t end, float radius, const float *eye )
{
	const float *points[2] = { start, end };
	float *screen = blade + 8;
	screen[0] = screen[1] = 1e6f;
	screen[2] = screen[3] = -1e6f;
	for ( int i = 0; i < 2; i++ ) {
		const float *p = points[i];
		if ( -p[2] < radius + 1.0f ) {		// it reaches the eye: anywhere
			screen[0] = screen[1] = -1e6f;
			screen[2] = screen[3] = 1e6f;
			break;
		}
		for ( int corner = 0; corner < 8; corner++ ) {
			const float dist = -p[2] + ( corner & 4 ? radius : -radius );
			const float x = ( p[0] - eye[1] + ( corner & 1 ? radius : -radius ) ) / ( dist * eye[0] );
			const float y = ( p[1] + ( corner & 2 ? radius : -radius ) ) / ( dist * eye[2] );
			screen[0] = Q_min( screen[0], x );
			screen[1] = Q_min( screen[1], y );
			screen[2] = Q_max( screen[2], x );
			screen[3] = Q_max( screen[3], y );
		}
	}
	VectorCopy( start, blade );
	blade[3] = radius;
	VectorCopy( end, blade + 4 );
	blade[7] = 0.0f;
}

/*
Lightsaber blades and other beams: a glow along its axis, a line, or Saber Trials' black
blade, a 40 unit long model whose glow reaches 4.6 times its own width.
*/
static int MB_SetBlades( float *data, const float *mv, const float *eye )
{
	int count = 0;
	for ( int i = 0; i < backEnd.refdef.num_entities && count < MB_MAX_BLADES; i++ ) {
		const refEntity_t *e = &backEnd.refdef.entities[i].e;
		vec3_t end, eyeStart, eyeEnd;
		float radius = e->radius;
		if ( e->renderfx & RF_THIRD_PERSON )
			continue;
		if ( e->reType == RT_SABER_GLOW )
			VectorMA( e->origin, e->saberLength, e->axis[0], end );
		else if ( e->reType == RT_LINE )
			VectorCopy( e->oldorigin, end );
		else if ( e->reType == RT_MODEL && e->customShader
			&& !Q_stricmp( R_GetShaderByHandle( e->customShader )->name, "gfx/st_crystals/blackVolume" ) ) {
			VectorMA( e->origin, 40.0f, e->axis[2], end );
			radius = 4.6f * VectorLength( e->axis[0] );
		} else
			continue;
		MB_TransformPoint( mv, e->origin, eyeStart );
		MB_TransformPoint( mv, end, eyeEnd );
		MB_AddBlade( data + count * 12, eyeStart, eyeEnd, Com_Clamp( 0.5f, 8.0f, radius ), eye );
		count++;
	}
	return count;
}

static void MB_RememberFrame( const float *clip )
{
	mbPrev.valid = qtrue;
	mbPrev.world = tr.world;
	mbPrev.time = backEnd.refdef.time;
	VectorCopy( backEnd.viewParms.ori.origin, mbPrev.origin );
	Com_Memcpy( mbPrev.clip, clip, sizeof( mbPrev.clip ) );

	mbPrev.numEnts = 0;
	for ( int i = 0; i < backEnd.refdef.num_entities && mbPrev.numEnts < MB_MAX_ENTS; i++ ) {
		const refEntity_t *e = &backEnd.refdef.entities[i].e;
		if ( !MB_IsMover( e ) )
			continue;
		mbPrev.entKey[mbPrev.numEnts] = e->ghoul2;
		VectorCopy( e->origin, mbPrev.entOrigin[mbPrev.numEnts] );
		mbPrev.numEnts++;
	}
}

static void MB_Pass( VkRenderPass pass, const STMotionBlurTarget *target, VkPipeline pipeline, VkPipelineLayout layout,
	const VkDescriptorSet *sets, uint32_t numSets, const STMotionBlurPush *push )
{
	vk_begin_render_pass( pass, target->framebuffer, qfalse, target->width, target->height );
	qvkCmdBindPipeline( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline );
	qvkCmdBindDescriptorSets( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, numSets, sets, 0, NULL );
	qvkCmdPushConstants( vk.cmd->command_buffer, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof( *push ), push );
	qvkCmdDraw( vk.cmd->command_buffer, 4, 1, 0, 0 );
	vk_end_render_pass();
}

static void MB_DepthBarrier( qboolean toShader )
{
	const VkImageLayout attachment = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, readOnly = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	const VkPipelineStageFlags tests = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	const VkPipelineStageFlags shader = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	VkImageMemoryBarrier b = {};
	b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	b.srcAccessMask = toShader ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : 0;
	b.dstAccessMask = toShader ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	b.oldLayout = toShader ? attachment : readOnly;
	b.newLayout = toShader ? readOnly : attachment;
	b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	b.image = vk.depth_image;
	b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | ( glConfig.stencilBits > 0 ? VK_IMAGE_ASPECT_STENCIL_BIT : 0 );
	b.subresourceRange.levelCount = 1;
	b.subresourceRange.layerCount = 1;
	qvkCmdPipelineBarrier( vk.cmd->command_buffer, toShader ? tests : shader, toShader ? shader : tests, 0, 0, NULL, 0, NULL, 1, &b );
}

// the main view's pipeline, descriptor sets, push constants and dynamic state, as they were
static void MB_RestoreState( void )
{
	vk.cmd->depth_range = DEPTH_RANGE_COUNT;
	Com_Memset( &vk.cmd->scissor_rect, 0, sizeof( vk.cmd->scissor_rect ) );

	if ( vk.cmd->last_pipeline == VK_NULL_HANDLE )
		return;

	qvkCmdBindPipeline( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.cmd->last_pipeline );
	vk_update_mvp( NULL );

	uint32_t offsets[VK_DESC_UNIFORM_COUNT], offset_count;
	for ( uint32_t i = 0; i < ( ( vk.maxBoundDescriptorSets >= VK_DESC_COUNT ) ? VK_DESC_COUNT : 4 ); i++ ) {
		if ( vk.cmd->descriptor_set.current[i] == VK_NULL_HANDLE )
			continue;
		if ( i == VK_DESC_UNIFORM ) {
			offset_count = 0;
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_MAIN_BINDING];
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_CAMERA_BINDING];
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_ENTITY_BINDING];
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_BONES_BINDING];
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_FOGS_BINDING];
			offsets[offset_count++] = vk.cmd->descriptor_set.offset[VK_DESC_UNIFORM_GLOBAL_BINDING];
			qvkCmdBindDescriptorSets( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, i, 1, &vk.cmd->descriptor_set.current[i], offset_count, offsets );
		} else {
			qvkCmdBindDescriptorSets( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, i, 1, &vk.cmd->descriptor_set.current[i], 0, NULL );
		}
	}
}

/*
Called once a view's world is drawn, inside whatever pass drew it last. Leaves a pass on the
main framebuffer open for whatever the frame draws next.
*/
void ST_MotionBlur( void )
{
	if ( !mbCvar.enable || !mbCvar.enable->integer || !vk.fboActive || !vk.refractionActive || mb.failed ) {
		mbPrev.valid = qfalse;
		return;
	}

	// the player's own view only: no menu models, sky portals, mirrors
	if ( !tr.world || ( backEnd.refdef.rdflags & ( RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_HYPERSPACE ) )
		|| backEnd.viewParms.portalView != PV_NONE )
		return;

	float clip[16];
	MB_CurrentClip( clip );

	const int dt = backEnd.refdef.time - mbPrev.time;
	const qboolean usable = mbPrev.valid && mbPrev.world == tr.world && dt > 0 && dt < 250
		&& Distance( mbPrev.origin, backEnd.viewParms.ori.origin ) < 256.0f
		&& mbCvar.shutter->value > 0.0f ? qtrue : qfalse;

	if ( !usable ) {
		MB_RememberFrame( clip );
		return;
	}
	if ( !mb.ready )
		MB_Create();

	STMotionBlurPush push;
	Com_Memset( &push, 0, sizeof( push ) );

	// previous clip = previous projection * previous view * inverse of this view (rows x, y, w)
	const float *mv = backEnd.viewParms.world.modelViewMatrix;
	float inv[16], m[16];
	MB_RigidInverse( mv, inv );
	MB_Mul( mbPrev.clip, inv, m );
	for ( int c = 0; c < 4; c++ ) {
		push.prev_x[c] = m[c * 4 + 0];
		push.prev_y[c] = m[c * 4 + 1];
		push.prev_w[c] = m[c * 4 + 3];
	}

	// eye position from the pixel and its depth:
	// x = d * ( ax * ndc.x ) + cx,  y = d * ay * ndc.y,  z = -d
	const float *p = backEnd.viewParms.projectionMatrix;
	push.eye[0] = p[0] != 0.0f ? 1.0f / p[0] : 1.0f;			// ax
	push.eye[1] = p[0] != 0.0f ? -p[12] / p[0] : 0.0f;			// cx
	push.eye[2] = p[5] != 0.0f ? -1.0f / p[5] : 1.0f;			// ay (y is flipped)

	push.strength[0] = Com_Clamp( 0.0f, 2.0f, mbCvar.camera->value );
	push.strength[1] = Com_Clamp( 0.0f, 6.0f, mbCvar.characters->value );
	push.strength[2] = Com_Clamp( 0.0f, 2.0f, mbCvar.player->value );

	// the motion during the shutter time, whatever the frame rate
	push.params[1] = Com_Clamp( 0.0f, 1.5f, mbCvar.shutter->value / (float)dt );

	// this frame's moving models and blades, in its own slice of the buffer
	const uint32_t modelsOffset = vk.cmd_index * mb.modelsStride;
	float *models = (float *)( mb.modelsPtr + modelsOffset );
	push.eye[3] = (float)MB_SetMovers( models, mv );
	push.params[0] = (float)MB_SetBlades( models + MB_MAX_SPHERES * 2 * 4, mv, push.eye );
	MB_RememberFrame( clip );

	VkDescriptorSet sets[4];
	vk_end_render_pass();

	// 0. eye depth. This and the next pass read the models.
	qvkCmdBindDescriptorSets( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mb.velocityLayout, 1, 1, &mb.modelsSet, 1, &modelsOffset );
	MB_DepthBarrier( qtrue );
	push.params[2] = p[10];
	push.params[3] = p[14];
	MB_Pass( mb.depthPass, &mb.eyeDepth, mb.depthPipe, mb.velocityLayout, &mb.sceneDepthSet, 1, &push );
	MB_DepthBarrier( qfalse );

	push.params[2] = (float)mb.tileSize;
	push.params[3] = (float)Com_Clampi( 4, 32, mbCvar.samples->integer );

	// 1. velocity
	MB_Pass( mb.velocityPass, &mb.velocity, mb.velocityPipe, mb.velocityLayout, &mb.eyeDepth.descriptor, 1, &push );

	// 2. tiles, 3. neighbours
	MB_Pass( mb.velocityPass, &mb.tile, mb.tilePipe, mb.imageLayout, &mb.velocity.descriptor, 1, &push );
	MB_Pass( mb.velocityPass, &mb.neighbor, mb.neighborPipe, mb.imageLayout, &mb.tile.descriptor, 1, &push );

	// 4. gather
	sets[0] = mb.sceneColorSet;
	sets[1] = mb.velocity.descriptor;
	sets[2] = mb.neighbor.descriptor;
	sets[3] = mb.eyeDepth.descriptor;
	MB_Pass( mb.resultPass, &mb.result, mb.gatherPipe, mb.imageLayout, sets, 4, &push );

	// 5. back into the main colour buffer. This pass keeps the picture and depth, and exists
	// whenever offscreen rendering does.
	vk_begin_post_blend_render_pass( vk.render_pass.refraction.extract.handle, qfalse );
	qvkCmdBindPipeline( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mb.copyPipe );
	qvkCmdBindDescriptorSets( vk.cmd->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mb.imageLayout, 0, 1, &mb.result.descriptor, 0, NULL );
	qvkCmdPushConstants( vk.cmd->command_buffer, mb.imageLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof( push ), &push );
	qvkCmdDraw( vk.cmd->command_buffer, 4, 1, 0, 0 );

	MB_RestoreState();
}
