
// Test commands appended to a dedicated engine built only for this check.
#include <cstdlib>
extern uint32_t cvar_modifiedFlags;
void Com_WriteConfiguration( void );

static bool Changed( void ) {
	const bool changed = ( cvar_modifiedFlags & CVAR_ARCHIVE ) != 0;
	cvar_modifiedFlags &= ~CVAR_ARCHIVE;
	return changed;
}

static void ConfigFlags_f( void ) {
	Cvar_Get( "ct_setting", "1", CVAR_ARCHIVE );
	Com_Printf( "FLAG created %d\n", Changed() );
	for ( int i = 0; i < 100; i++ ) {
		Cvar_Get( "ct_setting", "1", CVAR_ARCHIVE );
	}
	Com_Printf( "FLAG lookup %d\n", Changed() );
	Cvar_Set( "ct_setting", "1" );
	Com_Printf( "FLAG same %d\n", Changed() );
	Cvar_Set( "ct_setting", "2" );
	Com_Printf( "FLAG changed %d\n", Changed() );
	Cvar_Get( "ct_plain", "1", 0 );
	Changed();
	Cvar_Get( "ct_plain", "1", CVAR_ARCHIVE );
	Com_Printf( "FLAG archived %d\n", Changed() );
	// Server information still has to be sent again after a lookup.
	Cvar_Get( "ct_server", "1", CVAR_ARCHIVE | CVAR_SERVERINFO );
	cvar_modifiedFlags = 0;
	Cvar_Get( "ct_server", "1", CVAR_ARCHIVE | CVAR_SERVERINFO );
	Com_Printf( "FLAG serverinfo %d\n", ( cvar_modifiedFlags & CVAR_SERVERINFO ) != 0 );
}

static void ConfigWrite_f( void ) {
	Cvar_Get( "ct_value", "", CVAR_ARCHIVE );
	Cvar_Set( "ct_value", Cvar_VariableString( "ct_input" ) );
	cvar_modifiedFlags |= CVAR_ARCHIVE;
	Com_WriteConfiguration();
	_Exit( 0 );
}

void SV_InitConfigTest( void ) {
	Cmd_AddCommand( "ct_flags", ConfigFlags_f );
	Cmd_AddCommand( "ct_write", ConfigWrite_f );
}
