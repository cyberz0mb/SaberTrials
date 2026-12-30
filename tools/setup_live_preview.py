"""Stage the live Setup preview after the native menu and renderer overlays."""
from pathlib import Path
import runpy
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/setup"


def include(folder, *names):
    for name in names:
        source, dest = SOURCE / name, folder / name
        if not dest.exists() or dest.read_bytes() != source.read_bytes():
            shutil.copyfile(source, dest)


def patch(path, marker, changes):
    source = path.read_text()
    if marker in source:
        return
    for old, new in changes:
        if source.count(old) != 1:
            raise ValueError(f"{path.name}: expected one {old!r}")
        source = source.replace(old, new)
    path.write_text(source)


def stage_engine(tree):
    folder = tree / "codemp/client"
    include(folder, "cl_st_fog_preview.inc")
    patch(folder / "cl_st_setup.inc", '#include "cl_st_fog_preview.inc"', [
        ("const ssSetting_t *typed=nullptr,const char *text=nullptr){",
         "const ssSetting_t *typed=nullptr,const char *text=nullptr,int perspective=0){"),
        ('  }\n }\n auto* transport=Cvar_Get("st_setupCameraPreview"',
         '  }\n  if(perspective) Info_SetValueForKey(preview,"cg_thirdPerson",perspective==1?"1":"0");\n }\n auto* transport=Cvar_Get("st_setupCameraPreview"'),
        ("static std::string SS_Disabled(", '#include "cl_st_fog_preview.inc"\nstatic std::string SS_Disabled('),
        ("void STSetup_Frame(){", "void STSetup_Frame(){\n if(ssHasLivePreview && !(Key_GetCatcher() & KEYCATCH_UI)) SS_ClearLivePreview();"),
        ("SS_PublishCameraPreview(q->a!=0,typed,q->text);return 1;",
         "SS_PublishFogPreview(q->b!=0);\n    SS_PublishCameraPreview(q->a!=0,typed,q->text,q->c);\n    ssHasLivePreview=q->a||q->b;return 1;"),
        ("case 104:SS_PublishCameraPreview(false);", "case 104:SS_ClearLivePreview();"),
    ])
    stage_interface_engine(folder)


def stage_ui(tree):
    folder = tree / "codemp/ui"
    shutil.copyfile(SOURCE.parent/"compatibility/st_hud_layout.h",tree/"codemp/qcommon/st_hud_layout.h")
    include(folder, "ui_st_live_preview.inc", "ui_st_preview_fade.inc", "ui_st_preview_room.inc", "st_setup_preview_scene.h")
    main = folder / "ui_main.c"
    patch(main, '#include "ui_st_preview_fade.inc"', [
        ("void UI_SetColor( const float *rgba ) {",
         '#include "ui_st_preview_fade.inc"\nnamespace setupRoom { static void shutdown(); }\nvoid UI_SetColor( const float *rgba ) {'),
        ("void UI_Shutdown( void ) {", "void UI_Shutdown( void ) {\n    setupRoom::shutdown();"),
        ("trap = import;", "trap = setupPaint::install(import);"),
        (" const auto* focused = Menu_GetFocused();\n const bool hideGameHud",
         " const float menuOpacity=setupPreview::frame(realtime);\n const auto* focused = Menu_GetFocused();\n const bool hideGameHud"),
        ("(!ST_ClassicLayout() && (SSUI_CameraView() ||", "(!ST_ClassicLayout() && (setupPreview::kind!=setupPreview::Kind::None ||"),
        ('trap->Cvar_Set("st_uiHideGameHud", hideGameHud ? "1" : "0");',
         '''trap->Cvar_Set("st_uiHideGameHud", hideGameHud ? "1" : "0");
 if(menuOpacity<1.f && !RUI_Connected()) setupRoom::draw();
 if(menuOpacity<=0.f) return;
 setupPaint::Layer menuLayer(menuOpacity);'''),
    ])
    setup = folder / "ui_st_setup.inc"
    patch(setup, '#include "ui_st_live_preview.inc"', [
        ("static int SSUI_Dirty()", '#include "ui_st_live_preview.inc"\n#include "ui_st_preview_room.inc"\nstatic int SSUI_Dirty()'),
        ("static void SSUI_End(){", "static void SSUI_End(){setupPreview::reset();SSUI_Call(115);"),
        ("ssui.sliderW=h.w;}", "ssui.sliderW=h.w;if(ssui.drag)setupPreview::begin(h.a);}"),
        ("ssui.drag=0;ssui.scrollbar.dragging=false;", "ssui.drag=0;setupPreview::release();ssui.scrollbar.dragging=false;"),
        (" if(key==A_ESCAPE||(themeClassic&&key==A_JOY1))",
         """ if(setupPreview::held){
  if(key==A_ESCAPE){ssui.drag=0;setupPreview::release();}
  return qtrue;
 }
 if(key==A_ESCAPE||(themeClassic&&key==A_JOY1))"""),
    ])
    draw = folder / "ui_st_setup_draw.inc"
    patch(draw, "const int columns=2,rowHeight=43;", [
        (""" const bool typingCamera=SSUI_CameraView() && ssui.field==1 && ssui.setting>=0;
 SSUI_Call(115,SSUI_CameraView(),0,0,typingCamera?ssSettings[ssui.setting].name:nullptr,typingCamera?ssui.edit:nullptr);
""", ""),
        ("SSUI_Setting(float x,float y,int i,bool compact)", "SSUI_Setting(float x,float y,int i)"),
        ("offset=compact?112:camera?142:180", "offset=camera?142:180"),
        ("rowWidth=compact?238:286", "rowWidth=286"),
        ("y+(compact?6:1)", "y+1"),
        ('if(!compact){if(strcmp(s.group,"Translation"))', '{if(strcmp(s.group,"Translation"))'),
        ("slider=compact?45:51,number=compact?39:49", "slider=51,number=49"),
        ("y+(compact?26:40)", "y+40"),
        (" const bool compact=SSUI_CameraView();\n const int columns=compact?1:2, rowHeight=compact?29:43;", " const int columns=2,rowHeight=43;"),
        ("SSUI_Setting(20+column*302,ry,i,compact)", "SSUI_Setting(20+column*302,ry,i)"),
        (" SSUI_Scrollbar(top,bottom,compact?259.f:611.f);\n if(compact)UI_FillRect(273,183,1,245,scuLine);", " SSUI_Scrollbar(top,bottom);"),
        ('ssui.status[0]?ssui.status:SSUI_Dirty()?"Unsaved changes":""',
         'ssui.status[0]?ssui.status:SSUI_Dirty()?"Unsaved changes":ssui.tab==SSUI_CameraTab?"Hold and drag a slider for a full-screen preview.":""'),
    ])
    rich = folder / "ui_st_rich.inc"
    patch(rich, "// Full-screen Setup preview", [
        ("static bool SSUI_CameraView();", "// Full-screen Setup preview is drawn behind the regular menu during a slider drag."),
        ("""  if(SSUI_CameraView()) {
   UI_DrawHandlePic(0,0,640,179,panel);
   UI_DrawHandlePic(0,179,274,254,panel);
   UI_DrawHandlePic(0,433,640,47,panel);
  }else if(RUI_Connected())""", "  if(RUI_Connected())"),
        (" const bool camera=SSUI_CameraView();\n", ""),
        ("640,camera?179:480,shade", "640,480,shade"),
        (""" if(camera){
  const vec4_t preview={.002f,.012f,.019f,.15f};
  UI_FillRect(0,179,274,254,opaque);
  UI_FillRect(274,179,366,254,preview);
  UI_FillRect(0,433,640,47,opaque);
 }else UI_FillRect""", " UI_FillRect"),
    ])
    stage_interface_ui(folder)


def stage_interface_engine(folder):
    include(folder, "st_setup_interface.h", "cl_st_interface_preview.inc", "cl_st_interface_hud.inc",
            "cl_st_interface_chat.inc", "cl_st_sample_hud.inc")
    # The actual channel panel and compact incoming feed have the same painters
    # for gameplay and Setup. Install the current authored implementation.
    chat = SOURCE.parent / "chat/cl_focus_chat.inc"
    live = folder / chat.name
    if live.read_bytes() != chat.read_bytes():
        shutil.copyfile(chat, live)
    patch(folder / "cl_st_setup.inc", '#include "cl_st_interface_preview.inc"', [
        ('#include "cl_st_fog_preview.inc"', '#include "cl_st_interface_preview.inc"\n#include "cl_st_fog_preview.inc"'),
        (" if(q->op==115)", " if(q->op==118){interfacePreview::paint(q->a,q->b);return 1;}\n if(q->op==115)"),
        ("SS_PublishFogPreview(q->b!=0);", "if(q->b!=2)interfacePreview::selected=interfacePreview::Part::None;\n    SS_PublishFogPreview(q->b==1);"),
    ])
    patch(folder / "cl_cgameapi.cpp", '#include "cl_st_interface_hud.inc"', [
        ('#include "foreign_camera.inc"', '#include "cl_st_interface_hud.inc"\n#include "foreign_camera.inc"'),
        ('#include "cl_focus_chat.inc"', '#include "cl_focus_chat.inc"\n#include "cl_st_interface_chat.inc"\n#include "cl_st_sample_hud.inc"'),
    ])
    patch(folder / "foreign_camera.inc", "interfacePreview::remember", [
        ("    settings.clear();", "    interfacePreview::hudHandles.clear();\n    settings.clear();"),
        ("    if(!Q_stricmp(name,\"cg_draw2D\"))", "    interfacePreview::remember(v,name);\n    if(!Q_stricmp(name,\"cg_draw2D\"))"),
        ("    const char *value=nullptr;", "    interfacePreview::apply(v);\n    const char *value=nullptr;"),
        ("    if(attached())apply(v);", "    if(attached())apply(v);else interfacePreview::apply(v);"),
    ])
    patch(folder / "foreign_hud_layout.inc", "interfacePreview::hudValue", [
        ("ST_HudClamp(scale->value, 75, 125)", 'ST_HudClamp(interfacePreview::hudValue("st_hudScale",scale?scale->value:100), 75, 125)'),
        ("ST_HudClamp(panelOpacity->value, 0, 100)", 'ST_HudClamp(interfacePreview::hudValue("st_hudOpacity",panelOpacity?panelOpacity->value:55), 0, 100)'),
        ("static void ST_DrawCombatHud(void) {\n    const playerState_t *ps = &cl.snap.ps;", "static void ST_DrawCombatHud(const playerState_t *ps=&cl.snap.ps) {"),
    ])
    patch(folder / "foreign_hud.inc", "interfacePreview::hudValue", [
        ("!style || style->integer!=1", '!style || (int)interfacePreview::hudValue("st_personalHud",style->integer)!=1'),
        ('if(Cvar_VariableIntegerValue("cg_drawStatus"))ST_DrawCombatHud();', 'if(interfacePreview::hudValue("cg_drawStatus",Cvar_VariableIntegerValue("cg_drawStatus")))ST_DrawCombatHud();'),
        ("if(showScore && showScore->integer)", 'if(showScore && interfacePreview::hudValue("cg_drawScores",showScore->integer))'),
    ])
    patch(folder / "cl_st_pad_menu.inc", '"st_uiSetupNavigation"', [
        ('button<=14&&!Cvar_VariableIntegerValue("st_uiNameKeyboard")',
         'button<=14&&!Cvar_VariableIntegerValue("st_uiNameKeyboard")&&!Cvar_VariableIntegerValue("st_uiSetupNavigation")'),
    ])
    console = folder / "cl_console.cpp"
    source = console.read_text()
    if "void interfacePreview::drawConsole" not in source:
        first = source.index("        if ( st_consoleOverlay->integer )")
        last = source.index("        re->SetColor( NULL );", first)+len("        re->SetColor( NULL );")
        backdrop = source[first:last].replace("st_consoleOverlay->integer", "overlay").replace(
            "frac >= 1.0f ? 1.0f : Com_Clamp( 0.0f, 1.0f, con_opacity->value )", "opacity")
        if "frac" in backdrop or "con_opacity" in backdrop:
            raise ValueError("Unexpected console backdrop")
        source = source[:first]+'        Con_DrawBackdrop(y,frac>=1.f?1.f:Com_Clamp(0.f,1.f,con_opacity->value),st_consoleOverlay->integer!=0);'+source[last:]
        marker = "void Con_DrawSolidConsole( float frac ) {"
        draw = '''#include "st_setup_interface.h"
static void Con_DrawBackdrop(int y,float opacity,bool overlay) {
'''+backdrop+'''
}
void interfacePreview::drawConsole(float opacity,bool overlay) {
    Con_DrawBackdrop(238,Com_Clamp(0.f,1.f,opacity),overlay);
    re->SetColor(console_color);
    re->DrawStretchPic(0,238,SCREEN_WIDTH,2,0,0,0,0,cls.whiteShader);
    re->SetColor(colorWhite);
    const char *lines[]={"Saber Trials","Console ready.","]"};
    for(int i=0;i<3;++i)
        for(int x=0;lines[i][x];++x)
            SCR_DrawSmallChar((x+1)*con.charWidth,cls.glconfig.vidHeight/2-(4-i)*con.charHeight,lines[i][x]);
    re->SetColor(nullptr);
}
'''
        if source.count(marker)!=1:
            raise ValueError("Missing console painter")
        console.write_text(source.replace(marker,draw+marker))


def stage_interface_ui(folder):
    runpy.run_path(str(SOURCE / "chat_preview.py"))["stage"](folder)
    draw = folder / "ui_st_setup_draw.inc"
    if "const int languageIndex=SS_COUNT-1;" in draw.read_text():
        patch(draw, 'strcmp(ssSettings[languageIndex].name,"st_menuLanguage")', [
            ("const int languageIndex=SS_COUNT-1;", 'int languageIndex=0;\n while(languageIndex<SS_COUNT && strcmp(ssSettings[languageIndex].name,"st_menuLanguage")) ++languageIndex;'),
            ('if(ssui.tab==2){groups.push_back({"Language",y});', 'if(ssui.tab==2 && languageIndex<SS_COUNT){groups.push_back({"Language",y});'),
            ("for(int i=0;i<languageIndex;){", "for(int i=0;i<SS_COUNT;){\n  if(i==languageIndex){++i;continue;}"),
            ("while(i<languageIndex&&ssSettings[i].tab", "while(i<SS_COUNT&&i!=languageIndex&&ssSettings[i].tab"),
        ])
    patch(folder / "ui_main.c", "setupPreview::draw();", [
        ("hideGameHud ? \"1\" : \"0\"", 'hideGameHud && !setupPreview::showGameHud() ? "1" : "0"'),
        (" if(menuOpacity<=0.f) return;", " if(menuOpacity<1.f) setupPreview::draw();\n if(menuOpacity<=0.f) return;"),
    ])
    patch(folder / "ui_main.c", '"st_uiSetupNavigation"', [
        ('trap->Cvar_Create("st_uiHideGameHud","0",CVAR_TEMP);',
         'trap->Cvar_Create("st_uiHideGameHud","0",CVAR_TEMP);\n    trap->Cvar_Create("st_uiSetupNavigation","0",CVAR_TEMP);'),
        ("    setupRoom::shutdown();", '    setupRoom::shutdown();\n    trap->Cvar_Set("st_uiSetupNavigation","0");'),
        (" const float menuOpacity=setupPreview::frame(realtime);",
         ' trap->Cvar_Set("st_uiSetupNavigation",!ST_ClassicLayout() && SSUI_IsMenu() ? "1":"0");\n const float menuOpacity=setupPreview::frame(realtime);'),
    ])
    patch(folder / "ui_st_setup_draw.inc", "setupPreview::forSetting(i)", [
        ("SCUI_Hit(vx,y,slider,23,2400+i,i,0);", "if(!scui.pointerMode && ssui.focus==2400+i) SCUI_Border(vx-2,y,slider+4,23,scuCyan);\n  SCUI_Hit(vx,y,slider,23,2400+i,i,0);"),
        ('if(camera||SSUI_ChatSetting(i)||!strcmp(s.name,"r_stFogDensity"))',
         'if(setupPreview::forSetting(i)!=setupPreview::Kind::None)'),
        ('ssui.tab==SSUI_CameraTab?"Hold and drag a slider for a full-screen preview."',
         '(ssui.tab==2||ssui.tab==SSUI_CameraTab)?"Hold a slider or use Left / Right to preview."'),
    ])
    setup = folder / "ui_st_setup.inc"
    patch(setup, "setupPreview::heldKey==key", [
        ("if(!down){if(key==A_MOUSE1){ssui.drag=0;setupPreview::release();ssui.scrollbar.dragging=false;}",
         "if(!down){if(setupPreview::heldKey==key)setupPreview::release();if(key==A_MOUSE1){ssui.drag=0;ssui.scrollbar.dragging=false;}"),
        ("if(setupPreview::held){", "if(setupPreview::held && !(setupPreview::directional(key) && setupPreview::directional(setupPreview::heldKey))){"),
        ("if(key==A_ESCAPE){ssui.drag=0;setupPreview::release();}", "if(key==A_ESCAPE||key==A_JOY1){ssui.drag=0;setupPreview::release();}"),
        ("SSUI_StageSlider(h.a,Com_Clamp(s.low,s.high,r.number+", "ssui.setting=h.a;if(!setupPreview::held)setupPreview::begin(h.a,key);SSUI_StageSlider(h.a,Com_Clamp(s.low,s.high,r.number+"),
    ])
    patch(setup, "setupPreview::padFocus", [
        ("static void SSUI_Start(){", "static void SSUI_Start(){setupPreview::padFocus=false;"),
        ("static void SSUI_Mouse(){scui.pointerMode=1;", "static void SSUI_Mouse(){setupPreview::padFocus=false;scui.pointerMode=1;"),
        (" if(!down){if(setupPreview::heldKey==key)", ''' if(down && key>=A_JOY11 && key<=A_JOY14)setupPreview::padFocus=true;
 if(key==A_MOUSE1 && setupPreview::padFocus && ((!down && setupPreview::heldKey==A_ENTER) || trap->Cvar_VariableValue("st_uiPadClick")))key=A_ENTER;
 if(!down){if(setupPreview::heldKey==key)'''),
        ("SSUI_Click(scui.hits[i]);break;}return qtrue;}\n if(key==A_CURSOR_LEFT", "SSUI_Click(scui.hits[i]);if(ssui.focus>=2400 && ssui.focus<2400+SS_COUNT)setupPreview::begin(scui.hits[i].a,key);break;}return qtrue;}\n if(key==A_CURSOR_LEFT"),
        ("ssui.setting=h.a;if(!setupPreview::held)", "scui.pointerMode=0;ssui.setting=h.a;if(!setupPreview::held)"),
    ])


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("ui", type=Path)
    args = parser.parse_args()
    stage_engine(args.engine)
    stage_ui(args.ui)
