/*
===========================================================================
Copyright (C) 2013 - 2015, OpenJK contributors
Copyright (C) 2026 - 2027, Devoted and the DevoJK contributors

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
Soft smoke, fire and flashes (r_softSprites) and smoke that takes the light around it
(r_smokeLight). Both ideas come from Devoted's DevoJK (https://github.com/DevoAG/DevoJK,
commit 91d3b66): r_devoSoftSprites and r_devoSmokeLight. The smoke light is adapted from its
RB_DevoSmokeLight. The soft edges are Saber Trials' own way of doing the same thing.

An effect sprite is a flat picture, so where it meets a floor or wall it used to end in a
hard line. Now its shader compares its distance with that of the scene behind it and fades
it out as the two meet. The scene's distance is copied once per view, just before the first
such sprite, when everything solid has been drawn. A view without sprites costs nothing.

A flash right on a wall must not fade away altogether. Every soft sprite is therefore moved
a few units towards the eye, in a way that leaves it in the same place and at the same size
on screen: it is still mostly there where it touches, and fades out over what used to be
hidden. The depth test stays on, so things in front of a sprite keep their smooth edges.
*/

#include "st_soft_effects_program.inc"

enum { SOFT_NONE, SOFT_RGB, SOFT_ALPHA, SOFT_ALL, SOFT_WHITE, SOFT_GREY };	// also in gen_frag.tmpl

#define SOFT_SHADERS 7

static struct {
	qboolean			ready;
	qboolean			captured;		// the depth is that of the view being drawn
	STMotionBlurTarget	eyeDepth;
	VkRenderPass		depthPass;
	VkSampler			sampler;
	VkDescriptorPool	pool;
	VkDescriptorSet		sceneDepthSet;
	VkImageView			sceneDepthView;
	VkPipelineLayout	layout;
	VkPipeline			depthPipe;
	VkShaderModule		vs[SOFT_SHADERS][2], fs[SOFT_SHADERS][2];
} soft;

static cvar_t *softSprites, *smokeLight;

void ST_SoftEffectsRegister( void )
{
	softSprites = ri.Cvar_Get( "r_softSprites", "1", CVAR_ARCHIVE, "Soft edges where smoke, fire and flashes meet floors and walls (0 = off, 1 = on)\nRequires " S_COLOR_CYAN "\\r_fbo 1" );
	smokeLight = ri.Cvar_Get( "r_smokeLight", "1", CVAR_ARCHIVE, "Smoke takes the light of the room and of nearby sabers and explosions (0 = off, 1 = on)" );
}

static void Soft_Create( void )
{
	const uint32_t width = glConfig.vidWidth, height = glConfig.vidHeight;
	VkDescriptorPoolSize size = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 };
	VkDescriptorPoolCreateInfo pool = {};
	VkSamplerCreateInfo sampler = {};

	pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool.maxSets = 2;
	pool.poolSizeCount = 1;
	pool.pPoolSizes = &size;
	VK_CHECK( qvkCreateDescriptorPool( vk.device, &pool, NULL, &soft.pool ) );
	sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;	// nearest; the shaders only fetch texels
	sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK( qvkCreateSampler( vk.device, &sampler, NULL, &soft.sampler ) );
	soft.depthPass = MB_CreatePass( VK_FORMAT_R32_SFLOAT );
	MB_CreateTarget( &soft.eyeDepth, soft.pool, soft.sampler, soft.depthPass, VK_FORMAT_R32_SFLOAT, width, height );
	soft.sceneDepthView = MB_CreateView( vk.depth_image, vk.depth_format, VK_IMAGE_ASPECT_DEPTH_BIT );
	soft.sceneDepthSet = MB_CreateImageSet( soft.pool, soft.sampler, soft.sceneDepthView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL );
	soft.layout = MB_CreateLayout( &vk.set_layout_sampler, 1 );
	soft.depthPipe = vk.msaaActive
		? MB_CreatePipeline( stSoftDepthMSCode, sizeof( stSoftDepthMSCode ), soft.layout, soft.depthPass, width, height, VK_SAMPLE_COUNT_1_BIT )
		: MB_CreatePipeline( stSoftDepthCode, sizeof( stSoftDepthCode ), soft.layout, soft.depthPass, width, height, VK_SAMPLE_COUNT_1_BIT );
	soft.ready = qtrue;
}

// Called with the device idle, together with the scene's own images.
void ST_SoftEffectsShutdown( void )
{
	if ( vk.device != VK_NULL_HANDLE ) {
		for ( int i = 0; i < SOFT_SHADERS; i++ ) {
			for ( int fog = 0; fog < 2; fog++ ) {
				qvkDestroyShaderModule( vk.device, soft.vs[i][fog], NULL );
				qvkDestroyShaderModule( vk.device, soft.fs[i][fog], NULL );
			}
		}
	}
	if ( vk.device != VK_NULL_HANDLE && soft.pool != VK_NULL_HANDLE ) {
		for ( int i = 0; i < NUM_COMMAND_BUFFERS; i++ ) {
			if ( vk.tess[i].descriptor_set.current[VK_DESC_TEXTURE2] == soft.eyeDepth.descriptor )
				vk.tess[i].descriptor_set.current[VK_DESC_TEXTURE2] = VK_NULL_HANDLE;
		}
		qvkDestroyPipeline( vk.device, soft.depthPipe, NULL );
		qvkDestroyPipelineLayout( vk.device, soft.layout, NULL );
		qvkDestroyFramebuffer( vk.device, soft.eyeDepth.framebuffer, NULL );
		qvkDestroyImageView( vk.device, soft.eyeDepth.view, NULL );
		qvkDestroyImage( vk.device, soft.eyeDepth.image, NULL );
		qvkFreeMemory( vk.device, soft.eyeDepth.memory, NULL );
		qvkDestroyImageView( vk.device, soft.sceneDepthView, NULL );
		qvkDestroyRenderPass( vk.device, soft.depthPass, NULL );
		qvkDestroySampler( vk.device, soft.sampler, NULL );
		qvkDestroyDescriptorPool( vk.device, soft.pool, NULL );
	}
	Com_Memset( &soft, 0, sizeof( soft ) );
}

void ST_SoftBeginView( void )
{
	soft.captured = qfalse;
}

/*
Have the scene's distances ready for the view being drawn. Interrupts the main pass the first
time a view needs them, and continues it with its picture and depth as they were.
*/
static qboolean Soft_Capture( void )
{
	if ( soft.captured )
		return qtrue;
	if ( !vk.fboActive || !vk.refractionActive || mb.failed || vk.renderPassIndex != RENDER_PASS_MAIN || backEnd.isGlowPass )
		return qfalse;
	// the player's own view only: no menu models, sky portals, mirrors
	if ( !tr.world || ( backEnd.refdef.rdflags & ( RDF_NOWORLDMODEL | RDF_SKYBOXPORTAL | RDF_HYPERSPACE ) )
		|| backEnd.viewParms.portalView != PV_NONE )
		return qfalse;
	if ( !soft.ready )
		Soft_Create();

	STMotionBlurPush push;
	Com_Memset( &push, 0, sizeof( push ) );
	push.params[2] = backEnd.viewParms.projectionMatrix[10];
	push.params[3] = backEnd.viewParms.projectionMatrix[14];

	vk_end_render_pass();
	MB_DepthBarrier( qtrue );
	MB_Pass( soft.depthPass, &soft.eyeDepth, soft.depthPipe, soft.layout, &soft.sceneDepthSet, 1, &push );
	MB_DepthBarrier( qfalse );

	// this pass keeps the picture and depth, and exists whenever offscreen rendering does
	vk_begin_post_blend_render_pass( vk.render_pass.refraction.extract.handle, qfalse );
	vk.renderPassIndex = RENDER_PASS_MAIN;
	MB_RestoreState();
	vk_update_mvp( NULL );
	soft.captured = qtrue;
	return qtrue;
}

// What has to fade for a blended surface to disappear.
static int Soft_Blend( uint32_t stateBits )
{
	if ( stateBits & ( GLS_DEPTHMASK_TRUE | GLS_DEPTHTEST_DISABLE | GLS_DEPTHFUNC_EQUAL | GLS_POLYMODE_LINE ) )
		return SOFT_NONE;
	const uint32_t src = stateBits & GLS_SRCBLEND_BITS, dst = stateBits & GLS_DSTBLEND_BITS;
	if ( src == GLS_SRCBLEND_ONE && dst == GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA )
		return SOFT_ALL;
	if ( ( src == GLS_SRCBLEND_SRC_ALPHA || src == GLS_SRCBLEND_ZERO ) && dst == GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA )
		return SOFT_ALPHA;
	if ( dst == GLS_DSTBLEND_ONE && ( src == GLS_SRCBLEND_ONE || src == GLS_SRCBLEND_SRC_ALPHA || src == GLS_SRCBLEND_DST_COLOR ) )
		return SOFT_RGB;
	if ( dst == GLS_DSTBLEND_ONE_MINUS_SRC_COLOR && ( src == GLS_SRCBLEND_ONE || src == GLS_SRCBLEND_ZERO ) )
		return SOFT_RGB;
	if ( ( src == GLS_SRCBLEND_DST_COLOR && dst == GLS_DSTBLEND_ZERO ) || ( src == GLS_SRCBLEND_ZERO && dst == GLS_DSTBLEND_SRC_COLOR ) )
		return SOFT_WHITE;
	if ( src == GLS_SRCBLEND_DST_COLOR && dst == GLS_DSTBLEND_SRC_COLOR )
		return SOFT_GREY;
	return SOFT_NONE;
}

// the soft shader that matches a normal one, or -1
static int Soft_Shader( Vk_Shader_Type type )
{
	switch ( type ) {
		case TYPE_SINGLE_TEXTURE_IDENTITY:			return 0;
		case TYPE_SINGLE_TEXTURE_FIXED_COLOR:		return 1;
		case TYPE_SINGLE_TEXTURE:					return 2;
		case TYPE_MULTI_TEXTURE_ADD2_IDENTITY:
		case TYPE_MULTI_TEXTURE_MUL2_IDENTITY:		return 3;
		case TYPE_MULTI_TEXTURE_ADD2_FIXED_COLOR:
		case TYPE_MULTI_TEXTURE_MUL2_FIXED_COLOR:	return 4;
		case TYPE_MULTI_TEXTURE_MUL2:
		case TYPE_MULTI_TEXTURE_ADD2_1_1:
		case TYPE_MULTI_TEXTURE_ADD2:				return 5;
		case TYPE_BLEND2_ADD:
		case TYPE_BLEND2_MUL:
		case TYPE_BLEND2_ALPHA:
		case TYPE_BLEND2_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_MIX_ALPHA:
		case TYPE_BLEND2_MIX_ONE_MINUS_ALPHA:
		case TYPE_BLEND2_DST_COLOR_SRC_ALPHA:		return 6;
		default:									return -1;
	}
}

static VkShaderModule Soft_Module( const STSoftCode *code )
{
	VkShaderModuleCreateInfo info = {};
	VkShaderModule module;
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = code->size;
	info.pCode = code->words;
	VK_CHECK( qvkCreateShaderModule( vk.device, &info, NULL, &module ) );
	return module;
}

// the shaders of a pipeline whose definition has .soft set
void ST_SoftShaders( const Vk_Pipeline_Def *def, VkShaderModule **vs, VkShaderModule **fs )
{
	const int i = Soft_Shader( def->shader_type ), fog = def->fog_stage ? 1 : 0;
	if ( soft.vs[i][fog] == VK_NULL_HANDLE ) {
		soft.vs[i][fog] = Soft_Module( &stSoftVertex[i][fog] );
		soft.fs[i][fog] = Soft_Module( &stSoftFragment[i][fog] );
	}
	*vs = &soft.vs[i][fog];
	*fs = &soft.fs[i][fog];
}

/*
Called for each stage about to be drawn. Gives the soft version of its pipeline when the
whole batch is soft sprites, and the same pipeline otherwise.
*/
uint32_t ST_SoftPipeline( uint32_t pipeline )
{
	if ( !tess.stSoftVerts || tess.stSoftVerts != tess.numVertexes || !soft.captured )
		return pipeline;
	Vk_Pipeline_Def def;
	vk_get_pipeline_def( pipeline, &def );
	def.soft = Soft_Blend( def.state_bits );
	if ( !def.soft || Soft_Shader( def.shader_type ) < 0 || def.vbo_ghoul2 || def.vbo_mdv )
		return pipeline;
	vk_update_descriptor( VK_DESC_TEXTURE2, soft.eyeDepth.descriptor );
	return vk_find_pipeline_ext( 0, &def, qfalse );
}

static qboolean Soft_Wanted( void )
{
	if ( !softSprites->integer || !tess.shader->numUnfoggedPasses || tess.shader->numDeforms || tess.shader->useDistortion )
		return qfalse;
	for ( int i = 0; i < tess.shader->numUnfoggedPasses; i++ ) {
		const shaderStage_t *stage = tess.shader->stages[i];
		if ( !stage || !stage->active )
			break;
		if ( !Soft_Blend( stage->stateBits ) || Soft_Shader( vk.pipelines[stage->vk_pipeline[0]].def.shader_type ) < 0 )
			return qfalse;
	}
	return Soft_Capture();
}

static void Soft_Edges( int firstVert, qboolean flat )
{
	const refEntity_t *e = &backEnd.currentEntity->e;

	// all of a batch or none of it: RB_ResetSurfaceGeometry starts the count again
	if ( tess.stSoftVerts != firstVert || !Soft_Wanted() )
		return;
	tess.stSoftVerts += 4;

	// drawn over or in front of everything on purpose
	if ( e->renderfx & ( RF_DEPTHHACK | RF_NODEPTH | RF_FIRST_PERSON ) ) {
		for ( int i = 0; i < 4; i++ )
			tess.xyz[firstVert + i][3] = 0.0f;
		return;
	}

	/*
	How many units the fade takes, and how many of them the sprite moves towards the eye.
	Never more than 12, or smoke would show through a thin wall it is behind.
	One lying flat, such as a shockwave on a floor, stays as strong as it was.
	*/
	const qboolean smoke = Soft_Blend( tess.shader->stages[0]->stateBits ) == SOFT_ALPHA ? qtrue : qfalse;
	const float half = 0.5f * fabsf( e->radius );
	const float fade = flat ? Com_Clamp( 1.0f, 12.0f, half ) : Com_Clamp( 1.0f, smoke ? 48.0f : 20.0f, ( smoke ? 1.6f : 1.0f ) * half );
	float move = flat ? fade : Q_min( 0.65f * fade, 10.0f );

	vec3_t dir;
	VectorSubtract( e->origin, backEnd.viewParms.ori.origin, dir );
	const float dist = DotProduct( dir, backEnd.viewParms.ori.axis[0] );
	move = dist > 1.0f ? Q_min( move, 0.25f * dist ) / dist : 0.0f;
	for ( int i = 0; i < 4; i++ ) {
		float *xyz = tess.xyz[firstVert + i];
		for ( int k = 0; k < 3; k++ )
			xyz[k] += ( backEnd.viewParms.ori.origin[k] - xyz[k] ) * move;
		xyz[3] = fade;
	}
}

/*
Smoke, dust and steam, lit as round puffs: each corner takes the light from its own side.
The colour of a puff is that of a well lit one, so the room's light only darkens it, and not
below about half: some light always scatters through. Lights nearby add their own colour.
One that would become brighter than white keeps the light's colour and takes less of its own,
so white smoke beside a red saber turns red and not just whiter.
*/
static void Soft_SmokeLight( int firstVert, const vec3_t left, const vec3_t up )
{
	if ( !smokeLight->integer || backEnd.isGlowPass || !tr.world || ( backEnd.refdef.rdflags & RDF_NOWORLDMODEL )
		|| tess.shader->numUnfoggedPasses < 1 || !tess.shader->stages[0] )
		return;
	const shaderStage_t *stage = tess.shader->stages[0];
	if ( ( stage->stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) != ( GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA ) )
		return;
	if ( stage->bundle[0].rgbGen != CGEN_VERTEX && stage->bundle[0].rgbGen != CGEN_EXACT_VERTEX )
		return;

	vec3_t origin, dirs[4], light[4];
	VectorCopy( backEnd.currentEntity->e.origin, origin );

	// the corners in RB_AddQuadStampExt's order: out from the middle, tipped towards the eye
	const float sl[4] = { 1, -1, -1, 1 }, su[4] = { 1, 1, -1, -1 };
	for ( int c = 0; c < 4; c++ ) {
		VectorScale( left, sl[c], dirs[c] );
		VectorMA( dirs[c], su[c], up, dirs[c] );
		VectorNormalize( dirs[c] );
		VectorScale( dirs[c], 0.8f, dirs[c] );
		VectorMA( dirs[c], -0.6f, backEnd.viewParms.ori.axis[0], dirs[c] );
		VectorNormalize( dirs[c] );
	}

	vec3_t ambient, directed, dir;
	if ( R_LightForPoint( origin, ambient, directed, dir ) ) {
		for ( int c = 0; c < 4; c++ ) {
			const float wrap = Com_Clamp( 0.0f, 1.0f, DotProduct( dirs[c], dir ) * 0.6f + 0.4f );
			for ( int k = 0; k < 3; k++ )
				light[c][k] = 0.45f + 0.55f * Com_Clamp( 0.0f, 1.0f, ( ambient[k] + directed[k] * wrap ) * ( 1.65f / 255.0f ) );
		}
	} else {
		for ( int c = 0; c < 4; c++ )
			VectorSet( light[c], 1.0f, 1.0f, 1.0f );
	}

	for ( int i = 0; r_dynamiclight->integer && i < backEnd.refdef.num_dlights; i++ ) {
		const dlight_t *dl = &backEnd.refdef.dlights[i];
		vec3_t at, d;
		VectorCopy( dl->origin, at );
		if ( dl->linear ) {		// a line of light: its nearest point
			vec3_t along, to;
			VectorSubtract( dl->origin2, dl->origin, along );
			VectorSubtract( origin, dl->origin, to );
			const float len = DotProduct( along, along );
			if ( len > 0.0f )
				VectorMA( dl->origin, Com_Clamp( 0.0f, 1.0f, DotProduct( to, along ) / len ), along, at );
		}
		VectorSubtract( at, origin, d );
		const float dist = VectorNormalize( d );
		if ( dl->radius <= 0.0f || dist >= dl->radius )
			continue;
		const float att = ( 1.0f - dist / dl->radius ) * ( 1.0f - dist / dl->radius );
		for ( int c = 0; c < 4; c++ ) {
			const float wrap = Com_Clamp( 0.0f, 1.0f, DotProduct( dirs[c], d ) * 0.6f + 0.4f );
			VectorMA( light[c], att * wrap * 2.5f, dl->color, light[c] );
		}
	}

	for ( int c = 0; c < 4; c++ ) {
		byte *color = tess.vertexColors[firstVert + c];
		vec3_t lit;
		for ( int k = 0; k < 3; k++ )
			lit[k] = color[k] * light[c][k];
		const float most = Q_max( lit[0], Q_max( lit[1], lit[2] ) ), scale = most > 255.0f ? 255.0f / most : 1.0f;
		for ( int k = 0; k < 3; k++ )
			color[k] = (byte)Com_Clampi( 0, 255, (int)( lit[k] * scale + 0.5f ) );
	}
}

// Called with the four vertexes of an effect's quad just added to the batch.
void ST_SoftEffect( const vec3_t left, const vec3_t up, qboolean flat )
{
	const int firstVert = tess.numVertexes - 4;
	if ( backEnd.currentEntity->e.reType == RT_SPRITE )
		Soft_SmokeLight( firstVert, left, up );
	Soft_Edges( firstVert, flat );
}
