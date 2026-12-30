"""Exercise the shipping Controls screen using the normal engine input path on a private desktop."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/compatibility/weather"))
from scene_check import at, tap, run_private, stage_private_runtime


def click(x, y):
    return at(x, y) + tap("MOUSE1") + ["wait 7"]


def shot(name):
    return [f"screenshot_png {name}", "wait 4"]


def baseline():
    lines = ["ui_openmenu controlsMenu", "wait 20"] + shot("bindings")
    for x, name in [(248, "server"), (309, "mouse"), (370, "controller"), (462, "advanced"),
                    (150, "commands"), (551, "saved-configs")]:
        lines += click(x, 131) + shot(name)
    return lines


def key(name):
    return tap(name) + ["wait 5"]


def read(tag, setting):
    return ["echo START_" + tag, setting, "echo END_" + tag]


def candidate(compact):
    lines = ["ui_openmenu controlsMenu", "wait 20"] + shot("bindings")
    lines += click(67, 221) + shot("combat")
    lines += click(67, 126) + key("JOY14") + key("JOY0") + shot("mouse")
    if not compact:
        lines += click(463, 248) + read("invert_staged", "m_pitch") + key("ESCAPE") + shot("pending")
        lines += click(133, 307) + click(427, 452) + read("invert_cancelled", "m_pitch")
    lines += click(64, 194) + shot("mouse-advanced")
    lines += click(261, 127) + shot("controller")
    if not compact:
        lines += click(62, 166) + key("RIGHTARROW") + key("JOY14") + click(550, 452)
        lines += read("controller_applied", "st_controllerHorizontal")
    lines += click(60, 193) + shot("controller-device") + click(60, 220) + shot("controller-mapping")
    lines += key("JOY10") + shot("controller-mapping-2")
    if not compact:
        lines += click(390, 210) + shot("action-picker") + key("JOY1")
    lines += click(358, 127) + shot("advanced") + click(64, 193) + shot("commands")
    if not compact:
        lines += click(582, 211) + shot("command-edit") + key("ESCAPE")
    lines += click(64, 221) + shot("server") + click(64, 249) + shot("saved-configs")
    lines += click(45, 452) + shot("config-return")
    if compact:
        return lines
    lines += click(65, 127) + click(70, 193) + ["set st_virtualKeyboard 1"]
    lines += at(495,164) + key("JOY0") + shot("pad-keyboard")
    for column, row in [(3,2), (2,1), (7,1), (5,3), (4,1)]:  # Feint from the Movement group
        lines += click(round(110+41.5*column), 193+33*row)
    lines += click(498,405) + ["set st_virtualKeyboard 0"] + shot("search-feint")
    lines += click(568,211) + shot("capture") + key("F7") + click(549,452)
    lines += read("saved_binding","bind F7") + read("retained_binding","bind F8")
    lines += click(568,211) + key("F8") + shot("conflict") + key("ESCAPE")
    lines += ["set ui_menuFilesMP ui/jampingame.txt","ui_load","wait 20",
              "ui_openmenu ingame_controls","wait 20"] + shot("pause-controls")
    return lines


def classic():
    return (["set st_menuTheme 0","wait 20","ui_openmenu controlsMenu","wait 20"]
            + shot("classic-retail") + click(211,365) + ["wait 16"] + shot("classic-extended")
            + key("ESCAPE") + ["wait 16"] + shot("classic-back"))


def edit_cases():
    lines=["set sensitivity 50","bind SHIFT +scoresx","ui_openmenu controlsMenu","wait 20"]
    lines+=click(162,127)+click(466,201)+key("BACKSPACE")+shot("numeric-draft")
    lines+=click(549,452)+read("typed_applied","sensitivity")
    lines+=click(466,201)+key("BACKSPACE")+click(428,452)+read("invalid_cancelled","sensitivity")
    lines+=click(357,127)+click(67,193)+click(582,211)+key("BACKSPACE")+click(208,248)
    lines+=click(304,177)+click(497,395)+shot("command-draft-restored")
    lines+=click(498,308)+click(549,452)+read("draft_staged","bind SHIFT")
    lines+=["set st_menuLanguage 2","wait 12"]+click(65,127)+shot("spanish-bindings")
    lines+=click(258,127)+click(64,192)+shot("spanish-controller")
    lines+=["set st_menuLanguage 4","wait 12"]+click(358,127)+shot("japanese-advanced")
    return lines


def run(mode, size, ui, executable):
    width, height = (int(part) for part in size.split("x"))
    client = ROOT / "client"
    run_dir, mod, home, cmd, env = stage_private_runtime(
        client / "rd-vulkan_x86_64.dll", 0, executable=executable, qa_ui=ui, prefix="controls-navigation-")
    fontdir=mod / "client/translator/fonts"
    fontdir.mkdir(parents=True)
    for font in (client / "translator/fonts").iterdir():
        if font.is_file():
            os.link(font,fontdir / font.name)
    for name, value in [("r_customwidth", width), ("r_customheight", height),
                        ("net_port", 29700+width//64+100*int(mode.startswith("classic")))]:
        cmd[cmd.index(name) + 1] = value
    for cfg in [home / "openjk.cfg", home.parent / "base/openjk.cfg"]:
        with cfg.open("a") as file:
            file.write(f'\nseta r_customwidth "{width}"\nseta r_customheight "{height}"\n')
    shared = ["set developer 1", "set con_notifytime 0", "set fixedtime 16", "set st_menuTheme 1",
              "exec mpdefault.cfg", "bind F8 +scores", "unbind F7", "set m_pitch 0.022",
              "set st_controllerHorizontal 5", "set st_controllerMenuLayout 0", "wait 64"]
    if mode.startswith("classic"):
        route=classic()
    elif mode=="edits":
        route=edit_cases()
    else:
        route=baseline() if mode=="before" else candidate(size!="1280x720")
    steps = shared + route
    steps += ["echo ST_CONTROLS_NAVIGATION_DONE", "st_menuTheme", "wait 3", "quit"]
    (home / "controls-route.cfg").write_text("\n".join(steps) + "\n")
    result = run_private(cmd + ["+exec", "controls-route.cfg"], mod.parent, env, 120)
    log = (home / "qconsole.log").read_text(errors="replace")
    assert result == 0 and "ST_CONTROLS_NAVIGATION_DONE" in log, run_dir
    assert "Unknown command \"st_emoteinputqa" not in log, run_dir
    path = ROOT / "dist/verification/controls-navigation-1.21" / f"{mode}-{size}"
    path.mkdir(parents=True, exist_ok=True)
    screenshots = sorted((mod / "screenshots").glob("*.png"))
    assert len(screenshots) == sum(line.startswith("screenshot_png ") for line in steps), run_dir
    for file in screenshots:
        shutil.copy2(file, path / file.name)
    for name in ("controls-route.cfg","qconsole.log"):
        shutil.copy2(home / name, path / name)
    actual_ui=hashlib.sha256((mod / "uix86_64.dll").read_bytes()).hexdigest()
    assert actual_ui==hashlib.sha256((mod / "client/SaberTrialsUI.x86_64.dll").read_bytes()).hexdigest()
    report = dict(runtime=str(run_dir), executable=hashlib.sha256((mod / "client/SaberTrials.x86_64.exe").read_bytes()).hexdigest(),
                  ui=actual_ui, resolution=size,
                  screenshots=[file.name for file in screenshots])
    if mode == "edits" or (mode == "after" and size == "1280x720"):
        def value(tag):
            return re.sub(r"\^[0-9]", "", log.split("START_" + tag)[-1].split("END_" + tag)[0]).strip()
        tags=(["typed_applied","invalid_cancelled","draft_staged"] if mode=="edits" else
              ["invert_staged","invert_cancelled","controller_applied","saved_binding","retained_binding"])
        report["values"] = {tag:value(tag) for tag in tags}
    (path / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(path, flush=True)
    if mode=="edits":
        values=report["values"]
        assert all('"5"' in values[tag] and '"50"' not in values[tag] for tag in ("typed_applied","invalid_cancelled")),values
        assert '"+scores"' in values["draft_staged"],values
    elif "values" in report:
        values=report["values"]
        assert all('0.022' in values[tag] and '-0.022' not in values[tag] for tag in ("invert_staged","invert_cancelled")), values
        assert '"5.25"' in values["controller_applied"], values
        assert '"+feint"' in values["saved_binding"] and '"+scores"' in values["retained_binding"], values
    # Keep the compact evidence and private profile. Release only this run's known staging copies.
    assert run_dir.resolve().parent == (ROOT / "dist/vk-world").resolve() and run_dir.name.startswith("controls-navigation-")
    for file in screenshots + [mod / name for name in ("uix86_64.dll","cgamex86_64.dll","jampgamex86_64.dll")] + [
            mod / "client" / name for name in ("SDL2.dll","OpenAL32.dll","SaberTrials.x86_64.exe",
                                               "SaberTrialsUI.x86_64.dll","rd-vulkan_x86_64.dll")]:
        assert run_dir.resolve() in file.resolve().parents
        file.unlink()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("before", "after", "classic-before", "classic-after","edits"))
    parser.add_argument("--size", default="1280x720")
    parser.add_argument("--ui", type=Path, default=ROOT / "client/SaberTrialsUI.x86_64.dll")
    parser.add_argument("--exe", type=Path, default=ROOT / "client/SaberTrials.x86_64.exe")
    args = parser.parse_args()
    run(args.mode, args.size, args.ui.resolve(), args.exe.resolve())
