"""Stage the native NPC definition loader in a Windows or Linux game source tree."""
from pathlib import Path

from staff_match import ROOT, edit


def stage(game_dir: Path):
    def loader(source):
        include = '#include "st_npc_loader.inc"'
        if include in source:
            return source
        storage = '#define MAX_NPC_DATA_SIZE 0x40000\nchar\tNPCParms[MAX_NPC_DATA_SIZE];'
        start = source.index('char npcParseBuffer[MAX_NPC_DATA_SIZE];')
        end = source.index('\n}', source.index('void NPC_LoadParms( void )', start)) + 2
        if source.count(storage) != 1:
            raise ValueError('Unexpected NPC definition storage')
        return (source[:start] + include + source[end:]).replace(
            storage, 'static char npcEmptyParms[1];\nstatic char *NPCParms = npcEmptyParms;')

    def shutdown(source):
        if 'NPC_FreeParms();' in source:
            return source
        declaration = 'void G_ShutdownGame( int restart ) {'
        anchor = '\tBG_ClearAnimsets();'
        if source.count(declaration) != 1 or source.count(anchor) != 1:
            raise ValueError('Unexpected game shutdown function')
        return source.replace(declaration, 'extern void NPC_FreeParms(void);\n' + declaration).replace(
            anchor, '\tNPC_FreeParms();\n' + anchor)

    data = (ROOT / 'development-source/bot-navigation/st_npc_loader.inc').read_bytes()
    target = game_dir / 'st_npc_loader.inc'
    if not target.exists() or target.read_bytes() != data:
        target.write_bytes(data)
    edit(game_dir / 'NPC_stats.c', loader)
    edit(game_dir / 'g_main.c', shutdown)
