#include <assert.h>
#include <string.h>

enum { MAX_CLIENTS = 32, GT_FFA = 0, GT_TEAM = 6, TEAM_RED = 1, TEAM_BLUE = 2, TEAM_SPECTATOR = 3 };
typedef enum { qfalse, qtrue } qboolean;
typedef struct { int client, team, time, score; } score_t;
static struct {
    int gametype;
    struct { int infoValid, team, score; } clientinfo[MAX_CLIENTS];
} cgs;
static struct {
    int time, numScores, teamScores[2], scoresRequestTime;
    qboolean showScores, demoPlayback;
    score_t scores[MAX_CLIENTS];
} cg;
static int requests;
static void request(const char *command) { assert(strcmp(command, "score") == 0); ++requests; }
static struct { void (*SendClientCommand)(const char *); } imports = { request }, *trap = &imports;
#include "../../development-source/compatibility/st_observed_scores.h"
int stObservedKills[MAX_CLIENTS], stObservedDeaths[MAX_CLIENTS];
stObservedClock_t stObservedClocks[MAX_CLIENTS];

int main(void) {
    assert(ST_EstimatedKills(GT_TEAM, 3, 1) == 3);
    assert(ST_EstimatedKills(GT_FFA, -1, 0) == 0);
    assert(ST_EstimatedKills(GT_TEAM, 2, 4) == 4);
    assert(ST_EstimatedKills(8, 7, 2) == 2);
    cgs.clientinfo[0].infoValid = cgs.clientinfo[1].infoValid = 1;
    cgs.clientinfo[0].team = 1;
    cgs.clientinfo[1].team = 2;
    cgs.gametype = GT_TEAM;
    ST_CountDeath(1, 0);
    ST_CountDeath(1, 0);
    ST_CountDeath(0, 1);
    assert(stObservedKills[0] == 2 && stObservedDeaths[0] == 1);
    ST_CountDeath(1, 1);
    ST_CountDeath(1, 1022);
    cgs.clientinfo[0].team = 2;
    ST_CountDeath(1, 0);
    assert(stObservedKills[0] == 2 && stObservedKills[1] == 1 && stObservedDeaths[1] == 5);
    ST_CountDeath(-1, 0);
    ST_CountDeath(MAX_CLIENTS, 0);
    ST_CountDeath(2, 0);
    assert(stObservedKills[0] == 2 && !stObservedDeaths[2]);
    ST_ResetObservedScores();
    assert(!stObservedKills[0] && !stObservedDeaths[1]);
    cgs.gametype = 0;
    ST_CountDeath(1, 0);
    assert(stObservedKills[0] == 1 && stObservedDeaths[1] == 1);
    cgs.gametype = GT_TEAM;
    cgs.clientinfo[0].team = TEAM_RED;
    cg.numScores = 3;
    cg.scores[0] = (score_t){0, TEAM_RED, 3, 24};
    cg.scores[1] = (score_t){1, TEAM_BLUE, 3, 32};
    cg.scores[2] = (score_t){2, TEAM_SPECTATOR, 2, 0};
    cg.teamScores[0] = 24;
    cg.teamScores[1] = 32;
    ST_CheckObservedRound();
    cg.teamScores[0] = cg.teamScores[1] = 0;
    cg.scores[0].score = cg.scores[1].score = 0;
    ST_CheckObservedRound();
    assert(stObservedKills[0] == 1); // Zero scores alone are insufficient.
    cg.scores[0].time = cg.scores[1].time = 0;
    ST_CheckObservedRound();
    assert(!stObservedKills[0] && !stObservedDeaths[1]); // The spectator still shows 2m.
    ST_CountDeath(1, 0);
    ST_CheckObservedRound();
    assert(stObservedKills[0] == 1 && stObservedDeaths[1] == 1);
    cg.time = 61000; // The board was closed throughout the previous match.
    ST_CheckObservedRound();
    assert(!stObservedKills[0] && !stObservedDeaths[1]);
    cg.showScores = qtrue;
    cg.teamScores[0] = 7;
    cg.scores[0].score = cgs.clientinfo[0].score = 7;
    ST_ResetRoundScoreboard();
    assert(!cg.numScores && !cg.teamScores[0] && !cg.scores[0].score && !cgs.clientinfo[0].score);
    assert(requests == 1 && cg.scoresRequestTime < cg.time - 2000);
    ST_ResetRoundScoreboard();
    assert(requests == 1);
    return 0;
}
