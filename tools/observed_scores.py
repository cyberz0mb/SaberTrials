"""Hook the ordinary obituary event into the Saber Trials scoreboard."""
from pathlib import Path


def stage(tree):
    cg = tree / "codemp/cgame"
    source = Path(__file__).resolve().parents[1] / "development-source/compatibility"
    (cg / "st_observed_scores.h").write_bytes((source / "st_observed_scores.h").read_bytes())
    for name, anchor, replacement in [
        ("cg_event.c", "static void CG_Obituary( entityState_t *ent ) {",
         '#include "st_observed_scores.h"\nint stObservedKills[MAX_CLIENTS], stObservedDeaths[MAX_CLIENTS];\n'
         'static void CG_Obituary( entityState_t *ent ) {'),
        ("cg_event.c", "attacker = ent->otherEntityNum2;", "attacker = ent->otherEntityNum2;\n\tST_CountDeath(target, attacker);"),
        ("cg_servercmds.c", "static void CG_MapRestart( void ) {",
         'static void CG_MapRestart( void ) {\n\tST_ResetObservedScores();'),
        ("cg_servercmds.c", "CG_NewClientInfo( num - CS_PLAYERS, qtrue);",
         "if (!*str || !cgs.clientinfo[num-CS_PLAYERS].infoValid) {\n"
         "            stObservedKills[num-CS_PLAYERS] = stObservedDeaths[num-CS_PLAYERS] = 0;\n"
         "        }\n\t\tCG_NewClientInfo( num - CS_PLAYERS, qtrue);"),
        ("cg_main.c", "memset( &cg, 0, sizeof(cg));",
         "memset( &cg, 0, sizeof(cg));\n\tST_ResetObservedScores();"),
    ]:
        path = cg / name
        text = path.read_text()
        if replacement in text:
            continue
        if text.count(anchor) != 1:
            raise ValueError(f"Unexpected {name} score hook: {anchor}")
        if name in ("cg_main.c", "cg_servercmds.c") and '#include "st_observed_scores.h"' not in text:
            text = text.replace('#include "cg_local.h"', '#include "cg_local.h"\n#include "st_observed_scores.h"', 1)
        path.write_text(text.replace(anchor, replacement))

    painter = tree / "codemp/ui/st_presentation_draw.inc"
    text = painter.read_text()
    if '/* Observed K/D */' not in text:
        # All non-TFFA modes use the four-column layout, including duel W/L.
        for next_branch in ("}else if(b->mode==0){", "}else{"):
            marker = "}else if(b->classicStats && b->mode!=0){"
            if marker in text:
                a = text.index(marker)
                b = text.index("\n "+next_branch, a)
                text = text[:a] + text[b+2:]
        a = text.index("}else if(b->mode==0){")
        b = text.index("\n }else{", a)
        c = text.index('\n }\n snprintf(value,sizeof(value),"%d",r->ping);', b)
        text = text[:a] + text[a:b].replace("}else if(b->mode==0){", "}else{ /* Observed K/D */") + text[c:]
        a = text.index("  if(b->mode==0){")
        b = text.index("  }else{", a)
        c = text.index("\n  }", b+8)
        text = text[:a] + text[text.index("   for(i=",a):b] + text[c+4:]
        text = text.replace("active && !b->classicStats", "active")
        text = text.replace('hasStats?value:"--",stpMuted', '(hasStats && (b->mode==3 || b->mode==4 || (b->mode==0 && r->hasTffaKd!=2)))?value:"--",stpMuted')
        text = text.replace('active&&(!b->classicStats||hasKd)', 'active&&r->assists>=0').replace('r->team==3?"--":value,stpText,1);\n }else{ /* Observed', 'r->team==3||r->assists<0?"--":value,stpText,1);\n }else{ /* Observed')
        painter.write_text(text)

    native = cg / "cg_sabertrials_presentation.inc"
    classic = cg / "st_classic_scoreboard.inc"
    if classic.exists() and "ST_DrawClassicConnectionBoard" in classic.read_text():
        path = classic
        anchor = "        row->ready ="
        fallback = """        if (!score->stTffaScoreStats) {
            row->hasTffaKd = 2;
            row->kills = ST_EstimatedKills(board.mode, row->score, stObservedKills[row->id]);
            row->deaths = stObservedDeaths[row->id];
            row->assists = -1;
            if (row->team != TEAM_SPECTATOR && !strstr(board.subtitle,"observed"))
                Q_strcat(board.subtitle,sizeof(board.subtitle),board.mode==GT_TEAM || board.mode==GT_FFA ?
                    "  /  Estimated kills & ratio; deaths observed since joining" : "  /  K/D observed since joining");
        }
"""
    else:
        path = native
        anchor = "  r->assists=s->assistCount;"
        fallback = """  if (b->mode!=GT_FFA && !r->hasTffaKd) {
   r->hasTffaKd=2;
   r->kills=ST_EstimatedKills(b->mode,r->score,stObservedKills[r->id]); r->deaths=stObservedDeaths[r->id];
   if(r->team!=TEAM_SPECTATOR && !strstr(b->subtitle,"observed"))
    Q_strcat(b->subtitle,sizeof(b->subtitle),b->mode==GT_TEAM ?
      "  /  Estimated kills & ratio; deaths observed since joining" : "  /  K/D observed since joining");
  }
"""
    text = path.read_text()
    if fallback not in text and "K/D observed since joining" in text:
        start = text.index("        if (!score->stTffaScoreStats) {" if path == classic else "  if (b->mode!=GT_FFA && !r->hasTffaKd) {")
        text = text[:start] + fallback + text[text.index(anchor,start):]
        path.write_text(text)
    if fallback not in text:
        if text.count(anchor) != 1:
            raise ValueError(f"Unexpected board layout in {path}")
        path.write_text('#include "st_observed_scores.h"\n' + text.replace(anchor,fallback+anchor))
