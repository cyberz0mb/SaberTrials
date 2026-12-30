#ifndef ST_OBSERVED_SCORES_H
#define ST_OBSERVED_SCORES_H
extern int stObservedKills[MAX_CLIENTS], stObservedDeaths[MAX_CLIENTS];
typedef struct {
    int firstEventTime, lastMinutes;
    qboolean sawEvent;
} stObservedClock_t;
extern stObservedClock_t stObservedClocks[MAX_CLIENTS];

static inline int ST_EstimatedKills(int mode, int score, int observed) {
    return (mode == GT_FFA || mode == GT_TEAM) && score > observed ? score : observed;
}

static inline void ST_ResetObservedScores(void) {
    memset(stObservedKills, 0, sizeof(stObservedKills));
    memset(stObservedDeaths, 0, sizeof(stObservedDeaths));
    memset(stObservedClocks, 0, sizeof(stObservedClocks));
}

static inline void ST_ResetObservedClient(int client) {
    stObservedKills[client] = stObservedDeaths[client] = 0;
    memset(&stObservedClocks[client], 0, sizeof(stObservedClocks[client]));
}

static inline void ST_NoteScoreEvent(int client) {
    if (!stObservedClocks[client].sawEvent) {
        stObservedClocks[client].sawEvent = qtrue;
        stObservedClocks[client].firstEventTime = cg.time;
    }
}

// Some Base hosts start a match in place. Only accept an all-zero TFFA
// board when returning players also have evidence of a new playing interval.
// A spectator can have been connected for longer than the new round.
static inline void ST_CheckObservedRound(void) {
    if (cgs.gametype != GT_TEAM) return;
    int active = 0, rewound = 0;
    qboolean fresh = !cg.teamScores[0] && !cg.teamScores[1];
    for (int i = 0; i < cg.numScores; ++i) {
        const score_t *row = &cg.scores[i];
        if (row->client < 0 || row->client >= MAX_CLIENTS ||
            (row->team != TEAM_RED && row->team != TEAM_BLUE)) continue;
        const stObservedClock_t *clock = &stObservedClocks[row->client];
        ++active;
        if (row->time || row->score) fresh = qfalse;
        if (clock->lastMinutes > row->time || (clock->sawEvent &&
            (long long)cg.time - clock->firstEventTime >= 60000)) ++rewound;
    }
    if (fresh && rewound > 0 && (active == 1 || rewound >= 2))
        ST_ResetObservedScores();
    for (int i = 0; i < cg.numScores; ++i) {
        const score_t *row = &cg.scores[i];
        if (row->client < 0 || row->client >= MAX_CLIENTS) continue;
        stObservedClocks[row->client].lastMinutes = row->time;
    }
}

static inline void ST_ResetRoundScoreboard(void) {
    const qboolean refresh = cg.numScores && cg.showScores && !cg.demoPlayback;
    ST_ResetObservedScores();
    cg.numScores = 0;
    memset(cg.scores, 0, sizeof(cg.scores));
    memset(cg.teamScores, 0, sizeof(cg.teamScores));
    for (int i = 0; i < MAX_CLIENTS; ++i) cgs.clientinfo[i].score = 0;
    cg.scoresRequestTime = cg.time - 2001;
    if (refresh) trap->SendClientCommand("score");
}

static inline void ST_CountDeath(int victim, int attacker) {
    if (victim < 0 || victim >= MAX_CLIENTS || !cgs.clientinfo[victim].infoValid) return;
    ST_NoteScoreEvent(victim);
    ++stObservedDeaths[victim];
    if (attacker < 0 || attacker >= MAX_CLIENTS || attacker == victim ||
        !cgs.clientinfo[attacker].infoValid) return;
    if (cgs.gametype >= GT_TEAM && cgs.clientinfo[victim].team == cgs.clientinfo[attacker].team) return;
    ST_NoteScoreEvent(attacker);
    ++stObservedKills[attacker];
}
#endif
