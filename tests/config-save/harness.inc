
// Test commands appended to a dedicated engine built only for this check.
#include <cstdlib>
#include <string>
#include <sys/stat.h>
extern uint32_t cvar_modifiedFlags;
void Com_WriteConfiguration( void );
void Com_Quit_f( void );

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

// Folders in the place of both files block every write until they are removed.
// The change must still reach the config afterwards.
static void ConfigRetry_f( void ) {
	const std::string blocked = Cvar_VariableString( "ct_blocked" );
	const std::string temporary = blocked + ".tmp";
	remove( blocked.c_str() );
	remove( temporary.c_str() );
	mkdir( blocked.c_str(), 0700 );
	mkdir( temporary.c_str(), 0700 );
	Cvar_Get( "ct_value", "", CVAR_ARCHIVE );
	Cvar_Set( "ct_value", "retried" );
	Com_WriteConfiguration();
	Com_Printf( "FLAG pending %d\n", ( cvar_modifiedFlags & CVAR_ARCHIVE ) != 0 );
	remove( blocked.c_str() );
	remove( temporary.c_str() );
	Com_WriteConfiguration();
	Com_Printf( "FLAG early %d\n", ( cvar_modifiedFlags & CVAR_ARCHIVE ) != 0 );
	if ( Cvar_VariableIntegerValue( "ct_quit" ) ) {
		Com_Quit_f();
	}
	Sys_Sleep( 1100 );
	Com_WriteConfiguration();
	Com_Printf( "FLAG late %d\n", ( cvar_modifiedFlags & CVAR_ARCHIVE ) != 0 );
	fflush( stdout );
	_Exit( 0 );
}

static void ConfigSetQuit_f( void ) {
	Cvar_Get( "ct_value", "", CVAR_ARCHIVE );
	Cvar_Set( "ct_value", "at quit" );
	Com_Quit_f();
}

void SV_InitConfigTest( void ) {
	Cmd_AddCommand( "ct_retry", ConfigRetry_f );
	Cmd_AddCommand( "ct_setquit", ConfigSetQuit_f );
	Cmd_AddCommand( "ct_flags", ConfigFlags_f );
	Cmd_AddCommand( "ct_write", ConfigWrite_f );
}
