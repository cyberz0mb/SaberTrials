"""Stage the status indicators in the client and the three supported presentation modules."""
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "development-source/player-status"


def edit(path, before, after):
    text = path.read_text(encoding="utf-8")
    if after in text:
        return
    if text.count(before) != 1:
        raise ValueError(f"Unexpected status insertion point in {path}: {before[:75]}")
    path.write_text(text.replace(before, after), encoding="utf-8", newline="\n")


def copy(src, dst):
    if not dst.exists() or src.read_bytes() != dst.read_bytes():
        shutil.copyfile(src, dst)


def stage_cgame(tree):
    cg = tree / "codemp/cgame"
    for name in ("st_status.h", "cg_player_status.inc"):
        copy(SOURCE/name, cg/name)
    copy(ROOT/"development-source/chat/st_chat_appearance.h", cg/"st_chat_appearance.h")
    if (cg/"st_wearable_id.h").is_file():
        copy(ROOT/"development-source/compatibility/wearable_id.h", cg/"st_wearable_id.h")
    players = cg/"cg_players.c"
    header = cg/"cg_local.h"
    proto = "void CG_NewClientInfo( int clientNum, qboolean entitiesInitialized );"
    edit(header,proto,proto+"\nqboolean ST_UpdatePlayerActivity(int id, const char *info);")
    info = "configstring = CG_ConfigString( clientNum + CS_PLAYERS );"
    edit(players,info,info+"\n\tST_UpdatePlayerActivity(clientNum, configstring);")
    server = cg/"cg_servercmds.c"
    update = "CG_NewClientInfo( num - CS_PLAYERS, qtrue);"
    edit(server,update,"if (!ST_UpdatePlayerActivity(num - CS_PLAYERS, str)) "+update)
    anchor = "static void CG_PlayerSprites( centity_t *cent ) {"
    edit(players, anchor, '#include "cg_player_status.inc"\n\n' + anchor)
    start = "else if ( cent->currentState.eType != ET_NPC && //don't draw talk balloons on NPCs"
    end = "CG_PlayerFloatSprite( cent, cgs.media.balloonShader );\n\t\treturn;\n\t}"
    text = players.read_text()
    if "else ST_PlayerStatus(cent);" not in text:
        i = text.index(start)
        j = text.index(end,i) + len(end)
        edit(players,text[i:j],"else ST_PlayerStatus(cent);")
    main = cg/"cg_main.c"
    edit(main,"\tCG_RegisterGraphics();","\tCG_RegisterGraphics();\n\t{ extern void ST_RegisterPlayerStatus(void); ST_RegisterPlayerStatus(); }")


def stage_catalog(tree):
    catalog = tree/"codemp/ui/st_setup_catalog.h"
    source = (ROOT/"development-source/setup/st_setup_catalog.h").read_text().splitlines()
    text = catalog.read_text()
    for name, anchor in (("st_pauseHolocron","st_menuTheme"), ("r_stHairMotion","r_stModelMotion")):
        key = ' {"'+name+'",'
        row = next(line for line in source if line.startswith(key))
        lines=[line for line in text.splitlines() if not line.startswith(key)]
        at=next(i for i,line in enumerate(lines) if line.startswith(' {"'+anchor+'",'))
        lines.insert(at+1,row)
        text="\n".join(lines)+"\n"
    text=text.replace('"r_stModelMotion","Character motion"','"r_stModelMotion","Tail and cloth motion"')
    if text!=catalog.read_text():
        catalog.write_text(text,newline="\n")


def stage_engine(tree):
    client = tree/"codemp/client"
    for name in ("st_status.h","cl_player_status.inc"):
        copy(SOURCE/name, client/name)
    copy(ROOT/"development-source/compatibility/wearable_id.h", client/"st_wearable_id.h")
    main = client/"cl_main.cpp"
    edit(main,'#include "st_wearable_wire.inc"','#include "st_wearable_wire.inc"\n#include "cl_player_status.inc"')
    edit(main,"\tCL_InitInput ();","\tCL_InitInput ();\n\tplayerStatus::init();")
    edit(main,"void CL_CheckUserinfo( void ) {","void CL_CheckUserinfo( void ) {\n    playerStatus::update();\n    playerStatus::requestUpdate();")
    edit(main,"JA_Userinfo(info);\n        ST_OutfitUserinfo(info);","JA_Userinfo(info);\n        ST_OutfitUserinfo(info);\n        playerStatus::write(info);")
    connect = '        ST_OutfitUserinfo(info);\n\n\t\tCom_sprintf(data, sizeof(data), "connect'
    edit(main,connect,connect.replace('ST_OutfitUserinfo(info);','ST_OutfitUserinfo(info);\n        playerStatus::writeConnectInfo(info);'))
    edit(client/"client.h","void CL_RememberGameSwitch(", "void ST_StatusInput();\nvoid CL_RememberGameSwitch(")
    keys=client/"cl_keys.cpp"
    anchor="void CL_KeyDownEvent( int key, unsigned time )\n{"
    edit(keys,anchor,anchor+"\n    ST_StatusInput();")
    inp=client/"cl_input.cpp"
    anchor="void CL_MouseEvent( int dx, int dy, int time ) {"
    edit(inp,anchor,anchor+"\n    if (dx || dy) ST_StatusInput();")
    anchor="\tcl.joystickAxis[axis] = value;"
    edit(inp,anchor,"    if (abs(value)>6000 && abs(value-cl.joystickAxis[axis])>256) ST_StatusInput();\n"+anchor)
    anchor="\tCL_FinishMove( &cmd );"
    walking = "if (cmd.forwardmove || cmd.rightmove || cmd.upmove || (cmd.buttons & ~BUTTON_TALK)) ST_StatusInput();"
    activity = walking.replace("~BUTTON_TALK", "~(BUTTON_TALK | BUTTON_WALKING)")
    if walking in inp.read_text():
        edit(inp,walking,activity)
    else:
        edit(inp,anchor,anchor+"\n    "+activity)
    # The client reads the same embedded cosmetic art on local and foreign servers.
    win=tree/"codemp/win32"
    art=win/"status-art"
    art.mkdir(exist_ok=True)
    rc=[]
    resource_list=client/"full_ui_resources.inc"
    entries=[line for line in resource_list.read_text().splitlines() if line.strip() and '"gfx/st_status/' not in line]
    for i, name in enumerate(("aurebesh","energy","jedi","sith"), start=27000):
        copy(SOURCE/"art"/(name+".png"),art/(name+".png"))
        entries.append(f'{{"gfx/st_status/{name}.png",{i}}},')
        rc.append(f'{i} RCDATA "status-art/{name}.png"')
    resource_text="\n".join(sorted(entries,key=str.upper))+"\n"
    if resource_list.read_text()!=resource_text:
        resource_list.write_text(resource_text)
    rcpath=win/"st_player_status.rc"
    rc_text="\n".join(rc)+"\n"
    if not rcpath.exists() or rcpath.read_text()!=rc_text:
        rcpath.write_text(rc_text)
    edit(win/"openjk.rc",'#include "st_wearable_resources.rc"','#include "st_wearable_resources.rc"\n#include "st_player_status.rc"')
    edit(client/"full_ui.inc",'if(Q_stricmp(path,"st_music/ui/player.menu")',
         'if(Q_stricmpn(path,"gfx/st_status/",14) && Q_stricmp(path,"st_music/ui/player.menu")')
