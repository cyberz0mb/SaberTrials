"""Apply the current Controls editor to the integrated native sources without replacing other menus."""
from pathlib import Path
import csv
import json
import shutil

SOURCE = Path(__file__).resolve().parent
ROOT = SOURCE.parents[1]


def insert(path, old, new):
    data = path.read_bytes()
    newline = "\r\n" if b"\r\n" in data else "\n"
    text = data.decode("utf-8").replace("\r\n", "\n")
    if new in text:
        return
    if text.count(old) != 1:
        raise ValueError(f"Unexpected Controls integration in {path.name}: {old}")
    path.write_bytes(text.replace(old, new).replace("\n", newline).encode("utf-8"))


def controls(folder):
    main = folder / "ui_st_controls.inc"
    draw = folder / "ui_st_controls_draw.inc"
    insert(main, "static void SCUI_Start(void){",
           'namespace controlNavigation { static void start(); }\n'
           'static void SPN_OpenField(const char *value,void (*finish)(const char *),'
           'const char *title="Search",int maxBytes=79,bool asciiOnly=true);\n'
           'static void SCUI_Start(void){')
    insert(main, "SCUI_Status(SCUI_Call(STC_OPEN,0,0,0,NULL,NULL));}",
           "SCUI_Status(SCUI_Call(STC_OPEN,0,0,0,NULL,NULL));if(!themeClassic)controlNavigation::start();}")
    insert(main, "if(scui.modal==3)return 12;if(scui.tab==0)return 10;",
           "if(scui.modal==3)return 12;if(!themeClassic)return 9;if(scui.tab==0)return 10;")
    insert(draw, "static void SCUI_Draw(void){", '#include "ui_st_controls_navigation.inc"\nstatic void SCUI_Draw(void){')
    insert(draw, "scui.scrollbar.visible=false;RUI_Shell();",
           "scui.scrollbar.visible=false;RUI_Shell();\n if(!themeClassic){controlNavigation::draw();return;}")
    mark = "if(id!=13&&id!=10&&id!=11&&id!=12&&!SCUI_CommitField())return;"
    insert(main, mark, mark+"\n if(!themeClassic&&controlNavigation::click(hit))return;")
    insert(main, mark, "if(!themeClassic&&id==1301&&scui.field==11)scui.field=0;\n "+mark)
    insert(main, "if(key==A_ESCAPE||(themeClassic&&key==A_JOY1&&!scui.capture))",
           "if(!themeClassic&&controlNavigation::key(key))return qtrue;\n"
           " if(key==A_ESCAPE||(themeClassic&&key==A_JOY1&&!scui.capture))")


def frontend(tree):
    folder = tree / "codemp/ui"
    controls(folder)
    shutil.copyfile(SOURCE/"ui_st_controls_navigation.inc", folder/"ui_st_controls_navigation.inc")
    shutil.copyfile(SOURCE.parent/"profile/ui_st_name_keyboard.inc", folder/"ui_st_name_keyboard.inc")
    insert(folder/"ui_st_profile.inc", "if(!SPUI_IsMenu()){SPN_Close(false);spui.active=false;return;}",
           "if(!SPUI_IsMenu()){if(!spName.finishField&&!spName.finder)SPN_Close(false);spui.active=false;return;}")
    controls_file = folder/"ui_st_controls.inc"
    # Saved Configs is owned by the common Setup manager, including its staged edits.
    line = "if(id==106){if(scui.dirty)"
    insert(controls_file, line, "if(id==1703&&scui.modal==10){auto saved=SCUI_Call(STC_APPLY,0,0,0,NULL,NULL);"
           "SCUI_Status(saved);if(saved.status>0){scui.modal=0;SSUI_FromControls();}return;}\n "+line)
    main = folder/"ui_main.c"
    mark = "if(spName.active && spName.finder && !themeFinder::visible())SPN_Close(false);"
    insert(main,mark,mark+'\n if(spName.active && spName.finishField){\n'
           '  const auto owner=Menu_GetFocused();\n'
           '  if(ST_ClassicLayout()||!owner||!owner->window.name||spName.fieldOwner!=owner->window.name)SPN_Close(false);\n }')
    insert(main, '!ST_ClassicLayout() && SSUI_IsMenu() ? "1":"0"',
           '!ST_ClassicLayout() && (SSUI_IsMenu() || SCUI_IsMenu()) ? "1":"0"')
    insert(main, "\t\tSPUI_Draw();\n\t\tSWI_Draw();", "\t\tSPUI_Draw();\n\t\tSWI_Draw();\n"
           "        if(spName.active && spName.finishField)SPN_Draw();")
    insert(main,"if(spName.active && spName.finder){\n        if(key==A_JOY0)",
           "if(spName.active && (spName.finder||spName.finishField)){\n        if(key==A_JOY0)")
    insert(main,"if(spName.active && spName.finder){spName.focusNavigation=false;return;}",
           "if(spName.active && (spName.finder||spName.finishField)){spName.focusNavigation=false;return;}")


def controller(path):
    previous = 'const bool keyboard=consoleKeyboard||Cvar_VariableIntegerValue("st_uiNameKeyboard")!=0;'
    insert(path, previous,
           'const bool keyboard=consoleKeyboard||Cvar_VariableIntegerValue("st_uiNameKeyboard")!=0||\n'
           '                      Cvar_VariableIntegerValue("st_uiSetupNavigation")!=0;')


def menu_font(raster, menu):
    anchor="        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);"
    insert(raster,anchor,'''        // Preserve the whole shaped line in one texture for long translated menu captions.
        if(menu && bitmap.inkWidth>bitmap.width-4.f){
            if(FAILED(layout->SetMaxWidth(std::ceil(bitmap.inkWidth)+1.f)))return false;
            const float fit=(bitmap.width-4.f)/bitmap.inkWidth;
            target->SetTransform(D2D1::Matrix3x2F::Scale(fit,1.f,D2D1::Point2F(2.f,1.f)));
        }
'''+anchor)
    insert(menu,"y-3*scale,span*scale*aspect*pixelScale,",
           "y-3*scale,(entry.pixels+4)*scale*aspect*pixelScale,")


def engine(tree):
    controller(tree/"shared/sdl/st_controller.inc")
    menu_font(tree/"codemp/client/st_chat_raster.h",tree/"codemp/client/cl_st_menu_font.inc")
    from_file = SOURCE.parent/"menu-language/navigation.tsv"
    with from_file.open(encoding="utf-8", newline="") as file:
        translations = list(csv.DictReader(file, delimiter="\t"))
    languages = json.loads((SOURCE.parent/"translator/languages.json").read_text(encoding="utf-8"))
    win32 = tree/"codemp/win32"
    resources = win32/"openjk.rc"
    script = resources.read_bytes()
    declarations = script
    changed = False
    for language in languages:
        if language["id"]==1:
            continue
        path = win32/"menu-catalogs"/f'{language["id"]}.tsv'
        original = path if path.is_file() else from_file.parent/"catalogs"/path.name
        text = original.read_text(encoding="utf-8")
        catalog = dict(row.split("\t",1) for row in text.splitlines())
        declaration = f'{4100+language["id"]} RCDATA "menu-catalogs/{path.name}"'.encode("ascii")
        if declaration not in declarations:
            declarations += b"\n"+declaration+b"\n"
        entries = {row["English"]:row[language["code"]] for row in translations}
        if len(entries)!=len(translations) or not all(entries.values()):
            raise ValueError(f"Incomplete settings language table for {language['code']}")
        if original==path and all(catalog.get(key)==value for key,value in entries.items()):
            continue
        catalog.update(entries)
        data = "".join(f"{key}\t{value}\n" for key,value in sorted(catalog.items())).encode("utf-8")
        if len(data)>1024*1024:
            raise ValueError(f"Embedded menu catalog exceeds the client limit: {path.name}")
        path.write_bytes(data)
        changed = True
    if declarations!=script:
        resources.write_bytes(declarations)
    elif changed:
        resources.touch()


if __name__ == "__main__":
    frontend(ROOT/"dist/compat/frontend")
    engine(ROOT/"dist/compat/engine")
