"""Stage the player command finder and Classic presentation for generated native builds."""
from pathlib import Path
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source"

def insert(path, old, new):
    data = path.read_bytes()
    eol = "\r\n" if b"\r\n" in data else "\n"
    text = data.decode("utf-8").replace("\r\n", "\n")
    if new in text:
        return
    if text.count(old) != 1:
        raise ValueError(f"Could not stage Classic Interface at {path}: {old}")
    path.write_bytes(text.replace(old, new).replace("\n", eol).encode("utf-8"))

def header(folder):
    shutil.copyfile(SOURCE/"chat/st_chat_appearance.h", folder/"st_chat_appearance.h")

def engine(tree):
    client = tree/"codemp/client"
    header(client)
    shutil.copyfile(SOURCE/"menu-theme/command_finder.inc",client/"command_finder.inc")
    insert(client/"cl_st_setup.inc","static int STSetup_Controls(const stcRequest_t* q,stcReply_t* r){",
           '#include "command_finder.inc"\nstatic int STSetup_Controls(const stcRequest_t* q,stcReply_t* r){')
    insert(client/"cl_st_setup.inc"," if(q->op==100){SS_Open();", " if(q->op==117)return commandFinder::reply(q,r);\n if(q->op==100){SS_Open();")
    insert(client/"cl_main.cpp",'\tCmd_AddCommand( "st_record",','\textern void CL_FindCommand_f();\n\tCmd_AddCommand("st_find",CL_FindCommand_f,"Find commands and settings by name or description");\n\tCmd_AddCommand( "st_record",')

def frontend(tree):
    ui=tree/"codemp/ui"
    header(ui)
    for name in ("finder_items.inc","finder_ui.inc","classic_settings.h"):
        shutil.copyfile(SOURCE/"menu-theme"/name,ui/name)
    shutil.copyfile(SOURCE/"profile/ui_st_name_keyboard.inc",ui/"ui_st_name_keyboard.inc")
    p=ui/"ui_main.c"
    insert(p,"themeExtensions = themeInterface = false;","themeProfile = themeExtensions = themeInterface = false;")
    insert(p,"ThemeFrame();","ThemeFrame();\n if(spName.active && spName.finder && !themeFinder::visible())SPN_Close(false);")
    insert(p,"Menu_PaintAll(); MRUI_Draw(); }","Menu_PaintAll(); MRUI_Draw(); if(spName.active && spName.finder)SPN_Draw(); }")
    insert(p,"if (ThemeReturnKey(key,down)) return;",'''if(spName.active && spName.finder){
        if(key==A_JOY0)key=A_MOUSE1;
        else if(key==A_JOY1)key=A_ESCAPE;
        SPN_Key(key,down);return;
    }
    if (ThemeReturnKey(key,down)) return;''')
    insert(p,"if (MRUI_Mouse()) return;","if(spName.active && spName.finder){spName.focusNavigation=false;return;}\n\t\tif (MRUI_Mouse()) return;")


    insert(ui/"ui_main.c",'if (uiInfo.uiDC.Assets.cursorStr &&\n\t\t\t!Q_stricmp(uiInfo.uiDC.Assets.cursorStr, "ui/assets/sabertrials/cursor"))','if (themeClassic) {\n            UI_DrawHandlePic(uiInfo.uiDC.cursorx,uiInfo.uiDC.cursory,40,40,trap->R_RegisterShaderNoMip("cursor"));\n        } else if (uiInfo.uiDC.Assets.cursorStr &&\n\t\t\t!Q_stricmp(uiInfo.uiDC.Assets.cursorStr, "ui/assets/sabertrials/cursor"))')

    insert(ui/"ui_main.c",'const bool hideGameHud = !ST_ClassicLayout() && (SSUI_CameraView() ||','const bool hideGameHud = (themeClassic && focused && (trap->Key_GetCatcher() & KEYCATCH_UI)) || (!ST_ClassicLayout() && (SSUI_CameraView() ||')

    insert(ui/"ui_main.c",'"ingame_siegeclass")));\n trap->Cvar_Set("st_uiHideGameHud"','"ingame_siegeclass"))));\n trap->Cvar_Set("st_uiHideGameHud"')

    insert(ui/"ui_sabertrials_presentation.inc",'if(trap->Cvar_VariableValue("st_notifications")!=0)STP_DrawNoticeAt(&stpUIPainter,&stpNotice,uiInfo.uiDC.realTime,210,427,402);','if(trap->Cvar_VariableValue("st_notifications")!=0) {\n  if(themeClassic) {\n   float alpha=STP_NoticeAlpha(&stpNotice,uiInfo.uiDC.realTime);\n   if(alpha>0) {\n    const vec4_t gold={1,.80f,.40f,alpha};\n    STP_UIText(442,1,183,.59f,stpNotice.text,gold,1);\n   }\n  } else STP_DrawNoticeAt(&stpUIPainter,&stpNotice,uiInfo.uiDC.realTime,210,427,402);\n }')

    classic_focus(ui)


def classic_focus(ui):
    shutil.copyfile(SOURCE/"menu-theme/classic_focus.inc",ui/"classic_focus.inc")
    p=ui/"ui_shared.c"
    sig="void Item_TextColor(itemDef_t *item, vec4_t *newColor) {"
    insert(p,sig,'#include "classic_focus.inc"\n'+sig)
    window="Window_Paint(&item->window, parent->fadeAmount , parent->fadeClamp, parent->fadeCycle);"
    insert(p,window,window+"\n#ifdef UI_BUILD\n    ClassicRowStrip(item);\n#endif")
    # All native label/value paths use the same static focus ink, including binds and sliders.
    for dest in ("*newColor","newColor"):
        pulse=f"LerpColor(parent->focusColor,lowLight,{dest},0.5+0.5*sin((float)(DC->realTime / PULSE_DIVISOR)));"
        replacement=f"#ifdef UI_BUILD\n        if (ClassicRowActive(item)) memcpy({dest},colorWhite,sizeof(vec4_t));\n        else\n#endif\n        {pulse}"
        data=p.read_bytes()
        nl="\r\n" if b"\r\n" in data else "\n"
        text=data.decode().replace("\r\n","\n")
        if replacement not in text:
            if pulse not in text: raise ValueError("Missing native focus-color path")
            p.write_bytes(text.replace(pulse,replacement).replace("\n",nl).encode())


def build_materials(destination):
    from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo
    shader = SOURCE/"menu-theme/st_classic_menu.shader"
    info = ZipInfo("shaders/st_classic_menu.shader", (2026, 1, 1, 0, 0, 0))
    with ZipFile(destination, "w") as archive:
        archive.writestr(info, shader.read_bytes(), compress_type=ZIP_DEFLATED)
