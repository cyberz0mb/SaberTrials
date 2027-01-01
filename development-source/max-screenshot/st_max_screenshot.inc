/*
===========================================================================
Copyright (C) 2026 - 2027, Saber Trials contributors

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
One picture in the best quality there is: screenshot_max [name].

The idea of a "full render" command comes from Devoted's DevoJK (fullrender). DevoJK restarts
the video with higher settings and back again. This draws the very same frame many times
instead, each time moved by a fraction of a pixel, and puts the results together:

- every pixel of the picture is the average of r_maxShotSamples others, which smooths all
  edges, also those inside textures, and everything that glitters
- r_maxShotScale makes the picture itself larger than the screen: each pass is then drawn
  for one of the 4, 9 or 16 pixels that take the place of one on screen
- for that one frame, models and curves have all their detail and textures their sharpest filter

Nothing is restarted or saved, and time stands still, so it works anywhere, online too.
*/

#include <png.h>

void R_ScreenshotFilename( char *buf, int bufSize, const char *ext );
void vk_update_descriptor_set( image_t *image, qboolean mipmap );

#define SHOT_MAX_SCALE 4

static struct {
	qboolean	requested, active;
	qboolean	drawing;			// one of the passes, and not an ordinary frame
	qboolean	collected;			// the last pass was read back
	char		name[MAX_OSPATH];
	int			width, height;		// of the screen
	int			scale, samples;
	int			cell[2];			// which pixel of the larger picture the pass is for
	float		jitter[2];			// of this pass, in pixels of the screen: right and down
	VkSampler	sampler[VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER + 1];
	uint16_t	*sum;				// top row first
	byte		*pixels;
} shot;

#define SHOT_SETTINGS 5

static struct {
	cvar_t		*var;
	float		value;				// for the picture
	float		savedValue;
	int			savedInteger;
} shotSettings[SHOT_SETTINGS];

static cvar_t *shotScale, *shotSamples, *shotPhoto;
static int shotTime;

void ST_MaxShotRegister( void )
{
	shotScale = ri.Cvar_Get( "r_maxShotScale", "0", CVAR_ARCHIVE, "Size of a screenshot_max picture: 1 to 4 times the screen (0 = twice the screen up to 2560x1600, and the screen itself above that)" );
	shotSamples = ri.Cvar_Get( "r_maxShotSamples", "16", CVAR_ARCHIVE, "How often screenshot_max draws each pixel, 4 to 64: more is smoother and slower" );
	shotPhoto = ri.Cvar_Get( "r_maxShotPhotoMode", "1", CVAR_ARCHIVE, "Photo Mode takes its pictures in the best quality (0 = off, 1 = on)" );
	Com_Memset( &shot, 0, sizeof( shot ) );
	Com_Memset( shotSettings, 0, sizeof( shotSettings ) );
	shotSettings[0].var = r_lodbias;
	shotSettings[1].var = r_lodscale;
	shotSettings[1].value = 20.0f;
	shotSettings[2].var = r_lodCurveError;
	shotSettings[2].value = 10000.0f;
	shotSettings[3].var = mbCvar.samples;
	shotSettings[3].value = 32.0f;
	shotSettings[4].var = r_autolodscalevalue;
}

void ST_MaxShot_f( void )
{
	if ( shot.requested )
		return;
	if ( ri.Cvar_VariableIntegerValue( "cl_avidemo" ) > 0 ) {
		ri.Printf( PRINT_ALL, "screenshot_max doesn't work while a video is being recorded.\n" );
		return;
	}
	if ( ri.Cmd_Argc() == 2 && Q_stricmp( ri.Cmd_Argv( 1 ), "silent" ) )
		Com_sprintf( shot.name, sizeof( shot.name ), "screenshots/%s.png", ri.Cmd_Argv( 1 ) );
	else
		R_ScreenshotFilename( shot.name, sizeof( shot.name ), "png" );
	shot.requested = qtrue;
}

// Photo Mode asks for an ordinary PNG. Its pictures are for keeping, so they get the best.
qboolean ST_MaxShotPhoto( void )
{
	if ( !shotPhoto->integer || !ri.Cvar_VariableIntegerValue( "st_photoMode" ) || ri.Cvar_VariableIntegerValue( "cl_avidemo" ) > 0 )
		return qfalse;
	ST_MaxShot_f();
	return qtrue;
}

// ---- hooks that are neutral outside of a picture

// The world stands still: rain and snow don't fall on between the passes.
qboolean ST_MaxShotFrozen( void ) { return shot.drawing; }

// Move a 3D view by this pass's fraction of a pixel.
void ST_MaxShotJitter( void )
{
	viewParms_t *view = &backEnd.viewParms;
	if ( !shot.drawing || view->viewportWidth <= 0 || view->viewportHeight <= 0 )
		return;
	view->projectionMatrix[8] += 2.0f * shot.jitter[0] / view->viewportWidth;
	view->projectionMatrix[9] += 2.0f * shot.jitter[1] / view->viewportHeight;
}

// The same for what is drawn flat on the screen.
void ST_MaxShotJitter2D( float *mvp )
{
	if ( !shot.drawing )
		return;
	mvp[12] -= 2.0f * shot.jitter[0] / glConfig.vidWidth;
	mvp[13] -= 2.0f * shot.jitter[1] / glConfig.vidHeight;
}

// ---- taking the picture

static qboolean Shot_HasMipmaps( const image_t *image )
{
	return image && ( image->flags & IMGFLAG_MIPMAP ) && image->descriptor_set != VK_NULL_HANDLE && image->view != VK_NULL_HANDLE ? qtrue : qfalse;
}

/*
Textures at their sharpest: the full anisotropic filter, and the detail that the larger
picture has room for. The old samplers stay, so putting them back is only a matter of
pointing the images at them again.
*/
static void Shot_SharpenTextures( void )
{
	vk_wait_idle();
	for ( uint32_t i = 0; i < tr.images.count; i++ ) {
		image_t *image = tr.images.items[i];
		if ( !Shot_HasMipmaps( image ) || (size_t)image->wrapClampMode >= ARRAY_LEN( shot.sampler ) )
			continue;
		VkSampler *sampler = &shot.sampler[image->wrapClampMode];
		if ( *sampler == VK_NULL_HANDLE ) {
			VkSamplerCreateInfo info = {};
			info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
			info.magFilter = info.minFilter = VK_FILTER_LINEAR;
			info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
			info.addressModeU = info.addressModeV = info.addressModeW = image->wrapClampMode;
			info.mipLodBias = -0.5f - log2f( (float)shot.scale );
			info.anisotropyEnable = vk.samplerAnisotropy ? VK_TRUE : VK_FALSE;
			info.maxAnisotropy = vk.samplerAnisotropy ? Q_min( 16.0f, vk.maxAnisotropy ) : 1.0f;
			info.maxLod = VK_LOD_CLAMP_NONE;
			VK_CHECK( qvkCreateSampler( vk.device, &info, NULL, sampler ) );
		}
		VkDescriptorImageInfo source = { *sampler, image->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		VkWriteDescriptorSet write = {};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = image->descriptor_set;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		write.pImageInfo = &source;
		qvkUpdateDescriptorSets( vk.device, 1, &write, 0, NULL );
	}
}

// Everything as it was. Also when a frame was cut short by an error or a video restart.
void ST_MaxShotEnd( void )
{
	if ( !shot.active )
		return;
	for ( int i = 0; i < SHOT_SETTINGS; i++ ) {
		if ( shotSettings[i].var ) {
			shotSettings[i].var->value = shotSettings[i].savedValue;
			shotSettings[i].var->integer = shotSettings[i].savedInteger;
		}
	}
	vk_wait_idle();
	for ( uint32_t i = 0; i < tr.images.count; i++ ) {
		image_t *image = tr.images.items[i];
		if ( Shot_HasMipmaps( image ) )
			vk_update_descriptor_set( image, qtrue );
	}
	for ( size_t i = 0; i < ARRAY_LEN( shot.sampler ); i++ )
		qvkDestroySampler( vk.device, shot.sampler[i], NULL );
	free( shot.sum );
	free( shot.pixels );
	Com_Memset( &shot, 0, sizeof( shot ) );
}

// Before anything of the frame is added: give it all the detail there is.
void ST_MaxShotBeginFrame( void )
{
	ST_MaxShotEnd();	// only after an error
	if ( !shot.requested )
		return;
	shot.requested = qfalse;
	if ( ri.VK_IsMinimized() ) {
		ri.Printf( PRINT_WARNING, "screenshot_max can't take a picture of a minimized game.\n" );
		return;
	}

	shot.width = gls.captureWidth;
	shot.height = gls.captureHeight;
	shot.samples = Com_Clampi( 4, 64, shotSamples->integer );
	shot.scale = Com_Clampi( 0, SHOT_MAX_SCALE, shotScale->integer );
	if ( !shot.scale )
		shot.scale = shot.width * shot.height <= 2560 * 1600 ? 2 : 1;
	const size_t pixels = (size_t)shot.width * shot.height;
	shot.sum = (uint16_t *)calloc( pixels * shot.scale * shot.scale * 3, sizeof( uint16_t ) );
	shot.pixels = (byte *)malloc( (size_t)shot.width * Q_max( shot.height, shot.scale ) * 3 );	// a pass, and later a row
	if ( !shot.sum || !shot.pixels ) {
		ri.Printf( PRINT_WARNING, "screenshot_max: not enough memory. Try a smaller r_maxShotScale.\n" );
		free( shot.sum );
		free( shot.pixels );
		Com_Memset( &shot, 0, sizeof( shot ) );
		return;
	}

	shot.active = qtrue;
	for ( int i = 0; i < SHOT_SETTINGS; i++ ) {
		cvar_t *var = shotSettings[i].var;
		if ( !var )
			continue;
		// only what the renderer sees: nothing is saved, and the game isn't told
		shotSettings[i].savedValue = var->value;
		shotSettings[i].savedInteger = var->integer;
		var->value = shotSettings[i].value;
		var->integer = (int)shotSettings[i].value;
	}
	Shot_SharpenTextures();
}

static int Shot_Milliseconds( void )
{
	return shotTime;
}

// the usual evenly spread points
static float Shot_Halton( int i, int base )
{
	float f = 1.0f, r = 0.0f;
	for ( ; i > 0; i /= base ) {
		f /= base;
		r += f * ( i % base );
	}
	return r;
}

// A pass has been drawn, and is about to be shown: add it to the picture.
void ST_MaxShotCollect( void )
{
	if ( !shot.drawing || gls.captureWidth != shot.width || gls.captureHeight != shot.height )
		return;
	vk_read_pixels( shot.pixels, shot.width, shot.height );		// bottom row first
	const int scale = shot.scale, row = shot.width * scale * 3;
	for ( int y = 0; y < shot.height; y++ ) {
		const byte *in = shot.pixels + (size_t)( shot.height - 1 - y ) * shot.width * 3;
		uint16_t *out = shot.sum + (size_t)( y * scale + shot.cell[1] ) * row + shot.cell[0] * 3;
		if ( scale == 1 ) {
			for ( int i = 0; i < row; i++ )
				out[i] += in[i];
			continue;
		}
		for ( int x = 0; x < shot.width; x++, in += 3, out += scale * 3 ) {
			out[0] += in[0];
			out[1] += in[1];
			out[2] += in[2];
		}
	}
	shot.collected = qtrue;
}

static void Shot_PNGWrite( png_structp png, png_bytep data, png_size_t length )
{
	ri.FS_Write( data, (int)length, *(fileHandle_t *)png_get_io_ptr( png ) );
}

static void Shot_PNGFlush( png_structp )
{
}

// RE_SavePNG would squeeze a large picture for many seconds to make it a tenth smaller.
static qboolean Shot_Save( void )
{
	const int width = shot.width * shot.scale, height = shot.height * shot.scale;
	const qboolean gamma = glConfig.deviceSupportsGamma && !glConfigExt.doGammaCorrectionWithShaders ? qtrue : qfalse;
	fileHandle_t file = ri.FS_FOpenFileWrite( shot.name, qtrue );
	if ( !file )
		return qfalse;
	volatile qboolean good = qfalse;
	png_structp png = png_create_write_struct( PNG_LIBPNG_VER_STRING, NULL, NULL, NULL );
	png_infop info = png ? png_create_info_struct( png ) : NULL;
	if ( info && !setjmp( png_jmpbuf( png ) ) ) {
		png_set_write_fn( png, &file, Shot_PNGWrite, Shot_PNGFlush );
		png_set_IHDR( png, info, width, height, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT );
		png_set_compression_level( png, 3 );
		png_write_info( png, info );
		for ( int y = 0; y < height; y++ ) {
			const uint16_t *in = shot.sum + (size_t)y * width * 3;
			for ( int i = 0; i < width * 3; i++ )
				shot.pixels[i] = (byte)( ( in[i] + shot.samples / 2 ) / shot.samples );
			if ( gamma )
				R_GammaCorrect( shot.pixels, width * 3 );
			png_write_row( png, shot.pixels );
		}
		png_write_end( png, info );
		good = qtrue;
	}
	if ( png )
		png_destroy_write_struct( &png, &info );
	ri.FS_FCloseFile( file );
	return good;
}

/*
The frame is complete and waits in the command list. Draw it once for every sample, then
leave it to be drawn and shown the ordinary way. Each pass has to find everything as the
first one did, or lightning and the like would be a blur of many different bolts.
*/
void ST_MaxShotEndFrame( void )
{
	if ( !shot.active )
		return;

	renderCommandList_t *list = &backEndData->commands;
	( (byteAlias_t *)&list->cmds[list->used] )->ui = RC_END_OF_LIST;

	const size_t entitiesSize = sizeof( backEndData->entities );
	void *entities = malloc( entitiesSize );
	const decltype( mbPrev ) before = mbPrev;
	const int mask = backEnd.screenshotMask;
	const int groups = tr.ss.groups_count;
	int ( *const milliseconds )( void ) = ri.Milliseconds;
	qboolean good = entities ? qtrue : qfalse;

	if ( entities )
		Com_Memcpy( entities, backEndData->entities, entitiesSize );
	shotTime = milliseconds();
	ri.Milliseconds = Shot_Milliseconds;
	shot.drawing = qtrue;
	for ( int i = 0; i < shot.samples && good; i++ ) {
		for ( int cell = 0; cell < shot.scale * shot.scale && good; cell++ ) {
			shot.cell[0] = cell % shot.scale;
			shot.cell[1] = cell / shot.scale;
			shot.jitter[0] = ( shot.cell[0] + Shot_Halton( i + 1, 2 ) ) / shot.scale - 0.5f;
			shot.jitter[1] = ( shot.cell[1] + Shot_Halton( i + 1, 3 ) ) / shot.scale - 0.5f;
			// a pass is lost when the buffers turn out to be too small for it and have to grow
			shot.collected = qfalse;
			for ( int attempt = 0; attempt < 4 && !shot.collected; attempt++ ) {
				Rand_Init( shotTime );
				backEnd.screenshotMask = SCREENSHOT_ST_MAX;
				RB_ExecuteRenderCommands( list->cmds );
				Com_Memcpy( backEndData->entities, entities, entitiesSize );
				mbPrev = before;
				tr.ss.groups_count = groups;
			}
			good = shot.collected;
		}
	}
	shot.drawing = qfalse;
	backEnd.screenshotMask = mask;
	ri.Milliseconds = milliseconds;
	free( entities );

	char name[MAX_OSPATH];
	Q_strncpyz( name, shot.name, sizeof( name ) );
	const int width = shot.width * shot.scale, height = shot.height * shot.scale;
	good = good && Shot_Save() ? qtrue : qfalse;
	ST_MaxShotEnd();
	if ( good )
		ri.Printf( PRINT_ALL, "Wrote %s (%i x %i)\n", name, width, height );
	else
		ri.Printf( PRINT_WARNING, "screenshot_max couldn't take the picture.\n" );
}
