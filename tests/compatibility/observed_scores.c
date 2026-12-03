#include <assert.h>
#include <string.h>

enum { MAX_CLIENTS = 32, GT_FFA = 0, GT_TEAM = 6 };
static struct {
    int gametype;
    struct { int infoValid, team; } clientinfo[MAX_CLIENTS];
} cgs;
#include "../../development-source/compatibility/st_observed_scores.h"
int stObservedKills[MAX_CLIENTS], stObservedDeaths[MAX_CLIENTS];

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
    return 0;
}
