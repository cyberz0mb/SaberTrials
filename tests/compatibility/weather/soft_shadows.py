"""Capture native architectural and player shadows in the private stone court."""
from argparse import ArgumentParser
from hashlib import sha256
import json
from pathlib import Path
from time import perf_counter

from PIL import Image

from daylight import capture_scene


def capture(renderer, court, output, poses=False):
    commands = [
        "set g_gametype 0", "set bot_minplayers 0", "set g_spawnInvulnerability 0",
        "set con_notifytime 0", "set fixedtime 16", "devmap st_sun_court", "wait 90",
        "team free", "wait 25", "forcechanged", "devmap st_sun_court", "wait 90",
        "team free", "wait 30", "model kyle", "set cg_drawGun 0", "set cg_shadows 0",
        "set cg_thirdPerson 1", "set cg_thirdPersonRange 160", "set cg_thirdPersonVertOffset -7",
        "setviewpos 69 -110 32 90", "wait 230", "set cl_pitchspeed 100", "+lookdown",
        "wait 14", "-lookdown", "wait 20", "set r_stDust 0", "set r_stWeather 1",
    ]
    names = []

    def frame(name, settle=12):
        names.append(name)
        commands.extend([f"wait {settle}", "screenshot_tga " + name, "wait 8"])

    if poses:
        commands.extend(["weapon 1", "set r_stSunMode 1", "set r_stSunHour 16",
                         "setviewpos -45 -8 26 0", "wait 230", "set cg_thirdPersonRange 90",
                         "+lookdown", "wait 7", "-lookdown", "set r_stShadowStrength 0"])
        frame("wall-off")
        commands.append("set r_stShadowStrength 100")
        frame("wall-on")
        commands.extend(["setviewpos 0 -260 26 90", "set cg_thirdPersonRange 145", "wait 230",
                         "+lookdown", "wait 22", "-lookdown", "set r_stShadowStrength 0"])
        frame("ground-off")
        commands.append("set r_stShadowStrength 100")
        frame("ground-on")
        commands.append("+moveup")
        frame("airborne", settle=9)
        commands.extend(["-moveup", "wait 100", "+moveright", "wait 9"])
        frame("stride", settle=2)
        commands.extend(["-moveright", "wait 55"])
        frame("landed")
        commands.extend(["set cg_shadows 1", "setviewpos 0 -260 26 90", "wait 230",
                         "+lookdown", "wait 22", "-lookdown"])
        frame("ground-with-map-contact")

    else:
        frame("map")
        for label, hour in (("morning", 8), ("afternoon", 16)):
            commands.extend(["set r_stSunMode 1", f"set r_stSunHour {hour}"])
            for strength in (0, 50, 100):
                commands.append(f"set r_stShadowStrength {strength}")
                frame(f"{label}-{strength}")
        commands.extend(["team spectator", "wait 10", "set cg_thirdPerson 0",
                         "setviewpos 0 -265 84 90", "wait 210", "set cl_pitchspeed 100",
                         "+lookdown", "wait 6", "-lookdown", "wait 12"])
        for label, hour in (("morning", 8), ("afternoon", 16)):
            commands.append(f"set r_stSunHour {hour}")
            for strength in (0, 100):
                commands.append(f"set r_stShadowStrength {strength}")
                frame(f"pillar-{label}-{strength}")
    commands.extend(["st_activeRenderer", "r_stShadowStrength", "wait 100",
                     "echo ST_SOLAR_CAPTURE_DONE", "quit"])
    started = perf_counter()
    run, images = capture_scene(renderer, 1, commands, packages={"zz_st_sun_court.pk3": court},
                                settings=dict(r_autoExposure=0, r_forceAutoExposure=0))
    output.mkdir(parents=True, exist_ok=True)
    for name in names:
        with Image.open(images / (name + ".tga")) as shot:
            shot.save(output / (name + ".png"))
    report = dict(renderer=renderer.name, sha256=sha256(renderer.read_bytes()).hexdigest(),
                  elapsed_seconds=round(perf_counter() - started, 2), frames=names, run=str(run))
    (output / "capture.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report), flush=True)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("court", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--poses", action="store_true", help="Capture foot contact, a stride, a jump and the wall")
    args = parser.parse_args()
    capture(args.renderer.resolve(), args.court.resolve(), args.output.resolve(), args.poses)
