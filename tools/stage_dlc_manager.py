"""Stage the offline package library into the Windows engine and native UI."""
from pathlib import Path
import sys
import shutil

SOURCE = Path(__file__).resolve().parents[1] / "development-source/dlc-manager"


def insert(path, anchor, addition, before=True):
    original = path.read_text()
    if addition in original:
        return
    if original.count(anchor) != 1:
        raise RuntimeError(f"Unexpected {path.name} near {anchor!r}")
    new = addition + "\n" + anchor if before else anchor + "\n" + addition
    path.write_text(original.replace(anchor, new), newline="\n")


def engine(tree):
    base = tree / "codemp"
    for name in ("st_dlc_api.h", "st_dlc_files.inc", "st_dlc_integrity.inc", "st_dlc_recycle.inc", "st_dlc_core.inc"):
        shutil.copyfile(SOURCE / name, base / "qcommon" / name)
    fs = base / "qcommon/files.cpp"
    guard = "#if defined(_WIN32) && !defined(DEDICATED)"
    insert(fs, "void FS_Restart( int checksumFeed, qboolean inPlace ) {",
           guard + '\n#include "client/client.h"\n#include "st_dlc_files.inc"\n#endif')
    insert(fs, "FS_Shutdown(qfalse, inPlace);", guard + "\n    stdlc::applyPending();\n#endif", False)
    insert(fs, "qboolean FS_ConditionalRestart( int checksumFeed ) {",
           guard + "\n    if (stdlc::pending >= 0) { FS_Restart(checksumFeed); return qtrue; }\n#endif", False)
    target = base / "client/cl_st_controls.inc"
    previous = target.read_text()
    for limit in ("Resume", "CheckProgress"):
        previous = previous.replace("q->op<=stdlc::" + limit + ")return FS_DLCControls", "q->op<=stdlc::AddSelection)return FS_DLCControls")
    if previous != target.read_text():
        target.write_text(previous, newline="\n")
    insert(target, "static int STC_Controls(const stcRequest_t* q,stcReply_t* r){",
           '#ifdef _WIN32\n#include "qcommon/st_dlc_api.h"\nint FS_DLCControls(const stcRequest_t*,stcReply_t*);\n#endif')
    insert(target, "static int STC_Controls(const stcRequest_t* q,stcReply_t* r){",
           "#ifdef _WIN32\n if(q && r && q->op>=stdlc::Open && q->op<=stdlc::AddSelection)return FS_DLCControls(q,r);\n#endif", False)
    # Cached sound samples can outlive a renderer restart. Re-register them from
    # the new search paths alongside models and textures when a pack changes.
    insert(base / "client/cl_main.cpp", "// client is no longer pure untill new checksums are sent",
           "#ifdef _WIN32\n    extern bool FS_DLCReloadPending();\n"
           "    if (FS_DLCReloadPending() && cls.soundStarted) {\n"
           "        S_Shutdown();\n        cls.soundStarted = qfalse;\n    }\n#endif")


def ui(tree):
    folder = tree / "codemp/ui"
    for name in ("st_dlc_api.h", "ui_st_dlc.inc"):
        shutil.copyfile(SOURCE / name, folder / name)
    target = folder / "ui_main.c"
    insert(target, '#include "ui_st_main.inc"', '#ifdef _WIN32\n#include "ui_st_dlc.inc"\n#endif', False)
    insert(target, "void UI_KeyEvent( int key, qboolean down ) {", "#ifdef _WIN32\n    if (dlcMenu::keyEvent(key,down)) return;\n#endif", False)
    insert(target, "if (Menu_Count() > 0) {\n\t\t//menuDef_t *menu = Menu_GetFocused();",
           "#ifdef _WIN32\n    if (dlcMenu::open) { dlcMenu::dragToCursor(); return; }\n#endif")
    insert(target, "// draw cursor\n\tUI_SetColor( NULL );", "#ifdef _WIN32\n    dlcMenu::paint();\n#endif")


if __name__ == "__main__":
    {"engine": engine, "ui": ui}[sys.argv[1]](Path(sys.argv[2]))

