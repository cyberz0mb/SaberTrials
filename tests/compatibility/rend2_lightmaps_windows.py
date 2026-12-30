"""Capture a fixed stock-map view on a private, never-activated Windows desktop."""
import argparse
import hashlib
from pathlib import Path
import json
import os
import re
import shutil
import struct
import sys
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private

DLL = "rd-rend2_x86_64.dll"
VIEWS = {"ffa3": "-1208 -912 196 0", "ffa5": "0 448 -948 90", "ffa2": "-3680 2528 524 0"}


def frame(path, bounds=(1 / 8, 1 / 6, 7 / 8, 5 / 6)):
    data = path.read_bytes()
    width, height, depth = struct.unpack_from("<HHB", data, 12)
    assert data[2] == 2 and depth == 24, path
    pixels = data[18 + data[0]:]
    assert len(pixels) == width * height * 3
    # Measure the world geometry inside the frame, excluding the HUD edges.
    colors = []
    left, top, right, bottom = bounds
    for y in range(int(height * top), int(height * bottom), 2):
        for x in range(int(width * left), int(width * right), 2):
            offset = (y * width + x) * 3
            b, g, r = pixels[offset:offset + 3]
            colors.append((54 * r + 183 * g + 19 * b) >> 8)
    return colors


def teleport_commands(data):
    from teleport_frames import make_fixture

    position = make_fixture(data / "base", data / "SaberTrials")
    outside = "setviewpos -1208 -912 200 0"
    commands = ["set g_gametype 0", "set g_spawnInvulnerability 0", "devmap mp/ffa3", "wait 90",
                "team free", "wait 20", "forcechanged", "devmap mp/st_qa_teleport", "wait 100",
                "team free", "wait 30", outside, "wait 220", "screenshot_tga outside-before",
                "wait 12", "setviewpos " + position, "wait 60"]
    for index in range(16):
        commands.extend([f"screenshot_tga teleport-{index}", "wait 4"])
    commands.extend([outside, "wait 220", "screenshot_tga outside-after", "wait 30"])
    return commands


def check_teleport(data, log):
    from world_frames import summarize

    assert "Couldn't find teleporter destination" in log
    screenshots = data / "SaberTrials/screenshots"
    before = summarize(screenshots / "outside-before.tga")
    after = summarize(screenshots / "outside-after.tga")
    frames = [summarize(screenshots / f"teleport-{index}.tga") for index in range(16)]
    assert max(before["most_common_luma_fraction"], after["most_common_luma_fraction"]) < .5
    levels = [f["mean_luma"] for f in frames]
    assert all(f["most_common_luma_fraction"] > .97 for f in frames), frames
    assert max(levels) - min(levels) < 1 and max(levels) < 95, levels
    return {"before": before, "after": after, "transition": frames}


def run(args):
    run_dir = Path(args.output).resolve()
    run_dir.mkdir(parents=True, exist_ok=False)
    binary = run_dir / "bin"
    home = run_dir / "home"
    mod = home / "SaberTrials"
    mod.mkdir(parents=True)
    binary.mkdir()
    data = run_dir / "data"
    # The client saves screenshots under fs_basepath, so give it isolated game directories.
    for name in ("base", "SaberTrials"):
        game = data / name
        game.mkdir(parents=True)
        for package in (ROOT.parent / name).glob("*.pk3"):
            os.link(package, game / package.name)
    for name in ("uix86_64.dll", "cgamex86_64.dll", "jampgamex86_64.dll"):
        source = args.cgame if name == "cgamex86_64.dll" and args.cgame else ROOT / name
        os.link(source, data / "SaberTrials" / name)
    if args.fixture:
        with ZipFile(data / "base/assets0.pk3") as stock, ZipFile(mod / "hdr-test.pk3", "w") as fixture:
            for map_name in args.maps:
                bsp = stock.read(f"maps/mp/{map_name}.bsp")
                offset, size = struct.unpack_from("<ii", bsp, 8 + 14 * 8)
                assert offset > 0 and size % (128 * 128 * 3) == 0
                pages = size // (128 * 128 * 3)
                for i in range(pages):
                    # A non-square RGBE page exercises row indexing in both axes.
                    pixels = b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n" + bytes(
                        (90, 100, 120, 128, 110, 130, 140, 129)) * 4
                    if args.fixture == "invalid" and i == pages - 1:
                        pixels = b"unreadable HDR data"
                    fixture.writestr(f"maps/mp/{map_name}/lm_{i:04}.hdr", pixels)
    for file in ("SaberTrials.x86_64.exe", "SDL2.dll", "OpenAL32.dll", "SaberTrialsUI.x86_64.dll"):
        shutil.copyfile(ROOT / "dist/graphics-preview" / file, binary / file)
    shutil.copyfile(args.renderer, binary / DLL)
    settings = dict(cl_renderer="rd-rend2", com_unpackLibraries=0, logfile=2, developer=0,
                    net_ip="127.0.0.1", net_port=29769,
                    sv_pure=0, sv_master1="", sv_lanForceRate=1, s_initsound=0, com_introplayed=1,
                    r_fullscreen=0, r_mode=-1, r_customwidth=640, r_customheight=480, r_ignorehwgamma=1,
                    r_swapInterval=0, com_maxfps=85, com_maxfpsUnfocused=85, com_maxfpsMinimized=85,
                    r_hdr=1, r_floatLightmap=args.float_lightmap, r_vertexLight=args.vertex_light,
                    r_autoExposure=1, r_toneMap=1, r_stWeather=1, cg_draw2D=0, cg_drawGun=0,
                    con_notifytime=0, st_translate=0, st_discordPresence=0, g_warmup=0,
                    bot_minplayers=0)
    for option in args.setting:
        key, value = option.split("=", 1)
        settings[key] = value
    lines = teleport_commands(data) if args.teleport else ["set g_gametype 0"]
    map_names = [] if args.teleport else args.maps
    passes = ["initial", "restart"] if args.restart else ["initial"]
    for map_name in map_names:
        lines.extend([f"devmap mp/{map_name}", "wait 100", "team free", "wait 35",
                      f"setviewpos {VIEWS[map_name]}", "wait 80"])
        for phase in passes:
            if phase == "restart":
                lines.extend(["vid_restart", "wait 130"])
            lines.extend([f"setviewpos {VIEWS[map_name]}", "wait 80"])
            for i in range(12):
                lines.extend([f"screenshot_tga st-hdr-{map_name}-{phase}-{i:02}", "wait 3"])
            lines.append("wait 12")
        if map_name == "ffa5" and not args.fixture:
            # The metal on this pad and the animated green guides are separate material passes.
            lines.extend(["noclip", "setviewpos 0 0 640 90", "wait 220", "cl_pitchspeed 140",
                          "+lookdown", "wait 120", "-lookdown", "wait 15",
                          "screenshot_tga taspir-landing-pad", "wait 8", "noclip"])
    lines.extend(["st_activeRenderer", "echo ST_REND2_LIGHTMAP_TEST_FINISHED", "wait 3", "quit"])
    (mod / "lightmaps.cfg").write_text("\n".join(lines) + "\n", encoding="ascii")
    (mod / "openjk.cfg").write_text("\n".join(f'seta {k} "{v}"' for k, v in settings.items()) + "\n")
    command = [str(binary / "SaberTrials.x86_64.exe"), "+set", "fs_basepath", str(data),
               "+set", "fs_homepath", str(home), "+set", "fs_game", "SaberTrials"]
    command.extend(["+exec", "lightmaps.cfg"])
    code = run_private(command, binary, {"LOCALAPPDATA": str(run_dir / "local"), "SDL_AUDIODRIVER": "dummy"}, 240)
    assert code == 0, f"Private renderer test exited {code}"
    log = (mod / "qconsole.log").read_text(errors="replace")
    assert "ST_REND2_LIGHTMAP_TEST_FINISHED" in log and "GL_RENDERER:" in log, run_dir
    assert str(binary).lower() in log.lower() and "rd-rend2" in log, run_dir
    report = {"gpu": re.search(r"GL_RENDERER: (.*)", log).group(1),
              "renderer_sha256": hashlib.sha256((binary / DLL).read_bytes()).hexdigest(), "captures": {},
              "cgame_sha256": hashlib.sha256((data / "SaberTrials/cgamex86_64.dll").read_bytes()).hexdigest(),
              "shadow_sampler_warnings": log.count("by a shader that samples it with a shadow sampler"),
              "gl_errors": log.count("[Error]")}
    if not args.baseline:
        assert report["shadow_sampler_warnings"] == 0 and report["gl_errors"] == 0, report
    if args.teleport:
        report["captures"] = check_teleport(data, log)
        (run_dir / "report.json").write_text(json.dumps(report, indent=2))
        print(json.dumps(report), flush=True)
        return
    screenshots = list((data / "SaberTrials/screenshots").glob("st-hdr-*.tga"))
    assert len(screenshots) == len(args.maps) * len(passes) * 12, (len(screenshots), run_dir)
    if "ffa5" in map_names and not args.fixture:
        samples = frame(data / "SaberTrials/screenshots/taspir-landing-pad.tga", (3 / 8, 3 / 8, 5 / 8, 5 / 8))
        dark_fraction = sum(value < 5 for value in samples) / len(samples)
        report["landing_pad_dark_fraction"] = round(dark_fraction, 4)
        if not args.baseline:
            assert dark_fraction < .10 and len(set(samples)) > 30, ("Taspir floor detail", dark_fraction)
    if not args.baseline:
        for map_name in args.maps:
            mode = ("authored HDR" if args.fixture == "complete" and args.float_lightmap and
                    settings.get("r_arb_half_float_pixel", "1") != "0" and
                    settings.get("r_ext_texture_float", "1") != "0" else "standard")
            assert log.count(f"Rend2 lightmaps for maps/mp/{map_name}.bsp: {mode}") >= len(passes), map_name
        if args.fixture == "invalid" and args.float_lightmap:
            assert "unavailable, using standard map lighting" in log
    for map_name in args.maps:
        for phase in passes:
            prefix = f"st-hdr-{map_name}-{phase}-"
            frames = [frame(p) for p in sorted(screenshots) if p.stem.startswith(prefix)]
            means = [round(sum(f) / len(f), 2) for f in frames]
            changes = [sum(abs(v - w) > 80 for v, w in zip(a, b)) / len(a) for a, b in zip(frames, frames[1:])]
            report["captures"][map_name + "/" + phase] = {
                "frames": len(frames), "mean_luminance": means, "max_large_pixel_change": round(max(changes), 5),
                "min_luminance_levels": min(len(set(f)) for f in frames)}
            if not args.baseline:
                assert max(changes) < 0.20 and min(len(set(f)) for f in frames) > 30, (map_name, phase, means, changes)
    (run_dir / "report.json").write_text(json.dumps(report, indent=2))
    print(json.dumps(report), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--renderer", type=Path, required=True)
    parser.add_argument("--cgame", type=Path, help="Client game module to verify before installation")
    parser.add_argument("--output", required=True)
    parser.add_argument("--maps", nargs="+", choices=VIEWS, default=list(VIEWS))
    parser.add_argument("--restart", action="store_true")
    parser.add_argument("--teleport", action="store_true", help="Hold a private predicted teleport for 16 captures")
    parser.add_argument("--fixture", choices=("complete", "invalid"))
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--float-lightmap", type=int, choices=(0, 1), default=1)
    parser.add_argument("--vertex-light", type=int, choices=(0, 1), default=0)
    parser.add_argument("--setting", action="append", default=[])
    run(parser.parse_args())
