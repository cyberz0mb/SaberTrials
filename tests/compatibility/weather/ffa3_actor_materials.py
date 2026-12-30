"""Compare rain on the posed human and endoskeleton from the T-800 model pack."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image, ImageDraw

from daylight import ROOT, capture_scene


def verify_first_use(renderer, output):
    """Check the engine's shader inventory with a dry, snowy, then damp actor."""
    actions = ["fixedtime 50", "logfile 1", "devmap mp/ffa3", "wait 110", "team free", "wait 25",
               "forcechanged", "devmap mp/ffa3", "wait 110", "team free", "wait 80", "st_activeRenderer",
               "cg_thirdPerson 1", "setviewpos 728 1424 -32 225", "model t800_endo/default", "wait 110"]
    def inventory(label):
        actions.extend(["echo ST_MATERIAL_BEGIN_" + label, "shaderlist", "echo ST_MATERIAL_END_" + label])
    inventory("dry")
    actions.extend(["st_weatherType 7", "wait 125"])
    inventory("blizzard")
    # Keep snow simulation active while the wet appearance is disabled. The
    # model retains moisture from outdoor rain and is then moved into cover.
    actions.extend(["r_stCharacterWetness 0", "st_weatherType 4", "wait 190", "st_weatherType 0",
                    "setviewpos 2432 -744 -16 230", "wait 8"])
    inventory("disabled")
    actions.extend(["r_stCharacterWetness 1", "wait 18"])
    inventory("damp")
    actions.extend(["echo ST_SOLAR_CAPTURE_DONE", "quit"])
    run, _ = capture_scene(renderer.resolve(), 0, actions, settings=dict(developer=1,
        st_weatherSource=2, st_weatherType=0, st_weatherTransition=0, st_weatherIntensity=100,
        st_weatherCycle=0, st_effectPreset=7, r_stCharacterWetness=1, r_stCharacterSnow=1,
        r_stWetnessIntensity=100, st_surfaceDryRate=25, r_stWeatherDetail=0), samples=0,
        size=(960, 600), output=output, ui=ROOT / "uix86_64.dll", timeout=240)
    log = (run / "profile/SaberTrials/qconsole.log").read_text(errors="replace")
    assert r"\model\t800_endo/default" in log, "The endoskeleton was never selected"
    levels = {f"{material}{i:02d}" for material in ("cloth", "plate") for i in range(1, 17)}
    counts = {}
    for label in ("dry", "blizzard", "disabled", "damp"):
        section = log.split("ST_MATERIAL_BEGIN_" + label, 1)[1].split("ST_MATERIAL_END_" + label, 1)[0]
        assert "total shaders" in section, (label, run)
        found = set(re.findall(r"st/weather/actor/((?:cloth|plate)\d+)", section))
        assert found == (levels if label == "damp" else set()), (label, found, run)
        counts[label] = len(found)
    report = dict(renderer_sha256=sha256(renderer.read_bytes()).hexdigest(), registered=counts)
    (output / "first-wet-use.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


def commands():
    actions = [
        "fixedtime 50", "devmap mp/ffa3", "wait 110", "team free", "wait 25", "forcechanged",
        "devmap mp/ffa3", "wait 110", "team free", "wait 80", "st_activeRenderer", "cg_draw2D 0",
        "cg_thirdPerson 1", "cg_thirdPersonVertOffset 7", "cg_thirdPersonRange 110",
        "cg_thirdPersonAngle 135", "give all", "weapon 4", "wait 60",
    ]

    def capture(label):
        actions.extend(["timescale .005", "fixedtime 0"])
        for index, enabled in enumerate((1, 0, 1)):
            actions.extend([f"r_stCharacterWetness {enabled}", "wait 4",
                            f"screenshot_tga {label}-{index}", "wait 4"])
        actions.extend(["timescale 1", "fixedtime 50"])

    for material, model in (("cloth", "t800_human/default"), ("plate", "t800_endo/default")):
        actions.extend(["st_weatherType 0", "setviewpos 728 1424 -32 225", "model " + model,
                        "wait 120", "r_stWetnessIntensity 100", "r_stCharacterWetness 1",
                        "st_weatherType 4", "wait 160", "st_weatherType 0", "wait 12", "viewpos"])
        for strength in (35, 100):
            actions.append(f"r_stWetnessIntensity {strength}")
            capture(f"{material}{strength}")
        actions.extend(["setviewpos 2432 -744 -16 230", "st_weatherType 4", "wait 68"])
        capture(material + "inside")
        actions.append("wait 650")
        capture(material + "dry")
    return actions + ["wait 12", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def read_frame(frames, name, index):
    with Image.open(frames / f"{name}-{index}.tga") as image:
        assert image.size == (960, 600), image.size
        return image.convert("RGB")


def measure(frames):
    results = {}
    for material in ("cloth", "plate"):
        for phase in ("35", "100", "inside", "dry"):
            name = material + phase
            # The torso and legs lie in this fixed rectangle for both skins.
            # Ignore movement and any saber flicker between repeated wet frames.
            samples = [np.asarray(read_frame(frames, name, i).crop((420, 378, 538, 580)),
                                  dtype=np.float32) for i in range(3)]
            wet, dry, wet_again = samples
            stable = np.abs(wet - wet_again).mean(axis=2) <= 1
            assert stable.sum() >= 15000, (name, stable.sum())
            difference = ((wet + wet_again) * .5 - dry).mean(axis=2)[stable]
            results[name] = {
                "darkening": round(float(-np.quantile(difference, .01)), 3),
                "highlight": round(float(np.quantile(difference, .99)), 3),
                "mean_change": round(float(np.abs(difference).mean()), 3),
            }
    return results


def verify(result, previous):
    assert result["cloth35"]["darkening"] > 1, result
    assert result["cloth100"]["darkening"] > result["cloth35"]["darkening"] * 1.5, result
    assert result["plate35"]["highlight"] > 3, result
    assert result["plate100"]["highlight"] > result["plate35"]["highlight"] * 1.75, result
    for material in ("cloth", "plate"):
        wet = result[material + "100"]["mean_change"]
        inside = result[material + "inside"]["mean_change"]
        recovered = result[material + "dry"]["mean_change"]
        assert recovered < .15 and inside < wet * .65, (material, result)
    if previous:
        assert result["cloth100"]["darkening"] > previous["cloth100"]["darkening"] + .75, result
        assert result["plate100"]["highlight"] > previous["plate100"]["highlight"] + 5, result


def comparison(frames, target):
    board = Image.new("RGB", (690, 604), (23, 28, 33))
    draw = ImageDraw.Draw(board)
    for row, material in enumerate(("cloth", "plate")):
        for col, (phase, i, title) in enumerate((("100", 1, "Off"), ("35", 0, "35%"), ("100", 0, "100%"))):
            x, y = 230 * col, 302 * row
            draw.text((x + 8, y + 12), f"{material.capitalize()}   {title}", fill="white")
            crop = read_frame(frames, material + phase, i).crop((380, 330, 610, 600))
            board.paste(crop, (x, y + 30))
    board.save(target, quality=94)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--renderer", type=Path)
    source.add_argument("--frames", type=Path, help="Measure a previous private capture")
    parser.add_argument("--baseline-frames", type=Path, help="Same route on the earlier build")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--verify-first-use", action="store_true",
                        help="Check that material registration is deferred until a damp world model needs it")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.renderer and not (ROOT.parent / "base/t800_halloween.pk3").is_file():
        parser.error("The route requires t800_halloween.pk3 in GameData/base")
    if args.verify_first_use:
        if not args.renderer:
            parser.error("--verify-first-use requires --renderer")
        return verify_first_use(args.renderer, args.output)
    frames = args.frames
    report = {}
    if args.renderer:
        settings = dict(
            developer=1, st_weatherSource=2, st_weatherType=0, st_weatherTransition=0,
            st_weatherIntensity=100, st_weatherCycle=0, st_effectPreset=7, r_stWeatherDetail=0,
            r_stCharacterWetness=1, r_stCharacterSnow=0, r_stSurfaceWetness=0, r_stRunoff=0,
            r_stRainSplashes=0, r_stLens=0, r_stSnowAccumulation=0, r_autoExposure=0,
            r_forceAutoExposure=0, r_enhancedModels=0, r_stWetnessIntensity=100,
            st_surfaceDryRate=85, cg_draw2D=0, con_notifytime=0, cg_thirdPerson=1,
            g_spawnInvulnerability=0, cg_drawFPS=0,
        )
        run, frames = capture_scene(args.renderer.resolve(), 0, commands(), settings=settings,
                                    samples=0, size=(960, 600), output=args.output,
                                    ui=ROOT / "uix86_64.dll", timeout=280)
        report.update(run=str(run), renderer_sha256=sha256(args.renderer.read_bytes()).hexdigest())
    report["frames"] = str(frames)
    report["measurements"] = measure(frames)
    previous = measure(args.baseline_frames) if args.baseline_frames else None
    verify(report["measurements"], previous)
    report["baseline"] = previous
    comparison(frames, args.output / "actor-weather.jpg")
    (args.output / "actor-weather.json").write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
