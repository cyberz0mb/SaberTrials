"""Add the main menu's update prompt to the native menu source.

  python stage_update_prompt.py <Source folder>   apply to the ui overlay of an extracted source kit

The project's own menu stage (development-source/community/stage.py) calls ui() instead.
"""
import hashlib
import json
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = ("st_update_core.h", "update_link.h", "update_link.cpp", "ui_st_update.inc")


def insert(path, anchor, addition, before=False):
    """Insert whole lines next to an anchor that must occur once. Repeating it changes nothing."""
    original = path.read_bytes().decode("utf8")
    text = original.replace("\r\n", "\n")
    if addition in text:
        return
    if text.count(anchor) != 1:
        raise RuntimeError(f"Unexpected {path.name} near {anchor!r}")
    text = text.replace(anchor, addition + anchor if before else anchor + addition)
    path.write_bytes((text.replace("\n", "\r\n") if "\r\n" in original else text).encode("utf8"))


def ui(tree):
    folder = Path(tree) / "codemp/ui"
    for name in FILES:
        shutil.copyfile(HERE / name, folder / name)
    lists = next(p for p in folder.iterdir() if p.name.lower() == "cmakelists.txt")
    insert(lists, '"${MPDir}/ui/lounge_media.cpp"', ' "${MPDir}/ui/update_link.cpp"')
    main = folder / "ui_main.c"
    insert(main, '#include "ui_st_dlc.inc"\n', '#include "ui_st_update.inc"\n')
    insert(main, "    STLoungeShutdownGIF();\n", "    updateLink::stop();\n")
    insert(main, '#include "lounge_media.h"\nvoid UI_Shutdown( void ) {', '#include "update_link.h"\n', before=True)
    insert(main, "    if (dlcMenu::keyEvent(key,down)) return;\n", "    if (updateMenu::keyEvent(key,down)) return;\n", before=True)
    insert(main, "    if (dlcMenu::open) { dlcMenu::dragToCursor(); return; }\n",
           "    if (updateMenu::open()) { updateMenu::mouse(); return; }\n", before=True)
    insert(main, "dlcMenu::paint();\n", "    updateMenu::paint();\n")


def kit(source):
    root = Path(source) / "overlays/ui"
    ui(root)
    record = Path(source) / "overlays.json"
    hashes = json.loads(record.read_text(encoding="utf8"))
    lists = next(p for p in (root / "codemp/ui").iterdir() if p.name.lower() == "cmakelists.txt").name
    for name in (*FILES, "ui_main.c", lists):
        key = "codemp/ui/" + name
        hashes["ui"][key] = hashlib.sha256((root / key).read_bytes()).hexdigest()
    record.write_text(json.dumps(hashes, indent=2) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    kit(sys.argv[1])
