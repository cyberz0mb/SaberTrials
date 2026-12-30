"""Join a local retail server with the Solar renderer and the shipping client modules."""
import argparse
import os
from pathlib import Path
import re
import shutil
import socket

from player_status import ROOT, start_retail_server
from world_frames import run_private, stage_private_runtime


def check(payload, game, server_module):
    binaries = payload / "client"
    run, mod, home, command, environment = stage_private_runtime(
        ROOT / "client/rd-vulkan_x86_64.dll", 1, "off",
        executable=binaries / "SaberTrials.x86_64.exe", qa_ui=payload / "uix86_64.dll",
        prefix=f"solar-retail-{game}-", samples=0)
    local = mod / "client"
    shutil.copyfile(binaries / "rd-solar_x86_64.dll", local / "rd-solar_x86_64.dll")
    for folder in ("stock", "ja-compat"):
        (local / folder).mkdir()
        shutil.copyfile(binaries / folder / "cgamex86_64.dll", local / folder / "cgamex86_64.dll")
    shutil.copyfile(ROOT / "client/stock/uix86_64.dll", local / "stock/uix86_64.dll")
    if game == "japlus":
        assets = mod.parent / game
        assets.mkdir()
        for package in (ROOT.parent / game).glob("*.pk3"):
            os.link(package, assets / package.name)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    for key, value in (("net_port", 0), ("fs_game", game), ("cl_renderer", "rd-solar")):
        command[command.index(key) + 1] = value
    profile = home.parent / game
    profile.mkdir(exist_ok=True)
    prefs = (home / "openjk.cfg").read_text().replace('"rd-vulkan"', '"rd-solar"')
    (profile / "openjk.cfg").write_text(prefs)
    commands = ["set developer 1", "set cg_draw2d 1", "set name SolarTester",
                "set st_menuTheme 1", "set st_personalHud 1", "set st_hudStyle 1", "set cl_allowDownload 0",
                f"connect 127.0.0.1:{port}", "wait 240", "st_emoteuiqa resume",
                "cmd team free", "wait 120", "cmd forcechanged", "wait 120",
                "st_emoteuiqa resume", "wait 900", "cmd team free", "wait 90",
                "cmd forcechanged", "wait 120", "st_emoteuiqa resume", "wait 90",
                "+scores", "cmd score", "wait 170",
                f"screenshot_tga solar-{game}-scores", "wait 20", "-scores",
                "st_activeRenderer", "viewpos", "echo SOLAR_RETAIL_FINISHED", "quit"]
    (profile / "solar-retail.cfg").write_text("\n".join(commands) + "\n")
    server = start_retail_server(run, game, port, server_module)
    try:
        code = run_private(command + ["+set", "st_personalHud", "1", "+exec", "solar-retail.cfg"],
                           mod.parent, environment, 180)
    finally:
        server.terminate()
        server.wait(timeout=15)
    log = re.sub(r"\^[0-9]", "", (profile / "qconsole.log").read_text(errors="replace"))
    for phrase in ("serverCommand:", "SolarTester", 'st_activeRenderer = "rd-solar"',
                   "maps/mp/ffa3.bsp", "SOLAR_RETAIL_FINISHED"):
        if phrase.lower() not in log.lower():
            raise RuntimeError(f"Missing {phrase!r} in {run}")
    if code or not (mod.parent / game / "screenshots" / f"solar-{game}-scores.tga").is_file():
        raise RuntimeError(f"Could not capture the scoreboard in {run}")
    print(f"PASS Solar on retail {game}: {run}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--payload", type=Path, required=True)
    parser.add_argument("--game", choices=("base", "japlus"), required=True)
    parser.add_argument("--server-module", type=Path)
    args = parser.parse_args()
    if args.game == "japlus" and not args.server_module:
        parser.error("Provide the JA+ server module to run its retail server.")
    check(args.payload, args.game, args.server_module)
