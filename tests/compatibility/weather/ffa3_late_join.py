"""Join a dedicated Tatooine server for the first time after its blizzard ends."""
import argparse
from contextlib import contextmanager, nullcontext
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time

from PIL import Image, ImageChops, ImageStat
from daylight import ROOT, run_private, stage_private_runtime
from peer_runtime import game_command, native_click, port, replace


def wait_for(log, text, process, seconds=60):
    until = time.monotonic() + seconds
    while time.monotonic() < until and process.poll() is None:
        if log.exists() and text in log.read_text(errors="replace"):
            return
        time.sleep(.2)
    raise RuntimeError(f"Missing {text!r} in {log}")


@contextmanager
def private_host(args, run, mod, settings):
    host = run / "host/SaberTrials"
    host.mkdir(parents=True)
    server = mod / "client/openjkded.x86_64.exe"
    shutil.copyfile(args.server, server)
    address = port()
    hostvars = dict(settings, fs_homepath=host.parent, dedicated=1, net_port=address)
    replace(host / "after-snow.cfg", [])
    replace(host / "next.cfg", ["vstr testNext", "wait 5", "execq next.cfg"])
    replace(host / "host.cfg", [*(f'set sv_master{i} ""' for i in range(1, 6)), "set bot_minplayers 0",
        "set sv_stWeatherSync 1", "set sv_stWeatherType 7", "set sv_stWeatherIntensity 100",
        "set sv_stSnowBuildRate 100", "set sv_stSnowMaxDepth 100", "set sv_stSnowMelting 0",
        "set sv_stWeatherTransition 0", "devmap mp/ffa3", "echo BENCH_HOST_READY",
        'set testNext "execq after-snow.cfg"', "execq next.cfg"])
    child = subprocess.Popen(game_command(server, hostvars, "host.cfg"), cwd=mod.parent,
        creationflags=subprocess.CREATE_NO_WINDOW, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        env={**os.environ, "LOCALAPPDATA": str(run / "host-local")})
    try:
        wait_for(host / "qconsole.log", "BENCH_HOST_READY", child)
        time.sleep(27)
        replace(host / "after-snow.cfg", ['set testNext ""', "sv_stWeatherType 0", "wait 12",
                "stwx", "stwxfilm", "echo BENCH_CLEAR"])
        wait_for(host / "qconsole.log", "BENCH_CLEAR", child)
        yield address
    finally:
        if child.poll() is None:
            child.terminate()
        child.wait(timeout=15)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("client", "server", "ui", "renderer", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--port", type=int, help="Join an already prepared private host through a local-only forwarded UDP port")
    args = parser.parse_args()
    if args.port is not None and not (1 <= args.port <= 65535):
        parser.error("Use a local UDP port between 1 and 65535")
    destination = args.output.resolve()
    destination.mkdir(parents=True, exist_ok=False)
    run, mod, home, _, env = stage_private_runtime(
        args.renderer, 0, executable=args.client, qa_ui=args.ui, output=destination, prefix="late-")
    game = mod.parent
    settings = dict(fs_game="SaberTrials", fs_basepath=game, fs_cdpath=ROOT.parent,
                    net_ip="127.0.0.1", sv_public=0, sv_pure=0, logfile=2, com_unpackLibraries=0)
    host = nullcontext(args.port) if args.port else private_host(args, run, mod, settings)
    with host as address:
        for config in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
            with config.open("a") as stream:
                stream.write('seta r_picmip "2"\nseta r_stSunShadows "0"\nseta r_stWorldSunShadows "0"\n')
        cfg = ["set developer 1", "set con_notifytime 0", "set st_weatherSource 3", "set r_stSnowAccumulation 1",
               "set r_stSurfaceQuality 2", "set r_stFogDensity 0", "set r_stLens 0",
               "set cg_draw2D 0", "set cg_thirdPerson 0", "set cl_download 0",
               'set activeAction "exec joined.cfg"', f"connect 127.0.0.1:{address}"]
        replace(home / "connect.cfg", cfg)
        replace(home / "joined.cfg", ["wait 65", *native_click(116,455), "wait 15", *native_click(318,251),
            "wait 35","forcechanged", "wait 35",
            "team spectator", "wait 120", "cg_thirdPerson 0",
            "setviewpos 728 1424 -32 225", "wait 100", "cl_pitchspeed 65","+lookdown","wait 11","-lookdown","wait 15",
            "viewpos", "st_wxFeed", "st_wxGround","st_weatherSource","st_wxWind","st_wxDraftSettings","st_wxSharedFeed",
            # Screenshot readback happens on a later render frame. Changing a cvar
            # in the same command batch can put the following state in this file.
            "r_stSnowAccumulation 0", "wait 85", "screenshot_tga joined-off", "wait 40",
            "r_stSnowAccumulation 1", "wait 85", "screenshot_tga joined-on", "wait 40",
            "r_stSnowAccumulation 0", "wait 85", "screenshot_tga joined-repeat", "wait 40",
            "wait 30", "echo BENCH_JOIN_DONE", "quit"])
        clientvars = dict(settings, fs_homepath=home.parent, net_port=port(), cl_renderer="rd-vulkan",
                          com_maxfps=125, com_maxfpsUnfocused=125, com_maxfpsMinimized=125,
                          r_fullscreen=0, s_initsound=0, st_discord=0, cl_motd=0)
        rc = run_private(game_command(mod / "client/SaberTrials.x86_64.exe", clientvars, "connect.cfg"),
                         game, env, 240)
        raw = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
        wire = re.search(r'st_wxGround = "(1\.[0-9.]+)"', raw)
        assert rc == 0 and "BENCH_JOIN_DONE" in raw and wire, run
        _, _, timestamp, _, snow, _ = map(int, wire.group(1).split("."))
        assert snow > 500 and re.search(r'st_wxFeed = "1\.0\.7\.', raw), wire.group(1)
        images = []
        for name in ("joined-off", "joined-on", "joined-repeat"):
            matches = list(run.rglob(name + ".tga"))
            assert len(matches) == 1, matches
            with Image.open(matches[0]) as source:
                images.append(source.convert("RGB"))
                images[-1].save(destination / (name + ".png"))
        width, height = images[0].size
        ground = (width//10, 2*height//3, width-width//10, height-8)
        off, on, repeat = [image.crop(ground) for image in images]
        delta = [b-a for a,b in zip(ImageStat.Stat(off).mean, ImageStat.Stat(on).mean)]
        repeat_noise = ImageStat.Stat(ImageChops.difference(off, repeat)).mean
        assert sum(delta)/3 > 3 and sum(repeat_noise)/3 < 1, (delta, repeat_noise)
        report = dict(map="mp/ffa3", current_weather="Clear", previous_weather="Blizzard",
                      checkpoint_snow=snow/10000, checkpoint_time=timestamp,
                      ground_rgb_gain=delta, same_state_noise=repeat_noise)
        report["binaries"] = {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                              for path in (args.client, args.server, args.renderer)}
        (destination / "result.json").write_text(json.dumps(report, indent=2)+"\n")
        print(report)


if __name__ == "__main__":
    main()
