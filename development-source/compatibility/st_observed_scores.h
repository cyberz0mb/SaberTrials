#ifndef ST_OBSERVED_SCORES_H
#define ST_OBSERVED_SCORES_H
extern int stObservedKills[MAX_CLIENTS], stObservedDeaths[MAX_CLIENTS];

static inline int ST_EstimatedKills(int mode, int score, int observed) {
    return (mode == GT_FFA || mode == GT_TEAM) && score > observed ? score : observed;
}

static inline void ST_ResetObservedScores(void) {
    memset(stObservedKills, 0, sizeof(stObservedKills));
    memset(stObservedDeaths, 0, sizeof(stObservedDeaths));
}

static inline void ST_CountDeath(int victim, int attacker) {
    if (victim < 0 || victim >= MAX_CLIENTS || !cgs.clientinfo[victim].infoValid) return;
    ++stObservedDeaths[victim];
    if (attacker < 0 || attacker >= MAX_CLIENTS || attacker == victim ||
        !cgs.clientinfo[attacker].infoValid) return;
    if (cgs.gametype >= GT_TEAM && cgs.clientinfo[victim].team == cgs.clientinfo[attacker].team) return;
    ++stObservedKills[attacker];
}
#endif
