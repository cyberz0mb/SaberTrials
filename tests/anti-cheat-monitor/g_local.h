// The small part of the game module that the monitor uses, for isolated tests.
#ifndef ST_TEST_G_LOCAL_H
#define ST_TEST_G_LOCAL_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef enum { qfalse, qtrue } qboolean;
typedef float vec3_t[3];
enum { MAX_CLIENTS = 32, MAX_NETNAME = 36, MAX_TOKEN_CHARS = 1024 };
enum { CON_CONNECTED = 2, SVF_BOT = 8, TEAM_SPECTATOR = 3, PM_NORMAL = 0, PMF_TIME_KNOCKBACK = 64 };
enum { GENCMD_GLOAT = 31 };
#define BUTTON_ATTACK 1
#define BUTTON_TALK 2
#define BUTTON_USE_HOLDABLE 4
#define BUTTON_GESTURE 8
#define BUTTON_WALKING 16
#define BUTTON_USE 32
#define BUTTON_FORCEGRIP 64
#define BUTTON_ALT_ATTACK 128
#define BUTTON_ANY 256
#define BUTTON_FORCEPOWER 512
#define BUTTON_FORCE_LIGHTNING 1024
#define BUTTON_FORCE_DRAIN 2048
#ifdef ST_TEST_COMBAT_BUTTONS
#define BUTTON_FEINT 4096
#define BUTTON_BLOCK 8192
#endif
typedef enum {
	ST_AC_TIMING, ST_AC_MOVEMENT, ST_AC_ATTACK, ST_AC_INPUT, ST_AC_COMMAND, ST_AC_CATEGORY_COUNT
} stAntiCheatCategory_t;
typedef struct {
	int score, totalEvents, categoryEvents[ST_AC_CATEGORY_COUNT], lastCategoryTime[ST_AC_CATEGORY_COUNT];
	int lastDecayTime, lastLogTime, lastEventTime, commandWindowStart, commandCount;
	int unknownWindowStart, unknownCount, attackWindowStart, attackPresses, lastButtons;
	char lastReason[128];
} stAntiCheatState_t;
typedef struct { int serverTime, buttons; unsigned char generic_cmd; } usercmd_t;
typedef struct {
	struct { int connected; char netname[MAX_NETNAME]; stAntiCheatState_t stAntiCheat; } pers;
	struct { int sessionTeam; } sess;
	struct { int ping, pm_type, m_iVehicleNum, pm_flags, fallingToDeath, speed; vec3_t origin, velocity; } ps;
	int noclip;
} gclient_t;
typedef struct { gclient_t *client; struct { int svFlags; } r; struct { int number; } s; } gentity_t;
typedef struct { int integer; } vmCvar_t;
static vmCvar_t st_anticheatMode = { 1 }, st_acScoreDecay = { 30 }, st_acLogThreshold = { 10 };
static vmCvar_t st_acAttackLimit = { 16 }, st_acCommandLimit = { 30 };
static struct { int time, maxclients; gclient_t *clients; } level;
static gentity_t g_entities[MAX_CLIENTS];
static int logLines;
#define Com_sprintf snprintf
#define Q_max( a, b ) ((a) > (b) ? (a) : (b))
static int Com_Clampi( int low, int high, int value ) { return value < low ? low : value > high ? high : value; }
static void Q_strncpyz( char *out, const char *value, size_t size ) { snprintf( out, size, "%s", value ); }
static void Q_CleanStr( char *value ) { (void)value; }
static void Q_strstrip( char *value, const char *strip, const char *replace ) { (void)value; (void)strip; (void)replace; }
static int Q_stricmp( const char *a, const char *b ) { return strcmp( a, b ); }
static float VectorLength( const vec3_t v ) { return sqrtf( v[0] * v[0] + v[1] * v[1] + v[2] * v[2] ); }
static float Distance( const vec3_t a, const vec3_t b ) {
	vec3_t d = { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
	return VectorLength( d );
}
static void G_SecurityLogPrintf( const char *format, ... ) { (void)format; logLines++; }
static gclient_t *ClientForString( const char *name ) { (void)name; return NULL; }
static const char *ConcatArgs( int start ) { (void)start; return ""; }
static void TestPrint( const char *format, ... ) { (void)format; }
static void TestArgv( int n, char *out, int size ) { (void)n; Q_strncpyz( out, "", size ); }
static int TestArgc( void ) { return 1; }
static void TestSet( const char *name, const char *value ) { (void)name; (void)value; }
static void TestUpdate( vmCvar_t *cvar ) { (void)cvar; }
static struct {
	void (*Print)( const char *, ... );
	void (*Argv)( int, char *, int );
	int (*Argc)( void );
	void (*Cvar_Set)( const char *, const char * );
	void (*Cvar_Update)( vmCvar_t * );
} trapValue = { TestPrint, TestArgv, TestArgc, TestSet, TestUpdate }, *trap = &trapValue;
#endif
