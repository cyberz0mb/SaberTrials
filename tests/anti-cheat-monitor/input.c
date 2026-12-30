// Check which input bits the monitor-only telemetry reports.
#include "g_sabertrials_anticheat.c"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

static gclient_t player;

static int Events( int buttons, int genericCommand ) {
	usercmd_t cmd;
	int i;

	memset( &player.pers.stAntiCheat, 0, sizeof( player.pers.stAntiCheat ) );
	memset( &cmd, 0, sizeof( cmd ) );
	logLines = 0;
	cmd.buttons = buttons;
	cmd.generic_cmd = (unsigned char)genericCommand;
	// Hold the input for five seconds of 50 ms frames.
	for ( i = 0; i < 100; i++ ) {
		level.time += 50;
		cmd.serverTime = level.time;
		ST_AntiCheatMonitorUsercmd( &g_entities[0], &cmd );
	}
	return player.pers.stAntiCheat.categoryEvents[ST_AC_INPUT];
}

int main( void ) {
	const int feint = 4096, block = 8192, unknown = 16384;

	level.time = 1000;
	level.maxclients = 1;
	level.clients = &player;
	player.pers.connected = CON_CONNECTED;
	g_entities[0].client = &player;

	assert( Events( 4095, 0 ) == 0 );
#ifdef ST_TEST_COMBAT_BUTTONS
	assert( Events( block, 0 ) == 0 && logLines == 0 );
	assert( Events( feint, 0 ) == 0 && logLines == 0 );
	assert( Events( block | unknown, 0 ) > 0 );
	assert( strstr( player.pers.stAntiCheat.lastReason, "0x4000" ) );
#else
	assert( Events( block, 0 ) > 0 );
	assert( Events( feint, 0 ) > 0 );
#endif
	assert( Events( unknown, 0 ) > 0 && logLines > 0 );
	assert( Events( 0, GENCMD_GLOAT + 1 ) > 0 );
	puts( "Known inputs stay unreported and unknown input bits are still recorded." );
	return 0;
}
