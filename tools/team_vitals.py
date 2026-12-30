"""Use identical tinfo handling and HUD positions in the supported client modules."""
from pathlib import Path
import shutil
from staff_match import ROOT, edit

def stage(cgame):
    cgame=Path(cgame)
    name='cg_st_team_overlay.inc'
    shutil.copyfile(ROOT/'development-source/client-game/codemp/cgame'/name,cgame/name)
    def draw(s):
        if '#include "'+name+'"' not in s:
            a=s.index('static float CG_DrawTeamOverlay(')
            b=s.index('static void CG_DrawPowerupIcons',a)
            s=s[:a]+'#include "'+name+'"\n\n'+s[b:]
        anchor='y = CG_DrawTeamOverlay( y, qtrue, qtrue );'
        a=s.index(anchor);b=s.index('}',a)+1
        if 'integer == 2' not in s[b:b+95]:
            s=s[:b]+''' else if ( cg_drawTeamOverlay.integer == 2 || cg_drawTeamOverlay.integer == 3 ) {
        CG_DrawTeamOverlay(330, cg_drawTeamOverlay.integer == 2 ? qtrue : qfalse, qfalse);
    }'''+s[b:]
        return s
    edit(cgame/'cg_draw.c',draw)
    edit(cgame/'cg_cvar.c',lambda s:s.replace('cg_drawTeamOverlay.integer > 0 && cgs.gametype >= GT_SINGLE_PLAYER','cg_drawTeamOverlay.integer > 0'))
