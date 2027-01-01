// Loads the real Vulkan renderer without the game, builds a small room as a map, and draws
// smoke and flashes in it. See check.py.
#define VK_NO_PROTOTYPES
#include "vulkan/vulkan.h"
#include "qcommon/q_shared.h"
#include "qcommon/qcommon.h"
#include "qcommon/qfiles.h"
#include "rd-common/tr_public.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <dlfcn.h>
#include <functional>
#include <map>
#include <png.h>
#include <string>
#include <unistd.h>
#include <vector>

typedef std::vector<byte> Bytes;

static std::map<std::string, Bytes> files;
static std::map<std::string, cvar_t> cvars;
static std::map<std::string, std::string> wanted;	// settings made before the renderer asks
static std::map<std::string, xcommand_t> commands;
static std::vector<std::string> arguments;
static Bytes picture;
static std::string pictureName;
static PFN_vkGetInstanceProcAddr instanceProc;
static refexport_t *re;
static int failures, width = 640, height = 480;

static void Check( bool ok, const char *what )
{
	printf( "  %s   %s\n", ok ? "ok  " : "FAIL", what );
	failures += !ok;
}

// ---- what the renderer asks of the engine

static void Print( int level, const char *format, ... )
{
	if ( level < PRINT_WARNING && !getenv( "VERBOSE" ) )
		return;
	va_list args;
	va_start( args, format );
	vprintf( format, args );
	va_end( args );
}

static void OPrint( const char *format, ... ) {}

[[noreturn]] static void Fail( int level, const char *format, ... )
{
	va_list args;
	va_start( args, format );
	vprintf( format, args );
	va_end( args );
	printf( "\nRENDERER ERROR\n" );
	fflush( stdout );
	_exit( 1 );
}

static int Milliseconds()
{
	static const auto start = std::chrono::steady_clock::now();
	return (int)std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() - start ).count();
}

static cvar_t *SetCvar( const char *name, const char *value )
{
	cvar_t &var = cvars[name];
	if ( !var.name )
		var.name = strdup( name );
	var.string = strdup( value );
	var.value = (float)atof( value );
	var.integer = atoi( value );
	var.modified = qtrue;
	var.modificationCount++;
	return &var;
}

static cvar_t *GetCvar( const char *name, const char *value, uint32_t flags, const char * )
{
	if ( !cvars.count( name ) )
		SetCvar( name, wanted.count( name ) ? wanted[name].c_str() : value );
	return &cvars[name];
}

static long ReadFile( const char *name, void **buffer )
{
	const auto file = files.find( name );
	if ( file == files.end() ) {
		if ( buffer )
			*buffer = nullptr;
		return -1;
	}
	if ( buffer ) {
		byte *copy = (byte *)calloc( 1, file->second.size() + 1 );
		memcpy( copy, file->second.data(), file->second.size() );
		*buffer = copy;
	}
	return (long)file->second.size();
}

static void WriteFile( const char *name, const void *data, int size )
{
	picture.assign( (const byte *)data, (const byte *)data + size );
}

static char **ListFiles( const char *folder, const char *extension, int *count )
{
	char **list = (char **)calloc( 2, sizeof( char * ) );
	*count = 0;
	if ( !strcmp( folder, "shaders" ) )
		list[( *count )++] = strdup( "test.shader" );
	return list;
}

static window_t CreateTestWindow( const windowDesc_t *, glconfig_t *config )
{
	config->vidWidth = width;
	config->vidHeight = height;
	config->colorBits = 32;
	config->depthBits = 24;
	config->stencilBits = 8;
	config->displayFrequency = 60;
	return {};
}

static qboolean CreateSurface( void *instance, void **surface )
{
	VkHeadlessSurfaceCreateInfoEXT info = { VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT };
	const auto create = (PFN_vkCreateHeadlessSurfaceEXT)instanceProc( (VkInstance)instance, "vkCreateHeadlessSurfaceEXT" );
	return create && create( (VkInstance)instance, &info, nullptr, (VkSurfaceKHR *)surface ) == VK_SUCCESS ? qtrue : qfalse;
}

static refimport_t Engine()
{
	refimport_t ri = {};
	ri.Printf = Print;
	ri.Error = Fail;
	ri.OPrintf = OPrint;
	ri.Milliseconds = Milliseconds;
	ri.Hunk_AllocateTempMemory = []( int size ) { return calloc( 1, size ); };
	ri.Hunk_FreeTempMemory = []( void *p ) { free( p ); };
	ri.Hunk_Alloc = []( int size, ha_pref ) { return calloc( 1, size + 64 ); };
	ri.Hunk_MemoryRemaining = [] { return 1 << 28; };
	ri.Z_Malloc = []( int size, memtag_t, qboolean, int ) { return calloc( 1, size + 64 ); };
	ri.Z_Free = []( void *p ) { free( p ); };
	ri.Z_MemSize = []( memtag_t ) { return 0; };
	ri.Z_MorphMallocTag = []( void *, memtag_t ) {};
	ri.Cmd_ExecuteString = []( const char * ) {};
	ri.Cmd_Argc = [] { return (int)arguments.size(); };
	ri.Cmd_Argv = []( int i ) { return (char *)( i < (int)arguments.size() ? arguments[i].c_str() : "" ); };
	ri.Cmd_ArgsBuffer = []( char *buffer, int ) { *buffer = 0; };
	ri.Cmd_AddCommand = []( const char *name, xcommand_t f, const char * ) { commands[name] = f; };
	ri.Cmd_RemoveCommand = []( const char *name ) { commands.erase( name ); };
	ri.Cvar_Set = SetCvar;
	ri.Cvar_Get = GetCvar;
	ri.Cvar_SetValue = []( const char *name, float value ) { return SetCvar( name, std::to_string( value ).c_str() ); };
	ri.Cvar_CheckRange = []( cvar_t *, float, float, qboolean ) {};
	ri.Cvar_VariableStringBuffer = []( const char *name, char *buffer, int size ) {
		Q_strncpyz( buffer, cvars.count( name ) ? cvars[name].string : "", size ); };
	ri.Cvar_VariableString = []( const char *name ) { return cvars.count( name ) ? cvars[name].string : (char *)""; };
	ri.Cvar_VariableValue = []( const char *name ) { return cvars.count( name ) ? cvars[name].value : 0.0f; };
	ri.Cvar_VariableIntegerValue = []( const char *name ) { return cvars.count( name ) ? cvars[name].integer : 0; };
	ri.Sys_LowPhysicalMemory = [] { return qfalse; };
	ri.SE_GetString = []( const char * ) { return ""; };
	ri.FS_FreeFile = []( void *p ) { free( p ); };
	ri.FS_FreeFileList = []( char ** ) {};
	ri.FS_ReadFile = ReadFile;
	// one file is open at a time
	static const Bytes *open;
	ri.FS_Read = []( void *buffer, int size, fileHandle_t ) { memcpy( buffer, open->data(), size ); return size; };
	ri.FS_FCloseFile = []( fileHandle_t ) {};
	ri.FS_FOpenFileRead = []( const char *name, fileHandle_t *f, qboolean ) {
		const auto file = files.find( name );
		*f = file != files.end();
		if ( !*f )
			return -1L;
		open = &file->second;
		return (long)open->size();
	};
	ri.FS_FOpenFileWrite = []( const char *name, qboolean ) { picture.clear(); pictureName = name; return 1; };
	ri.FS_FileExists = []( const char *name ) { return files.count( name ) ? qtrue : qfalse; };
	ri.FS_FileIsInPAK = []( const char *, int * ) { return -1; };
	ri.FS_ListFiles = ListFiles;
	ri.FS_Write = []( const void *data, int size, fileHandle_t ) {
		picture.insert( picture.end(), (const byte *)data, (const byte *)data + size );
		return size;
	};
	ri.FS_WriteFile = WriteFile;
	ri.CM_BoxTrace = []( trace_t *result, const vec3_t, const vec3_t end, const vec3_t, const vec3_t, clipHandle_t, int, int ) {
		memset( result, 0, sizeof( *result ) );
		result->fraction = 1.0f;
		VectorCopy( end, result->endpos );
	};
	ri.CM_CullWorldBox = []( const cplane_t *, const vec3pair_t ) { return false; };
	ri.CM_ClusterPVS = []( int ) { static byte all[64]; memset( all, 255, sizeof( all ) ); return all; };
	ri.CM_LeafArea = []( int ) { return 0; };
	ri.CM_LeafCluster = []( int ) { return 0; };
	ri.CM_PointLeafnum = []( const vec3_t ) { return 0; };
	ri.CM_PointContents = []( const vec3_t, clipHandle_t ) { return 0; };
	ri.Com_TheHunkMarkHasBeenMade = [] { return qtrue; };
	ri.S_RestartMusic = [] {};
	ri.SND_RegisterAudio_LevelLoadEnd = []( qboolean ) { return qfalse; };
	ri.CGVMLoaded = [] { return qfalse; };
	ri.WIN_Init = CreateTestWindow;
	ri.WIN_SetGamma = []( glconfig_t *, byte *, byte *, byte * ) {};
	ri.WIN_Present = []( window_t * ) {};
	ri.WIN_Shutdown = [] {};
	ri.CM_GetCachedMapDiskImage = []() -> void * { return nullptr; };
	ri.CM_SetCachedMapDiskImage = []( void * ) {};
	ri.CM_SetUsingCache = []( qboolean ) {};
	ri.PD_Store = []( const char *, const void *, size_t ) { return true; };
	ri.PD_Load = []( const char *, size_t * ) -> const void * { return nullptr; };
	ri.VK_IsMinimized = [] { return qfalse; };
	ri.VK_GetInstanceProcAddress = []() -> void * { return (void *)instanceProc; };
	ri.VK_createSurfaceImpl = CreateSurface;
	return ri;
}

// ---- the room and its pictures

static void Tga( const char *name, int size, const std::function<void( float, float, byte * )> &pixel )
{
	Bytes file( 18 + size * size * 4 );
	file[2] = 2;
	file[12] = file[14] = size & 255;
	file[13] = file[15] = size >> 8;
	file[16] = 32;
	file[17] = 8;
	for ( int y = 0; y < size; y++ )
		for ( int x = 0; x < size; x++ ) {
			byte rgba[4];
			pixel( ( x + 0.5f ) / size * 2 - 1, ( y + 0.5f ) / size * 2 - 1, rgba );
			byte *out = &file[18 + ( y * size + x ) * 4];
			out[0] = rgba[2]; out[1] = rgba[1]; out[2] = rgba[0]; out[3] = rgba[3];
		}
	files[name] = file;
}

static byte Puff( float x, float y )
{
	const float d = sqrtf( x * x + y * y );
	return d >= 1 ? 0 : (byte)( 255 * ( d < 0.6f ? 1 : ( 1 - d ) / 0.4f ) );
}

template<class T> static void Lump( Bytes &bsp, int lump, const std::vector<T> &data )
{
	while ( bsp.size() & 3 )
		bsp.push_back( 0 );
	lump_t &l = ( (dheader_t *)bsp.data() )->lumps[lump];
	l.fileofs = (int)bsp.size();
	l.filelen = (int)( data.size() * sizeof( T ) );
	const byte *from = (const byte *)data.data();
	bsp.insert( bsp.end(), from, from + l.filelen );
}

// a room 512 wide and 400 deep: floor, back wall and a low step; fog in the right third
static void BuildMap()
{
	Bytes bsp( sizeof( dheader_t ) );
	( (dheader_t *)bsp.data() )->ident = BSP_IDENT;
	( (dheader_t *)bsp.data() )->version = BSP_VERSION;

	std::vector<dshader_t> shaders( 2 );
	strcpy( shaders[0].shader, "textures/test/wall" );
	strcpy( shaders[1].shader, "textures/test/fog" );
	std::vector<dplane_t> planes = {
		{ { 1, 0, 0 }, 600 }, { { -1, 0, 0 }, -600 },
		// the fog's sides: -x +x -y +y -z +z
		{ { -1, 0, 0 }, 0 }, { { 1, 0, 0 }, 512 }, { { 0, -1, 0 }, 256 }, { { 0, 1, 0 }, -120 }, { { 0, 0, -1 }, 16 }, { { 0, 0, 1 }, 256 } };
	std::vector<dbrushside_t> sides;
	for ( int i = 2; i < 8; i++ )
		sides.push_back( { i, 1, -1 } );
	std::vector<dbrush_t> brushes = { { 0, 6, 1 } };
	std::vector<dfog_t> fogs( 1 );
	strcpy( fogs[0].shader, "textures/test/fog" );
	fogs[0].visibleSide = 3;

	std::vector<drawVert_t> verts;
	std::vector<int> indexes;
	std::vector<dsurface_t> surfaces;
	const auto quad = [&]( std::array<vec3_t, 4> p, std::array<float, 3> normal, byte shade, int fog ) {
		dsurface_t s = {};
		s.fogNum = fog;
		s.surfaceType = MST_PLANAR;
		s.firstVert = (int)verts.size();
		s.numVerts = 4;
		s.firstIndex = (int)indexes.size();
		s.numIndexes = 6;
		s.lightmapStyles[0] = s.vertexStyles[0] = LS_NORMAL;
		for ( int i = 1; i < MAXLIGHTMAPS; i++ )
			s.lightmapStyles[i] = s.vertexStyles[i] = LS_LSNONE;
		for ( int i = 0; i < MAXLIGHTMAPS; i++ )
			s.lightmapNum[i] = -3;	// lit by its vertexes
		for ( int k = 0; k < 3; k++ )
			s.lightmapVecs[2][k] = normal[k];
		for ( int i = 0; i < 4; i++ ) {
			drawVert_t v = {};
			VectorCopy( p[i], v.xyz );
			for ( int k = 0; k < 3; k++ )
				v.normal[k] = normal[k];
			memset( v.color, shade, sizeof( v.color ) );
			v.st[0] = ( v.xyz[0] + v.xyz[1] ) / 64;
			v.st[1] = ( v.xyz[2] + v.xyz[1] * 0.5f ) / 64;
			verts.push_back( v );
		}
		for ( int i : { 0, 1, 2, 0, 2, 3 } )
			indexes.push_back( i );
		surfaces.push_back( s );
	};
	for ( int fogged = 0; fogged < 2; fogged++ ) {
		const float y0 = fogged ? -256 : -120, y1 = fogged ? -120 : 256;
		quad( { { { 0, y0, 0 }, { 0, y1, 0 }, { 400, y1, 0 }, { 400, y0, 0 } } }, { 0, 0, 1 }, 90, fogged - 1 );
		quad( { { { 400, y0, 0 }, { 400, y1, 0 }, { 400, y1, 256 }, { 400, y0, 256 } } }, { -1, 0, 0 }, 120, fogged - 1 );
	}
	std::vector<int> leafSurfaces;
	for ( int i = 0; i < (int)surfaces.size(); i++ )
		leafSurfaces.push_back( i );
	std::vector<dnode_t> nodes = { { 0, { -2, -1 }, { -64, -256, -16 }, { 1024, 256, 256 } } };
	std::vector<dleaf_t> leafs = {
		{ 0, 0, { -64, -256, -16 }, { 600, 256, 256 }, 0, (int)surfaces.size(), 0, 0 },
		{ 0, 0, { 600, -256, -16 }, { 1024, 256, 256 }, 0, 0, 0, 0 } };
	std::vector<dmodel_t> models = { { { -64, -256, 0 }, { 512, 256, 256 }, 0, (int)surfaces.size(), 0, 1 } };
	dgrid_t grid = {};
	memset( grid.styles, LS_LSNONE, sizeof( grid.styles ) );
	grid.styles[0] = LS_NORMAL;
	for ( int k = 0; k < 3; k++ ) {
		grid.ambientLight[0][k] = 60;
		grid.directLight[0][k] = 60;
	}
	const int cells = 10 * 9 * 3;
	static const char entities[] = "{\n\"classname\" \"worldspawn\"\n}\n";

	Lump( bsp, LUMP_ENTITIES, std::vector<char>( entities, entities + sizeof( entities ) ) );
	Lump( bsp, LUMP_SHADERS, shaders );
	Lump( bsp, LUMP_PLANES, planes );
	Lump( bsp, LUMP_NODES, nodes );
	Lump( bsp, LUMP_LEAFS, leafs );
	Lump( bsp, LUMP_LEAFSURFACES, leafSurfaces );
	Lump( bsp, LUMP_LEAFBRUSHES, std::vector<int>() );
	Lump( bsp, LUMP_MODELS, models );
	Lump( bsp, LUMP_BRUSHES, brushes );
	Lump( bsp, LUMP_BRUSHSIDES, sides );
	Lump( bsp, LUMP_DRAWVERTS, verts );
	Lump( bsp, LUMP_DRAWINDEXES, indexes );
	Lump( bsp, LUMP_FOGS, fogs );
	Lump( bsp, LUMP_SURFACES, surfaces );
	Lump( bsp, LUMP_LIGHTMAPS, std::vector<byte>() );
	Lump( bsp, LUMP_LIGHTGRID, std::vector<dgrid_t>( 1, grid ) );
	Lump( bsp, LUMP_VISIBILITY, std::vector<byte>() );
	Lump( bsp, LUMP_LIGHTARRAY, std::vector<unsigned short>( cells ) );
	files["maps/test.bsp"] = bsp;
}

static void BuildFiles()
{
	static const char shaders[] = R"(
textures/test/wall
{
	{
		map gfx/wall.tga
		rgbGen exactVertex
	}
}
textures/test/fog
{
	surfaceparm fog
	surfaceparm nonsolid
	fogparms ( 0.6 0.6 0.7 ) 900
}
smoke
{
	cull disable
	{
		map gfx/puff.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}
flash
{
	cull disable
	{
		map gfx/flash.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
twoflash
{
	cull disable
	{
		map gfx/flash.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
	{
		map gfx/flash.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
		tcMod scale 2 2
	}
}
glowflash
{
	cull disable
	{
		map gfx/flash.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
		glow
	}
}
bolt
{
	cull disable
	{
		map $whiteimage
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
dark
{
	cull disable
	{
		map gfx/dark.tga
		blendFunc GL_ZERO GL_SRC_COLOR
	}
}
masked
{
	cull disable
	{
		map gfx/puff.tga
		alphaFunc GE128
		depthWrite
		rgbGen vertex
	}
}
)";
	files["shaders/test.shader"] = Bytes( shaders, shaders + sizeof( shaders ) - 1 );
	Tga( "gfx/wall.tga", 64, []( float x, float y, byte *c ) {
		const byte v = ( fabsf( x ) < 0.9f && fabsf( y ) < 0.9f ) ? 200 : 140;
		c[0] = c[1] = c[2] = v; c[3] = 255; } );
	Tga( "gfx/puff.tga", 128, []( float x, float y, byte *c ) { c[0] = c[1] = c[2] = 255; c[3] = Puff( x, y ); } );
	Tga( "gfx/flash.tga", 128, []( float x, float y, byte *c ) { c[0] = c[1] = c[2] = Puff( x, y ); c[3] = 255; } );
	Tga( "gfx/dark.tga", 128, []( float x, float y, byte *c ) { c[0] = c[1] = c[2] = 255 - Puff( x, y ); c[3] = 255; } );
	BuildMap();
}

// ---- drawing

struct Image {
	int w = 0, h = 0;
	Bytes rgb;
	int at( int x, int y, int k ) const { return rgb[( y * w + x ) * 3 + k]; }
	int gray( int x, int y ) const { return ( at( x, y, 0 ) + at( x, y, 1 ) + at( x, y, 2 ) ) / 3; }
};

static Image Decode( const Bytes &tga )
{
	Image image;
	if ( tga.size() < 18 )
		return image;
	image.w = tga[12] | tga[13] << 8;
	image.h = tga[14] | tga[15] << 8;
	image.rgb.resize( image.w * image.h * 3 );
	for ( int y = 0; y < image.h; y++ )
		for ( int x = 0; x < image.w; x++ )
			for ( int k = 0; k < 3; k++ )
				image.rgb[( y * image.w + x ) * 3 + k] = tga[18 + ( ( image.h - 1 - y ) * image.w + x ) * 3 + 2 - k];
	return image;
}

static Image DecodePNG( const Bytes &file )
{
	Image image;
	png_image png = {};
	png.version = PNG_IMAGE_VERSION;
	if ( !png_image_begin_read_from_memory( &png, file.data(), file.size() ) )
		return image;
	png.format = PNG_FORMAT_RGB;
	image.w = png.width;
	image.h = png.height;
	image.rgb.resize( PNG_IMAGE_SIZE( png ) );
	png_image_finish_read( &png, nullptr, image.rgb.data(), 0, nullptr );
	return image;
}

struct Sprite { const char *shader; vec3_t at; float radius; byte color[4]; int flags; refEntityType_t type; };
struct Light { vec3_t at; float radius; vec3_t color; };

static std::string folder;
static const vec3_t eye = { 20, 0, 90 };
static const float pitch = 18;
static bool hud;
static float turning;						// degrees from one frame to the next
static const char *command = "screenshot_tga";

static Image Draw( const char *name, const std::vector<Sprite> &sprites, const std::vector<Light> &lights = {}, int flags = 0 )
{
	for ( int frame = 0; frame < 3; frame++ ) {
		if ( frame == 2 ) {
			arguments = { command, "test" };
			commands[command]();
		}
		re->BeginFrame( STEREO_CENTER );
		re->ClearScene();
		for ( const Sprite &s : sprites ) {
			refEntity_t e = {};
			e.reType = s.type;
			VectorCopy( s.at, e.origin );
			VectorCopy( s.at, e.oldorigin );
			AxisClear( e.axis );
			if ( s.type == RT_ELECTRICITY ) {
				e.oldorigin[1] += 150;
				e.data.electricity.width = 3;
				e.data.electricity.deviation = 0.4f;
				e.data.electricity.stscale = 1;
				e.frame = 77;
			}
			if ( s.type == RT_ORIENTED_QUAD ) {		// flat on the floor
				VectorSet( e.axis[0], 0, 0, 1 );
				VectorSet( e.axis[1], 1, 0, 0 );
				VectorSet( e.axis[2], 0, 1, 0 );
			}
			e.radius = s.radius;
			e.customShader = re->RegisterShader( s.shader );
			memcpy( e.shaderRGBA, s.color, 4 );
			e.renderfx = s.flags;
			re->AddRefEntityToScene( &e );
		}
		for ( const Light &l : lights )
			re->AddLightToScene( l.at, l.radius, l.color[0], l.color[1], l.color[2] );
		refdef_t view = {};
		view.width = width;
		view.height = height;
		view.fov_x = 80;
		view.fov_y = 2 * atanf( tanf( view.fov_x * M_PI / 360 ) * height / width ) * 180 / M_PI;
		VectorCopy( eye, view.vieworg );
		VectorSet( view.viewangles, pitch, ( frame - 2 ) * turning, 0 );
		AnglesToAxis( view.viewangles, view.viewaxis );
		view.time = 1000 + frame * 16;
		view.rdflags = flags;
		re->RenderScene( &view );
		if ( hud ) {
			re->SetColor( nullptr );
			re->DrawStretchPic( 500, 380, 60, 60, 0, 0, 1, 1, re->RegisterShader( "flash" ) );
		}
		re->EndFrame( nullptr, nullptr );
	}
	const Image image = picture.size() > 4 && picture[1] == 'P' ? DecodePNG( picture ) : Decode( picture );
	if ( !folder.empty() ) {
		if ( FILE *f = fopen( ( folder + "/" + name + ".ppm" ).c_str(), "wb" ) ) {
			fprintf( f, "P6 %d %d 255\n", image.w, image.h );
			fwrite( image.rgb.data(), 1, image.rgb.size(), f );
			fclose( f );
		}
	}
	return image;
}

// where a point of the room is in the picture
static void Project( float px, float py, float pz, int *x, int *y )
{
	const vec3_t point = { px, py, pz };
	vec3_t angles = { pitch, 0, 0 }, d;
	matrix3_t axis;
	AnglesToAxis( angles, axis );
	VectorSubtract( point, eye, d );
	const float z = DotProduct( d, axis[0] ), half = tanf( 80 * M_PI / 360 );
	*x = (int)( width * 0.5f * ( 1 - DotProduct( d, axis[1] ) / z / half ) );
	*y = (int)( height * 0.5f - width * 0.5f * DotProduct( d, axis[2] ) / z / half );
}

static double Difference( const Image &a, const Image &b )
{
	double sum = 0;
	for ( size_t i = 0; i < a.rgb.size(); i++ )
		sum += abs( a.rgb[i] - b.rgb[i] );
	return sum / a.rgb.size();
}

// the hardest step, from one row to the next, of what a sprite adds in a column
static int HardestStep( const Image &with, const Image &without, int x, int from, int to )
{
	int worst = 0;
	for ( int y = Q_max( from, 1 ); y < Q_min( to, with.h ); y++ )
		worst = Q_max( worst, abs( ( with.gray( x, y ) - without.gray( x, y ) ) - ( with.gray( x, y - 1 ) - without.gray( x, y - 1 ) ) ) );
	return worst;
}

static double Strength( const Image &with, const Image &without )
{
	double sum = 0;
	for ( int y = 0; y < with.h; y++ )
		for ( int x = 0; x < with.w; x++ )
			sum += abs( with.gray( x, y ) - without.gray( x, y ) );
	return sum;
}

static void Start()
{
	static glconfig_t config;
	re->BeginRegistration( &config );
	re->LoadWorld( "maps/test.bsp" );
	re->EndRegistration();
}

#include "scenes.inc"
#include "max_screenshot.inc"

int main( int argc, char **argv )
{
	setvbuf( stdout, nullptr, _IOLBF, 0 );
	if ( argc < 3 )
		return 2;
	wanted["r_ext_multisample"] = argv[2];
	for ( int i = 3; i + 1 < argc; i += 2 ) {
		if ( !strcmp( argv[i], "folder" ) )
			folder = argv[i + 1];
		else
			wanted[argv[i]] = argv[i + 1];
	}
	void *loader = dlopen( "libvulkan.so.1", RTLD_NOW );
	instanceProc = loader ? (PFN_vkGetInstanceProcAddr)dlsym( loader, "vkGetInstanceProcAddr" ) : nullptr;
	void *renderer = dlopen( argv[1], RTLD_NOW );
	if ( !instanceProc || !renderer ) {
		printf( "%s\n", dlerror() );
		return 1;
	}
	const auto getRefAPI = (refexport_t * ( * )( int, refimport_t * )) dlsym( renderer, "GetRefAPI" );
	refimport_t ri = Engine();
	re = getRefAPI( 13, &ri );
	BuildFiles();
	Start();
	if ( wanted.count( "max" ) )
		MaxScreenshots();
	else
		Scenes();
	re->Shutdown( qtrue, qfalse );
	printf( failures ? "%d FAILED\n" : "done\n", failures );
	fflush( stdout );
	_exit( failures != 0 );
}
