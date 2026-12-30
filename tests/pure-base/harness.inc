
// Test commands appended to a dedicated engine built only for this check.
// st_pureClient follows CL_SystemInfoChanged and CL_SendPureChecksums.
// st_pureServer passes the reply to the server's own SV_VerifyPaks_f.
#include <string>

static void PureClient_f( void ) {
	void *data;
	const qboolean bypass = (qboolean)!!Cvar_VariableIntegerValue( "pt_bypass" );
	const std::string file = Cvar_VariableString( "pt_file" );

	Cvar_Set( "sv_pure", "1" );
	FS_SetPureBaseBypass( bypass );
	if ( !bypass ) {
		FS_PureServerSetLoadedPaks( Cvar_VariableString( "pt_paks" ), "" );
	}
	FS_FindPureDLL( "cgame" );
	FS_FindPureDLL( "ui" );
	// A connected client always loads the map, which is what counts as a general reference.
	fileHandle_t map;
	if ( FS_FOpenFileRead( "maps/mp/ffa3.bsp", &map, qtrue ) > 0 ) {
		FS_FCloseFile( map );
	}
	const long size = FS_ReadFile( file.c_str(), &data );
	Com_Printf( "TEXTURE %s\n", size == 12 && !memcmp( data, "REPLACED-TEX", 12 ) ? "replaced" : size > 0 ? "original" : "missing" );
	if ( size > 0 ) {
		FS_FreeFile( data );
	}
	FS_TestChecksumFeed( Cvar_VariableIntegerValue( "pt_feed" ) );
	Com_Printf( "REPLY %s\n", FS_ReferencedPakPureChecksums() );
}

static void PureServer_f( void ) {
	static client_t client;

	memset( &client, 0, sizeof( client ) );
	Cvar_Set( "sv_pure", "1" );
	Com_Printf( "PAKS %s\n", FS_LoadedPakChecksums() );
	sv.checksumFeed = Cvar_VariableIntegerValue( "pt_feed" );
	Cmd_TokenizeString( va( "cp %s", Cvar_VariableString( "pt_reply" ) ) );
	SV_VerifyPaks_f( &client );
	Com_Printf( "VERDICT %s\n", client.pureAuthentic ? "accepted" : "kicked" );
}

void SV_InitPureTest( void ) {
	Cmd_AddCommand( "st_pureClient", PureClient_f );
	Cmd_AddCommand( "st_pureServer", PureServer_f );
}
