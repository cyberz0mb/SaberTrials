from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parent

def replace(path, old, new):
    raw = path.read_bytes()
    ending = b'\r\n' if b'\r\n' in raw else b'\n'
    original = raw.replace(b'\r\n', b'\n').decode('utf-8')
    if new and new in original:
        return
    if original.count(old) != 1:
        raise ValueError(f'{path}: expected one instance of {old!r}')
    updated = original.replace(old, new)
    path.write_bytes(updated.encode().replace(b'\n', ending))

def stage(server):
    shutil.copyfile(SOURCE/'sv_clan_chat.inc', server/'sv_clan_chat.inc')
    replace(server/'sv_client.cpp','void SV_ExecuteClientCommand( client_t', '#include "sv_clan_chat.inc"\n\nvoid SV_ExecuteClientCommand( client_t')
    replace(server/'sv_client.cpp','if (SV_ASAllowed(cl-svs.clients)) GVM_ClientCommand( cl - svs.clients );',
            'if (SV_ASAllowed(cl-svs.clients)) {\n                if (!Q_stricmp(Cmd_Argv(0), "say_clan")) {\n                    if (cl->state == CS_ACTIVE) SV_ClanSay(cl);\n                } else GVM_ClientCommand(cl - svs.clients);\n            }')
    replace(server/'sv_client.cpp','!Q_stricmp(verb, "tell");','!Q_stricmp(verb, "tell") || !Q_stricmp(verb, "say_clan");')
    replace(server/'sv_init.cpp','Cvar_Get ("dmflags",', 'Cvar_Get("sv_stClanChat", "0", CVAR_SERVERINFO | CVAR_ARCHIVE);\n\tCvar_Get ("dmflags",')
    if (server/'sv_rcon_menu.inc').exists():
        replace(server/'sv_rcon_menu.inc','"say_team", "tell",','"say_team", "say_clan", "tell",')

if __name__ == '__main__':
    for folder in ('dist/compat/engine','dist/pug-01/engine'):
        stage(Path(folder)/'codemp/server')
