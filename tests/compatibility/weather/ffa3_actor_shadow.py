"""Capture the legacy ground pass alongside the real sun and lamp shadows on mp/ffa3."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private
from world_frames import stage_private_runtime


def capture(renderer, output, model):
    backend = renderer.name.split("_")[0]
    run, mod, home, command, env = stage_private_runtime(
        renderer, 0, executable=ROOT / "client/SaberTrials.x86_64.exe",
        qa_ui=ROOT / "uix86_64.dll", samples=0, prefix="ffa3-shadow-")
    if backend != "rd-vulkan":
        shutil.copy2(renderer, mod / "client" / renderer.name)
        command[command.index("rd-vulkan")] = backend
    command[command.index("net_port") + 1] = 0
    settings = dict(cl_renderer=backend, st_lightingMode=0, st_weatherSource=2, st_weatherType=0,
                    r_stSunMode=1, r_stSunHour=11.38, r_stShadowStrength=55, r_stActorSunShadows=1,
                    r_stShadowSoftness=75, r_stAmbientFill=.025, r_stDust=0, r_stFogDensity=0,
                    r_vertexLight=0, r_depthPrepass=1, r_sunlightMode=1, r_sunShadows=1, r_shadowFilter=2,
                    r_dynamicLight=1, r_stLampLights=1, r_stLampShadows=1, r_stModelPixelLight=1,
                    r_stLampReach=4, cg_draw2D=0, cg_drawCrosshair=0, cg_drawGun=0, cg_thirdPerson=1,
                    cg_thirdPersonRange=135, cg_thirdPersonVertOffset=12, cg_thirdPersonCameraDamp=1,
                    cg_thirdPersonTargetDamp=1, g_gametype=0, g_warmup=0, g_spawnInvulnerability=0,
                    cg_shadows=3, model=model, team_model=model, r_autoExposure=0, r_forceAutoExposure=0,
                    in_mouse=0, logfile=2, con_notifytime=0, s_initsound=0, st_discord=0)
    for path in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with path.open("a") as cfg:
            cfg.writelines(f'seta {k} "{v}"\n' for k, v in settings.items())
    commands = ["set fixedtime 16", "devmap mp/ffa3", "wait 90", "team free", "wait 30", "forcechanged",
                "devmap mp/ffa3", "wait 120", "team free", "wait 70", "st_activeRenderer",
                "setviewpos 728 1424 -32 225", "wait 220", "cl_pitchspeed 70", "+lookdown", "wait 13",
                "-lookdown", "wait 20", "set fixedtime 0", "set timescale .01"]
    names = []
    def frame(label):
        names.append(label)
        commands.extend(["wait 10", f"screenshot_tga {label}", "wait 12"])
    for mode in (0, 1, 3):
        commands.append(f"cg_shadows {mode}")
        frame(f"courtyard-ground-{mode}")
    commands += ["cg_shadows 0", "r_stActorSunShadows 0"]
    frame("courtyard-no-sun-caster")
    commands += ["r_stActorSunShadows 1", "cg_shadows 3"]
    commands += ["set timescale 1", "set fixedtime 16", "team spectator", "cg_thirdPerson 0", "wait 40",
                 "setviewpos 2352 160 176 178", "wait 170", "set fixedtime 0", "set timescale .01"]
    for enabled in (0, 1):
        commands.append(f"r_stLampLights {enabled}")
        frame(f"blue-lamp-{enabled}")
    commands += ["r_stSunMode 0"]
    for softness in (0, 100, 0):
        commands.append(f"r_stShadowSoftness {softness}")
        frame("blue-lamp-soft-" + str(softness) + ("-repeat" if "blue-lamp-soft-0" in names and not softness else ""))
    commands += ["r_stShadowSoftness 75", "r_stSunMode 1"]
    commands += ["set timescale 1", "set fixedtime 16", "forceteam 0 free", "cg_thirdPerson 1",
                 "cg_thirdPersonRange 82", "cg_thirdPersonAngle 22", "wait 100"]
    for label, x in (("near", 2676), ("far", 2580)):
        commands += [f"setviewpos {x} -210 223 85", "wait 160", "set fixedtime 0", "set timescale .01"]
        for enabled in (0, 1):
            commands.append(f"r_stLampLights {enabled}")
            frame(f"actor-lamp-{label}-{enabled}")
        commands += ["set timescale 1", "set fixedtime 16"]
    commands += ["r_stSunMode 0", "setviewpos -166 1117 248 28", "wait 175",
                 "set fixedtime 0", "set timescale .01"]
    for label, softness in (("sharp", 0), ("soft", 100), ("repeat", 0)):
        commands.append(f"r_stShadowSoftness {softness}")
        frame("cast-on-wall-" + label)
    commands += ["r_stSunMode 1", "r_stShadowSoftness 75", "set fixedtime 16", "set timescale 1",
                 "setviewpos 2580 -210 223 85", "wait 180"]
    commands += ["viewpos", "model", "set timescale 1", "set fixedtime 0", "wait 45"]
    for softness in (0, 75):
        commands += [f"r_stShadowSoftness {softness}", "wait 40", f"echo ST_FFA3_PERF_{softness}",
                     "st_profileFrames 180"]
        if backend == "rd-vulkan":
            commands.append("r_vkProfileFrames 180")
        commands += ["wait 350"]
    commands += ["wait 120", "echo ST_FFA3_LIGHT_CAPTURED", "wait 15", "quit"]
    (home / "ffa3-light.cfg").write_text("\n".join(commands) + "\n")
    code = run_private(command + ["+exec", "ffa3-light.cfg"], mod.parent, env, 250)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    assert not code and "ST_FFA3_LIGHT_CAPTURED" in log and re.search(
        r'st_activeRenderer[^\n]*"' + backend + '"', log, re.I), (code, run, log[-1000:])
    assert "Validation Error:" not in log and "Saved graphics settings retained" not in log
    output.mkdir(parents=True, exist_ok=True)
    for label in names:
        with Image.open(mod / "screenshots" / (label + ".tga")) as image:
            image.save(output / (label + ".png"))
    timings = {}
    for match in re.finditer(r"ST_FFA3_PERF_(0|75)\s*\n(.*?)(?=ST_FFA3_PERF_|\Z)", log, re.S):
        rows = re.findall(r"(ST_FRAME_PROFILE|ST_VULKAN_GPU) frames=180 ([^\r\n]+)", match[2])
        timings[match[1]] = {name: dict((k, float(v)) for k, v in re.findall(r"(\w+)=([\d.]+)", row))
                             for name, row in rows}
    (output / "capture.json").write_text(json.dumps(dict(
        run=str(run), renderer=backend, model=model, sha256=hashlib.sha256(renderer.read_bytes()).hexdigest(),
        frames=names, softness_frame_times=timings), indent=2) + "\n")


def compare(before, after):
    import numpy as np

    def pixels(directory, name):
        with Image.open(directory / (name + ".png")) as image:
            return np.asarray(image.convert("RGB"), dtype=float)

    def projection_loss(directory):
        # The strip follows the feet and nearby sand, below the torso and blade.
        delta = pixels(directory, "courtyard-ground-0") - pixels(directory, "courtyard-ground-3")
        luminance = delta[398:] @ [.2126, .7152, .0722]
        return int((luminance > 50).sum()), round(float(luminance.max()), 2)

    floor = projection_loss(before), projection_loss(after)
    caster = pixels(after, "courtyard-no-sun-caster") - pixels(after, "courtyard-ground-0")
    caster_pixels = int(((caster[398:] @ [.2126, .7152, .0722]) > 2).sum())
    rgb = {}
    for name, (left, top, right, bottom) in (
        ("blue-lamp", (325, 215, 520, 267)),
        ("actor-lamp-near", (320, 306, 342, 329)),
        ("actor-lamp-far", (314, 317, 336, 342)),
    ):
        delta = pixels(after, name + "-1") - pixels(after, name + "-0")
        rgb[name] = delta[top:bottom, left:right].mean(axis=(0, 1)).round(2).tolist()
    # Compare only stationary receiver pixels whose two sharp captures are
    # identical. A drifting dust mote or an animated blade cannot qualify.
    sharp, soft, again = (pixels(after, "blue-lamp-soft-" + value) for value in ("0", "100", "0-repeat"))
    stationary = (sharp == again).all(axis=2)
    difference = abs(sharp - soft).max(axis=2)
    report = dict(legacy_floor_loss_over_50=[n for n, _ in floor],
                  peak_legacy_floor_loss=[p for _, p in floor], real_caster_pixels=caster_pixels,
                  wall_and_model_added_rgb=rgb, stationary_fixture_pixels=int(stationary.sum()),
                  lamp_softness_pixels_over_2=int((difference[stationary] > 2).sum()),
                  lamp_softness_changed_pixels=int((difference[stationary] > 0).sum()))
    (after / "lighting-comparison.json").write_text(json.dumps(report, indent=2) + "\n")
    assert floor[1][0] <= 2 and caster_pixels > 20, report
    assert rgb["blue-lamp"][2] > 2 * max(rgb["blue-lamp"][:2]), report
    # The blood-chains model keeps its animated blade here. Use the fixed,
    # saber-holstered shoulder in map_fixture_lighting.py for distance falloff.
    assert max(rgb["actor-lamp-near"]) > 2, report

    # Preserve native pixel values for review. Both panels use the same crop.
    font = ImageFont.truetype("segoeui.ttf", 20)
    panels = Image.new("RGB", (920, 336), (17, 25, 31))
    draw = ImageDraw.Draw(panels)
    for i, (directory, label) in enumerate(((before, "Previous build"), (after, "Benchmark build"))):
        with Image.open(directory / "courtyard-ground-3.png") as image:
            panel = image.crop((238, 329, 468, 473)).resize((460, 288), Image.Resampling.LANCZOS)
        panels.paste(panel, (460*i, 44))
        draw.text((460*i+15, 8), label, font=font, fill=(242, 245, 247))
    panels.save(after / "courtyard-shadow.jpg", quality=95)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--model", default="ichigo_blood_chains/default")
    parser.add_argument("--compare", type=Path, metavar="BEFORE", help="Compare existing capture folders")
    args = parser.parse_args()
    if args.compare:
        print(json.dumps(compare(args.compare, args.output), indent=2))
    else:
        capture(args.renderer.resolve(), args.output.resolve(), args.model)
