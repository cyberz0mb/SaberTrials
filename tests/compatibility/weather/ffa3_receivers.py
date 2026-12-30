"""Compare persistent coverage on stock Tatooine from ground level and above the roofs."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

from daylight import capture_scene


def commands():
    actions = ["fixedtime 50", "devmap mp/ffa3", "wait 95", "team free", "wait 25", "forcechanged",
               "devmap mp/ffa3", "wait 95", "team spectator", "wait 80", "st_activeRenderer", "cg_thirdPerson 0"]

    def move(position, lookdown):
        actions.extend(["setviewpos " + position, "wait 80", "cl_pitchspeed 65", "+lookdown",
                        f"wait {lookdown}", "-lookdown", "wait 12"])

    def pair(tag, cvar):
        for active in (0, 1, 0):
            suffix = "off" if active == 0 and f"screenshot_tga {tag}-off" not in actions else str(active)
            actions.extend([f"{cvar} {active}", "wait 12", f"screenshot_tga {tag}-{suffix}", "wait 12"])

    move("728 1424 -32 225", 4)
    actions.extend(["st_weatherType 4", "r_stSurfaceWetness 1", "wait 290"])
    pair("runoff", "r_stRunoff")
    actions.extend(["st_weatherType 0", "wait 15"])
    pair("wet", "r_stSurfaceWetness")
    actions.extend(["st_weatherType 6", "wait 900", "st_weatherType 0", "wait 25"])
    pair("ground", "r_stSnowAccumulation")
    move("728 1424 294 225", 5)
    pair("roofs", "r_stSnowAccumulation")
    move("728 1424 1220 233", 14)
    pair("panorama", "r_stSnowAccumulation")
    move("2840 -400 -16 180", 4)
    pair("shelter", "r_stSnowAccumulation")
    move("2432 -744 -16 230", 20)
    pair("covered", "r_stSnowAccumulation")
    move("728 1424 -32 225", 4)
    pair("return", "r_stSnowAccumulation")
    return actions + ["wait 55", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def runoff_commands():
    route = ["fixedtime 50", "devmap mp/ffa3", "wait 110", "team free", "wait 25", "forcechanged",
             "devmap mp/ffa3", "wait 110", "team spectator", "wait 70", "st_activeRenderer",
             "r_stSurfaceWetness 1", "r_stRunoff 1", "st_weatherType 4", "wait 320", "r_stWeatherDetail 0"]
    for name, location in (("wall", "728 1424 -32 45"), ("shelter", "2432 -744 -16 230")):
        route += ["st_photoFreeze 0", "st_photoMode 0", "wait 12", f"setviewpos {location}",
                  "wait 80", "st_photoMode 1", "st_photoFreeze 1", "wait 12"]
        for pose in ("first", "later"):
            if pose == "later":
                route += ["st_photoFreeze 0", "wait 16", "st_photoFreeze 1", "wait 12"]
            for state, toggle in (("on", 1), ("off", 0), ("repeat", 1)):
                route += [f"r_stRunoff {toggle}", "wait 8", f"screenshot_tga {name}-{pose}-{state}", "wait 8"]
    return route + ["st_photoFreeze 0", "st_photoMode 0", "wait 60", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def measure_runoff(frames):
    # Subtract the ordinary wet wall at each frozen instant. A second enabled
    # frame estimates noise independently of rain particles or fixture lighting.
    results = {}
    for location in ("wall", "shelter"):
        isolated = []
        repeat_noise = []
        for pose in ("first", "later"):
            samples = []
            for state in ("on", "off", "repeat"):
                with Image.open(frames / f"{location}-{pose}-{state}.tga") as frame:
                    samples.append(np.asarray(frame.convert("RGB").crop((40, 35, 920, 490)), dtype=float))
            on, off, repeat = samples
            isolated.append((on + repeat) * .5 - off)
            repeat_noise.append(float(np.abs(on - repeat).mean()))
        difference = np.abs(isolated[0]).mean(axis=2)
        results[location] = dict(mean=float(difference.mean()), fraction=float((difference > 5).mean()),
                                 repeat_noise=max(repeat_noise),
                                 motion=float(np.abs(isolated[0] - isolated[1]).mean()))
    assert results["wall"]["fraction"] > .30, results
    assert results["wall"]["repeat_noise"] < .20 and results["shelter"]["mean"] < .20, results
    assert results["wall"]["motion"] > .3, results
    return results


def blade_commands():
    # Compare snowy ground under the same physical blade, plus an uncoated
    # control for light that was already visible in the stock sand material.
    actions=["fixedtime 50","devmap mp/ffa3","wait 95","team free","wait 30","forcechanged",
             "devmap mp/ffa3","wait 95","team free","wait 70","st_activeRenderer","weapon 3",
             "wait 25","+attack","wait 8","-attack","setviewpos 728 1424 -32 225","wait 100",
             "cl_pitchspeed 65","+lookdown","wait 5","-lookdown","wait 25",
             "st_weatherType 6","wait 700","st_weatherType 0","wait 20"]
    for label in ("lit","sheathed","relit"):
        if label!="lit":
            actions.extend(["sv_saberswitch","wait 55"])
        actions.extend(["timescale .01","fixedtime 0"])
        for layer in (0,1):
            actions.extend([f"r_stSnowAccumulation {layer}","wait 12",f"screenshot_tga {label}-{layer}","wait 10"])
        actions.extend(["timescale 1","fixedtime 50"])
    return actions+["echo ST_SOLAR_CAPTURE_DONE","quit"]


def measure(frames):
    metrics = {}
    for key in ("ground", "roofs", "panorama", "shelter", "covered", "return", "wet", "runoff"):
        def frame(suffix):
            image = Image.open(next(frames.glob(f"{key}-{suffix}.*"))).convert("RGB")
            return np.asarray(image, dtype=float)

        before, on, repeat = [frame(s) for s in ("off", "1", "0")]
        change = (on - (before + repeat)/2).mean(axis=2)
        if key == "wet":
            change = -change
        elif key == "runoff":
            change = np.abs(change)
        metrics[key] = dict(changed=round(float((change > 8).mean()), 4),
                            mean=round(float(change.mean()), 2),
                            repeat_noise=round(float(np.abs(before - repeat).mean()), 2))
        if key == "ground":
            # This fixed 960x600 view includes both ridged sand and the ship's
            # shelter. Subtract the two bare frames so the sand's own stripes
            # do not count as discontinuities in the accumulated snow.
            film = on[:, :, 2] - .5 * (before[:, :, 2] + repeat[:, :, 2])
            seams = []
            for x1, y1, x2, y2 in ((547, 374, 591, 427), (515, 432, 533, 476)):
                jumps = []
                for y in range(y1 + 3, y2 - 2):
                    x = round(x1 + (x2 - x1) * (y - y1) / (y2 - y1))
                    jumps.append(np.max(np.abs(np.diff(film[y, x-3:x+4]))))
                seams.append(round(float(np.percentile(jumps, 95)), 2))
            metrics["ship_edge"] = dict(edge_p95=seams, under_ship=round(float(film[389:410,395:450].mean()),2),
                                        outside=round(float(film[477:505,610:680].mean()),2))
    return metrics


def verify(metrics):
    # The aerial shot is more than 1,000 units above the courtyard. The old
    # viewer-centred deposit cannot reach this floor at any quality setting.
    assert metrics["ground"]["changed"] > .20, metrics
    assert metrics["roofs"]["changed"] > .09, metrics
    assert metrics["panorama"]["changed"] > .045, metrics
    assert metrics["covered"]["changed"] < .01, metrics
    assert abs(metrics["return"]["changed"] - metrics["ground"]["changed"]) < .035, metrics
    assert metrics["wet"]["changed"] > .15, metrics
    edge = metrics["ship_edge"]
    assert max(edge["edge_p95"]) < 10 and abs(edge["under_ship"]) < 1 and edge["outside"] > 20, edge


def compare_saber(baseline, candidate):
    # This crop shows snowy sand just right of the actor's feet. It contains
    # neither the glowing blade nor an animated part of the character.
    region=(540,470,640,585)
    records={}
    for pose in ("lit","sheathed","relit"):
        for layer in (0,1):
            name=f"{pose}-{layer}.tga"
            def image(folder):
                with Image.open(folder/name) as im:
                    return np.asarray(im.convert("RGB").crop(region),dtype=float)
            delta=image(candidate)-image(baseline)
            records[name]=[round(float(x),2) for x in delta.mean(axis=(0,1))]
    for layer in (0,1):
        assert abs(records[f"sheathed-{layer}.tga"][1])<1.,records
    # Averaging ignition/reignition suppresses the engine's native randomized
    # blade-radius flicker. Subtract the matched, uncoated ground control.
    gains=[]
    for channel in range(3):
        gains.append(np.mean([records[f"{p}-1.tga"][channel]-records[f"{p}-0.tga"][channel]
                              for p in ("lit","relit")]))
    assert gains[1]>2.5 and gains[1]>gains[0]+2 and gains[1]>gains[2]+2,records
    return dict(crop=region,mean_rgb_change_per_image=records,coating_rgb_gain=np.round(gains,2).tolist())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path, nargs="?")
    subject = parser.add_mutually_exclusive_group()
    subject.add_argument("--saber",action="store_true")
    subject.add_argument("--runoff", action="store_true", help="Isolate moving rivulets on exposed plaster")
    parser.add_argument("--output",type=Path)
    parser.add_argument("--compare-saber",type=Path,nargs=2,metavar=("BEFORE_FRAMES","AFTER_FRAMES"))
    args = parser.parse_args()
    if args.compare_saber:
        print(json.dumps(compare_saber(*args.compare_saber),indent=2))
        raise SystemExit
    if not args.renderer:
        parser.error("Supply a renderer DLL for a new capture")
    settings = dict(developer=1, st_weatherSource=2, st_weatherType=0, st_weatherTransition=0,
                    st_weatherIntensity=100, st_weatherCycle=0, st_effectPreset=7,
                    st_snowBuildRate=100, st_snowMaxDepth=100, st_snowMelting=0, st_surfaceDryRate=0,
                    r_stWetnessIntensity=100, r_stPuddles=0, r_stSnowAccumulation=0, r_stSurfaceWetness=0,
                    r_stLens=0, r_stClouds=0, r_stSunMode=0, r_autoExposure=0, r_forceAutoExposure=0)
    route = commands()
    if args.saber:
        route = blade_commands()
        settings.update(cg_thirdPerson=1,cg_thirdPersonRange=135,cg_thirdPersonVertOffset=12,
                        cg_drawGun=1,cg_shadows=0,r_stSunMode=1,r_stSunHour=7.5,r_stLampLights=0,
                        r_dynamiclight=1,r_dlightMode=2,r_stFogDensity=0,g_warmup=0,g_spawnInvulnerability=0,
                        color1=3,g_gametype=0,con_notifytime=0)
    elif args.runoff:
        route = runoff_commands()
        settings.update(developer=0,g_gametype=0,g_warmup=0,st_weatherType=4,r_stSurfaceWetness=1,
                        r_stRunoff=1, cg_draw2D=0, con_notifytime=0)
    run, frames = capture_scene(args.renderer.resolve(), 0, route,
                                settings=settings,samples=0,size=(960,600),output=args.output)
    if args.runoff:
        print(json.dumps(dict(run=str(run), frames=str(frames), metrics=measure_runoff(frames)), indent=2))
        raise SystemExit
    if args.saber:
        expected=[f"{label}-{layer}.tga" for label in ("lit","sheathed","relit") for layer in (0,1)]
        assert all((frames/name).is_file() for name in expected),frames
        print(json.dumps(dict(run=str(run),frames=str(frames))))
        raise SystemExit
    metrics = measure(frames)
    print(json.dumps(dict(run=str(run), frames=str(frames), metrics=metrics), indent=2))
    verify(metrics)
