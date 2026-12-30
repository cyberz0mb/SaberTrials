"""Apply the Ladder series display to a composed multiplayer game or client source tree."""
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent

def change(path, before, after):
    raw = path.read_bytes()
    newline = b"\r\n" if b"\r\n" in raw else b"\n"
    source = raw.replace(b"\r\n", b"\n").decode()
    if after in source:
        return
    if source.count(before) != 1:
        raise ValueError(f"{path}: expected one occurrence of {before!r}")
    path.write_bytes(source.replace(before, after).encode().replace(b"\n", newline))

def protocol(game):
    change(game / "bg_public.h", "#if CS_TFFA_TEAMS >= MAX_CONFIGSTRINGS",
           "#define CS_ST_LADDER_SERIES (CS_TFFA_TEAMS + 2)\n#if CS_ST_LADDER_SERIES >= MAX_CONFIGSTRINGS\n#error Ladder score configstring overflow\n#endif\n#if CS_TFFA_TEAMS >= MAX_CONFIGSTRINGS")

def server(game):
    protocol(game)
    path = game / "g_sabertrials.c"
    mark = "static void ST_EnsureDuelSeriesPair( int first, int second ) {"
    change(path, mark, '''// Send one coherent snapshot so spectators and late joiners see the same series.
static void ST_PublishLadderScore(void) {
    int a, b;
    char next[48] = "", previous[48];
    if (ST_FormatMode() == 2 && ST_GetDuelists(&a, &b) &&
        level.clients[a].sess.stDuelSeriesOpponent == b && level.clients[b].sess.stDuelSeriesOpponent == a) {
        if (a > b) { int swap = a; a = b; b = swap; }
        Com_sprintf(next, sizeof(next), "%d %d %d %d", a, level.clients[a].sess.stDuelSeriesWins,
                    b, level.clients[b].sess.stDuelSeriesWins);
    }
    trap->GetConfigstring(CS_ST_LADDER_SERIES, previous, sizeof(previous));
    if (strcmp(previous, next)) trap->SetConfigstring(CS_ST_LADDER_SERIES, next);
}

''' + mark)
    mark = "void ST_TournamentFrame( void ) {"
    change(path, mark, mark + "\n    if (level.gametype == GT_DUEL) ST_PublishLadderScore();")
    mark = "level.clients[winner].sess.stDuelSeriesWins++;"
    change(path, mark, mark + "\n    if (ST_FormatMode() == 2) ST_PublishLadderScore();")

def client(codemp):
    cg = codemp / "cgame"
    # Native and compatibility clients consume the same live team-score updates.
    from compat_scoreboard import stage_live_team_scores
    stage_live_team_scores(cg)
    protocol(codemp / "game")
    shutil.copyfile(HERE / "cg_ladder_score.inc", cg / "cg_ladder_score.inc")
    draw = cg / "cg_draw.c"
    mark = '#include "cg_sabertrials_hud.inc"'
    change(draw, mark, mark + '\n#include "cg_ladder_score.inc"')
    mark = 'if (cgs.gametype != GT_POWERDUEL)\n\t\t\t{\n\t\t\t\tfocusItem = Menu_FindItemByName(menuHUD, "score_line");'
    change(draw, mark, mark.replace('cgs.gametype != GT_POWERDUEL', 'cgs.gametype != GT_POWERDUEL && !ST_LadderHudActive()'))
    mark = 'if (st_hudStyle.integer == 1) {\n        if (cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR)'
    change(draw, mark, 'if (ST_LadderHudActive()) {\n        y = ST_DrawLadderScore(y);\n    } else ' + mark)
    mark = 'if (cgs.gametype != GT_POWERDUEL)\n\t\t{\n\t\t\tCom_sprintf(text'
    change(draw, mark, mark.replace('cgs.gametype != GT_POWERDUEL', 'cgs.gametype != GT_POWERDUEL && !ST_LadderHudActive()'))
    mark = 'static qboolean CG_DrawScoreboard() {\n\treturn CG_DrawOldScoreboard();'
    change(draw, mark, mark.replace('return CG_DrawOldScoreboard();', 'if (!cg.showScores && ST_LadderHudActive()) return qfalse;\n\treturn CG_DrawOldScoreboard();'))
    path = cg / "cg_scoreboard.c"
    mark = "qboolean CG_ScoreboardForeground(void) {"
    change(path, mark, "extern qboolean ST_LadderHudActive(void);\n" + mark +
           "\n    if (!cg.showScores && ST_LadderHudActive()) return qfalse;")
    mark = 'cg.scoreFadeTime = cg.time;\n\tcg.scoreBoardShowing = CG_DrawScoreboard();'
    change(draw, mark, mark + '\n    if (!cg.showScores && ST_LadderHudActive()) ST_DrawLadderScore(8);')
    change(cg / "st_community_hud.inc", 'if (score && cg_drawScores.integer)', 'if (score && cg_drawScores.integer && !ST_LadderHudActive())')
    portrait = cg / "cg_sabertrials_portrait.inc"
    source = portrait.read_text()
    if '&& !ST_LadderHudActive()' not in source:
        mark = 'if (cgs.gametype == GT_DUEL && client == ST_PortraitOpponent())'
        change(portrait, mark, 'if (cgs.gametype == GT_DUEL && client == ST_PortraitOpponent() && !ST_LadderHudActive())')


if __name__ == "__main__":
    import argparse
    import sys

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("role", choices=("game", "cgame"))
    parser.add_argument("codemp", type=Path, help="The composed source tree's codemp directory")
    args = parser.parse_args()
    sys.path.insert(0, str(HERE.parents[1] / "tools"))
    if args.role == "game":
        server(args.codemp / "game")
    else:
        client(args.codemp)
