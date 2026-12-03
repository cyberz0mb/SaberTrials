"""Stage the staff shortcuts alongside the existing Controls and staff implementations."""
from pathlib import Path
import shutil

from player_ignore import replace


ROOT = Path(__file__).resolve().parents[1]
STAFF = ROOT / "development-source/staff/codemp"


def catalog(tree):
    from live_match_update import catalog as toggle_rows, edit
    edit(tree / "codemp/ui/st_controls_catalog.h", toggle_rows)
    source = (ROOT / "development-source/controls/st_controls_catalog.h").read_text()
    begin = source.index(" // Moderator shortcuts\n")
    end = source.index(" // End moderator shortcuts\n", begin) + len(" // End moderator shortcuts\n")
    anchor = ' {"Ignore player","ignore"'
    replace(tree / "codemp/ui/st_controls_catalog.h", anchor, source[begin:end] + anchor)


def stage_engine(tree):
    from staff_match import stage
    catalog(tree)
    for name in ("cl_staff.cpp", "cl_staff_picker.inc", "cl_staff_match.inc"):
        shutil.copyfile(STAFF / "client" / name, tree / "codemp/client" / name)

    stage(tree / "codemp", client=True)


def stage_frontend(tree):
    catalog(tree)
    ui = tree / "codemp/ui"
    shutil.copyfile(STAFF / "ui/ui_staff_picker.inc", ui / "ui_staff_picker.inc")
    replace(ui / "ui_shared.c", '#include "menu_items.inc"',
            '#include "menu_items.inc"\n#include "ui_staff_picker.inc"')
    anchor = "void Menu_Paint(menuDef_t *menu, qboolean forcePaint) {"
    replace(ui / "ui_shared.c", anchor,
            "#ifdef UI_BUILD\nstatic void ST_LayoutStaffPicker(menuDef_t *menu);\n#endif\n" + anchor)
    anchor = " if(!ST_LegacyShouldPaint(menu))return;"
    replace(ui / "ui_shared.c", anchor, anchor + "\n ST_LayoutStaffPicker(menu);")
    anchor = "static void UI_OpenMenu_f( void ) {"
    replace(ui / "ui_atoms.c", anchor, 'extern bool ST_AddStaffPicker();\n' + anchor + '''
    if (!Q_stricmp(UI_Argv(1),"st_staff_picker") && !ST_AddStaffPicker()) return;''')
