"""Stage portrait framing in native and bundled public-server HUDs."""
from pathlib import Path
import shutil
from staff_match import ROOT, edit

SOURCE = ROOT / 'development-source/client-game/codemp/cgame'

def catalog(tree):
    path = tree / 'codemp/ui/st_setup_catalog.h'
    line = next(s for s in (ROOT/'development-source/setup/st_setup_catalog.h').read_text().splitlines()
                if s.startswith(' {"st_portraitPosition"'))
    edit(path, lambda s: s if line in s else s.replace(' {"st_portraitSize"',line+'\n {"st_portraitSize"'))

def stage(tree):
    path = tree / 'codemp/cgame'
    shutil.copyfile(ROOT/'development-source/compatibility/st_hud_layout.h',tree/'codemp/qcommon/st_hud_layout.h')
    for name in ('cg_sabertrials_portrait.inc', 'cg_st_portrait_fit.inc', 'cg_st_team_overlay.inc'):
        shutil.copyfile(SOURCE/name, path/name)
    def cvars(s):
        rows = [l for l in (SOURCE/'cg_xcvar.h').read_text().splitlines() if 'XCVAR_DEF( st_portrait' in l]
        for row in rows:
            if row.split(',')[0] not in s:
                s = s.replace('XCVAR_DEF( cg_drawEnemyInfo',row+'\nXCVAR_DEF( cg_drawEnemyInfo')
        return s
    edit(path/'cg_xcvar.h', cvars)
    def draw(s):
        if 'static float CG_DrawEnemyInfo(float y) { return ST_DrawPortrait(' in s:
            guard = 'ST_LadderHudActive() ? qtrue : qfalse' if 'ST_LadderHudActive()' in s else 'qfalse'
            start = s.index('return ST_DrawPortrait(',s.index('static float CG_DrawEnemyInfo(float y) {'))
            end = s.index(';',start)
            return s[:start] + 'return ST_DrawPortrait(y, '+guard+', qtrue)' + s[end:]
        marker='static float CG_DrawEnemyInfo ( float y )\n{'
        # Base and JA+ share one flood limit for chat and scoreboard commands.
        # Use the scores already received from the ordinary scoreboard there.
        s=s.replace('return ST_DrawPortrait(y,qfalse);','return ST_DrawPortrait(y,qfalse,qfalse);')
        if 'return ST_DrawPortrait(y,qfalse,qfalse)' not in s:
            if marker not in s: raise ValueError('Missing base HUD portrait')
            s=s.replace(marker,'#include "cg_sabertrials_portrait.inc"\n\n'+marker+
                        '\n    if (stCommunityHudStyle.integer == 1) return ST_DrawPortrait(y,qfalse,qfalse);')
        return s
    edit(path/'cg_draw.c',draw)
    def add(pathname, anchor, addition):
        edit(path/pathname, lambda s: s if addition.strip() in s else s.replace(anchor,anchor+addition,1))
    add('cg_main.c','void CG_Shutdown( void )\n{','\n    ST_PortraitClear();')
    add('cg_players.c','void CG_NewClientInfo( int clientNum, qboolean entitiesInitialized ) {','\n    ST_PortraitInvalidate(clientNum);')
    edit(path/'cg_local.h',lambda s:s if 'void ST_PortraitClear(' in s else s.replace('void CG_NewClientInfo(',
                       'void ST_PortraitClear(void);\nvoid ST_PortraitInvalidate(int clientNum);\nvoid CG_NewClientInfo('))
