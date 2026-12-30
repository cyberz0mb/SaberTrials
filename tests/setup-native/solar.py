"""Exercise the optional Solar selector, display recovery, and character settings in the native UI."""
import argparse
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private
from world_frames import stage_private_runtime


def run(engine, ui, solar):
    path, mod, home, game, env = stage_private_runtime(
        ROOT / "client/rd-vulkan_x86_64.dll", 1, "off", executable=engine,
        qa_ui=ui, prefix="solar-setup-", samples=0)
    game[game.index("net_port")+1] = 0
    if solar:
        shutil.copyfile(solar, mod / "client/rd-solar_x86_64.dll")
    for name in ("rd-vanilla_x86_64.dll", "rd-rend2_x86_64.dll"):
        shutil.copyfile(ROOT / "client" / name, mod / "client" / name)
    for size, value in (("r_customwidth", 1280), ("r_customheight", 720)):
        game[game.index(size)+1] = value
    for cfg in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with cfg.open("a") as stream:
            stream.write('\nseta r_customwidth 1280\nseta r_customheight 720\nseta st_menuTheme 1\n')
    begin = ["wait 75", "ui_openmenu setup_menu", "wait 15"]
    script = begin + [f"st_setupqa asserthit 4103 {int(bool(solar))}", "st_setupqa asserthit 4100 1"]
    if solar:
        script += ["st_setupqa click 4103", "wait 6", "st_setupqa assertdirty 1",
                   "st_setupqa assertvar st_activeRenderer rd-vulkan", "st_setupqa click 2901",
                   "wait 6", "st_setupqa assertdirty 0", "st_setupqa click 4103", "wait 6",
                   "st_setupqa click 2902", "st_setupqa continue kept.cfg"]
        kept = begin + ["st_setupqa assertvar st_activeRenderer rd-solar", "st_setupqa click 3201", "wait 8",
                        "st_setupqa assertvar cl_renderer rd-solar", "st_setupqa click 4007", "wait 8",
                        "st_setupqa asserthit 4110 1", "st_setupqa asserthit 4111 1",
                        "screenshot_tga solar-character-settings", "wait 5",
                        "st_setupqa click 4002", "wait 8", "screenshot_tga solar-shadow-settings", "wait 5",
                        "st_setupqa click 4100", "wait 8", "st_setupqa click 2902", "st_setupqa continue back.cfg"]
        (home / "kept.cfg").write_text("\n".join(kept)+"\n")
        back = begin + ["st_setupqa assertvar st_activeRenderer rd-vulkan", "st_setupqa click 3201",
                        "wait 8", "st_setupqa assertvar cl_renderer rd-vulkan", "echo SOLAR_SETUP_PASS", "quit"]
        (home / "back.cfg").write_text("\n".join(back)+"\n")
    else:
        script += ["screenshot_tga existing-renderers", "wait 5", "echo SOLAR_SETUP_PASS", "quit"]
    (home / "selector.cfg").write_text("\n".join(script)+"\n")
    code = run_private(game+["+exec","selector.cfg"], mod.parent, env, timeout=185)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    if code or "SOLAR_SETUP_PASS" not in log or "ST_SETUP_FAIL" in log or 'Unknown command "st_setupqa' in log:
        raise RuntimeError(f"Solar menu test failed. See {home / 'qconsole.log'}")
    print(f"PASS. Screenshots in {mod / 'screenshots'}")


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine",type=Path,required=True)
    parser.add_argument("--ui",type=Path,required=True,help="UI built with ST_CONTROLS_QA")
    parser.add_argument("--solar",type=Path)
    args=parser.parse_args()
    run(args.engine,args.ui,args.solar)
