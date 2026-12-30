"""Measure footprints from real player movement across Tatooine sand and snow."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

from daylight import ROOT, capture_scene


def commands():
    route = [
        "fixedtime 25", "devmap mp/ffa3", "wait 110", "team free", "wait 30", "forcechanged",
        "devmap mp/ffa3", "wait 110", "team free", "wait 50", "st_activeRenderer", "give all",
        "weaponclean 4", "wait 55", "cg_thirdPerson 0", "cg_drawGun 0", "cg_bobup 0",
        "cg_bobpitch 0", "cg_bobroll 0", "cg_runpitch 0", "cg_runroll 0", "cl_pitchspeed 100",
    ]
    # The western courtyard uses physical material SAND. The eastern patch
    # looks sandy but has material NONE and only receives a mark with snow.
    for name, location, setting in (
        ("sand", "-192 980 -32 225", "r_stSurfaceFootprints"),
        ("snow", "728 1424 -32 225", "r_stSnowFootprints"),
    ):
        if name == "snow":
            route += ["st_weatherType 6", "wait 800", "st_weatherType 0", "wait 25"]
        route += ["setviewpos " + location, "wait 130", "+lookdown", "wait 17", "-lookdown",
                  "wait 20", "viewpos", "+back", "wait 29", "-back", "wait 35", "viewpos",
                  "timescale .005", "fixedtime 0"]
        for pose, enabled in (("on", 1), ("off", 0), ("repeat", 1)):
            route += [f"{setting} {enabled}", "wait 8", f"screenshot_tga {name}-{pose}", "wait 8"]
        route += ["timescale 1", "fixedtime 25"]
    return route + ["echo ST_SOLAR_CAPTURE_DONE", "quit"]


def measure(frames):
    result = {}
    for surface in ("sand", "snow"):
        samples = []
        for state in ("on", "off", "repeat"):
            with Image.open(frames / f"{surface}-{state}.tga") as image:
                assert image.size == (960, 600), image.size
                samples.append(np.asarray(image.convert("RGB"), dtype=np.float32))
        on, off, repeat = samples
        noise = np.abs(on - repeat).max(axis=2)
        added = np.abs((on + repeat) * .5 - off).max(axis=2)
        mask = (added > 8) & (noise < 2)
        # A footprint in this fixed camera is on the floor in front of the
        # player's feet. Screen overlays and unrelated scenery do not count.
        pixels = int(mask[515:600, 430:565].sum())
        result[surface] = dict(stable_footprint_pixels=pixels, repeat_noise=float(noise.mean()))
        assert pixels > 30 and noise.mean() < 1, (surface, result[surface])
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--renderer", type=Path)
    source.add_argument("--frames", type=Path)
    parser.add_argument("--executable", type=Path)
    parser.add_argument("--cgame", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    frames = args.frames
    if args.renderer:
        settings = dict(
            st_weatherSource=2, st_weatherType=0, st_weatherTransition=0, st_weatherIntensity=100,
            st_weatherCycle=0, st_effectPreset=7, st_effectAdaptive=0, sv_stWeatherTraces=1,
            r_stSunMode=0, r_stLens=0, r_stWeatherDetail=0, r_stClouds=0, r_stDust=0,
            r_stLampLights=0, r_stSnowFootprints=1, r_stSurfaceFootprints=1, r_stSurfaceDisplacement=0,
            r_stSurfacePersistence=120, r_stSurfaceDensity=100, st_snowBuildRate=100,
            st_snowMaxDepth=100, st_snowMelting=0, r_stSnowAccumulation=1,
            g_gametype=0, bot_minplayers=0, g_spawnInvulnerability=0, cg_draw2D=0,
            cg_drawGun=0, cg_shadows=0, cg_thirdPerson=0, cg_fov=90, con_notifytime=0,
        )
        _, frames = capture_scene(args.renderer.resolve(), 0, commands(), settings=settings, samples=0,
                                  size=(960, 600), executable=args.executable, cgame=args.cgame,
                                  ui=ROOT / "uix86_64.dll", output=args.output / "runtime", timeout=360)
    measurements = measure(frames)
    report = json.dumps(dict(frames=str(frames), contacts=measurements), indent=2)
    (args.output / "footprints.json").write_text(report + "\n")
    print(report)
