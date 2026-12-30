"""Capture the stock mp/ffa3 courtyard and sheltered passage on a private Windows desktop."""
import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path

from PIL import Image, ImageChops, ImageStat
from daylight import capture_scene


def route(audio=False):
    lines = ["set fixedtime 32", "devmap mp/ffa3", "wait 90", "team free", "wait 25", "forcechanged",
             "devmap mp/ffa3", "wait 90", "team spectator", "wait 100", "cg_thirdPerson 0",
             "st_activeRenderer", "setviewpos 728 1424 -32 225", "wait 120", "viewpos"]
    for name, mode in (("clear", 0), ("dust", 8), ("sand", 9), ("rain", 4),
                       ("thunder", 5), ("snow", 6), ("blizzard", 7)):
        lines += [f"st_weatherType {mode}", "wait 160", f"screenshot_tga yard-{name}", "wait 8"]
    lines += ["st_profileFrames 96", "r_vkProfileFrames 96", "wait 130",
              "setviewpos -1208 -912 200 0", "wait 160", "viewpos", "screenshot_tga distant-snow", "wait 8",
              "setviewpos 2840 -400 -16 180", "wait 160", "viewpos", "screenshot_tga shelter-blizzard",
              "st_weatherType 9", "wait 120", "screenshot_tga shelter-sand",
              "st_weatherType 0", "wait 120", "screenshot_tga shelter-clear", "wait 20"]
    if audio:
        lines += ["s_show 1", "setviewpos 728 1424 -32 225", "wait 100", "st_weatherType 5",
                  "echo ST_THUNDER_AUDIO_BEGIN", "wait 490", "echo ST_THUNDER_AUDIO_END"]
    lines += ["echo ST_SOLAR_CAPTURE_DONE", "quit"]
    return lines


def storm_measurements(folder):
    def difference(a, b):
        with Image.open(folder / (a + ".png")) as first, Image.open(folder / (b + ".png")) as second:
            # Exclude console and screen edges. This includes the ship, sand,
            # sky opening and doorway in the courtyard, or the sheltered room.
            region = (32, 80, first.width-32, first.height-18)
            delta = ImageChops.difference(first.crop(region), second.crop(region))
            return round(sum(ImageStat.Stat(delta).mean)/3, 3)
    return {name: difference(first, second) for name, first, second in (
        ("sand_vs_dust", "yard-sand", "yard-dust"), ("blizzard_vs_clear", "yard-blizzard", "yard-clear"),
        ("sheltered_sand", "shelter-sand", "shelter-clear"), ("sheltered_snow", "shelter-blizzard", "shelter-clear"))}


def gameplay_settings():
    return dict(st_weatherSource=2, st_weatherTransition=0, st_effectPreset=7, st_effectAdaptive=0,
                    r_stWeatherDetail=2, r_stSnowAccumulation=1, st_snowBuildRate=100, r_stSurfaceQuality=2,
                    r_stSurfaceWetness=1, r_stPuddles=1, r_stCharacterWetness=0, r_stCharacterSnow=0,
                    st_weatherIntensity=85, st_weatherWind=65,
                    st_lightingMode=0, r_stSunMode=1, r_stSunHour=12, r_stShadowStrength=55,
                    r_stWorldSunShadows=1, r_stActorSunShadows=1, r_stLampLights=1, r_stLampShadows=1,
                    r_stModelPixelLight=1, r_stLampReach=4, r_stShadowSoftness=75, cg_shadows=3,
                    r_stVulkanHDR=0, cg_draw2D=1, cg_thirdPerson=1, cg_thirdPersonRange=120,
                    com_maxfps=120, com_maxfpsUnfocused=120, com_maxfpsMinimized=120, con_notifytime=0,
                    sv_public=0, sv_maxclients=8, bot_enable=1, fraglimit=0, timelimit=0)


def profile_gameplay(renderer, destination, executable, ui, bots):
    settings = gameplay_settings()
    commands = ["devmap mp/ffa3", "wait 90", "team free", "wait 30", "forcechanged", "devmap mp/ffa3",
                "wait 120", "team free", "wait 60", "st_activeRenderer", "setviewpos 728 1424 -32 225",
                "give all", "weapon 1", "wait 120", "viewpos"]
    if bots:
        commands += [f'addbot "{name}" 3' for name in ("Kyle Katarn", "Luke Skywalker", "Reborn", "Tavion")[:bots]]
        commands += ["wait 1800", "god", "echo ST_ROUTE_PLAYERS", "status"]
    for name, mode in (("CLEAR", 0), ("BLIZZARD", 7)):
        commands += [f"st_weatherType {mode}", "wait 180", f"echo ST_ROUTE_{name}", "st_profileFrames 720"]
        if renderer.name.startswith("rd-vulkan"):
            commands.append("r_vkProfileFrames 720")
        # A listen server pumps the command queue more than once per presented frame.
        commands += ["wait 2500", f"screenshot_tga profile-{name.lower()}", "wait 20"]
    commands += ["echo ST_SOLAR_CAPTURE_DONE", "quit"]
    metrics = {}
    run, screenshots = capture_scene(renderer, 0, commands, settings=settings, samples=0, size=(2560, 1440),
                           executable=executable, ui=ui, metrics=metrics, output=destination / "runtime", timeout=480)
    log = (run / "profile/SaberTrials/qconsole.log").read_text(errors="replace")
    report = {"map": "mp/ffa3", "resolution": [2560, 1440], "settings": settings, "memory": metrics,
              "bots": bots,
              "renderer_sha256": hashlib.sha256(renderer.read_bytes()).hexdigest()}
    if bots:
        status = re.sub(r"\^[0-9]", "", log.partition("ST_ROUTE_PLAYERS")[2].partition("ST_ROUTE_CLEAR")[0])
        players = re.search(r"players\s*:\s*(\d+) humans, (\d+) bots", status)
        assert players and tuple(map(int, players.groups())) == (1, bots), status
    for name in ("CLEAR", "BLIZZARD"):
        with Image.open(screenshots / f"profile-{name.lower()}.tga") as frame:
            assert frame.size == (2560, 1440), frame.size
            frame.thumbnail((960, 540))
            frame.convert("RGB").save(destination / f"{name.lower()}.jpg", quality=90)
        section = log.split(f"ST_ROUTE_{name}", 1)[1].split("ST_ROUTE_", 1)[0]
        frames = re.findall(r"(?:ST_FRAME_PROFILE|ST_VULKAN_GPU) frames=720 [^\r\n]+", section)
        assert len(frames) == (2 if renderer.name.startswith("rd-vulkan") else 1), section[-500:]
        report[name.lower()] = frames
    (destination / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(destination)


def profile_replay(renderer, destination, executable, ui, replay):
    """Record once with --record-demo, then give each renderer the same file with --replay-demo."""
    if replay:
        if not replay.is_file():
            raise FileNotFoundError(replay)
        commands = ["g_synchronousClients 0", "demo actorframe", "wait 70", "st_weatherType 7", "wait 120",
                    "st_activeRenderer", "st_weatherType", "screenshot_tga deterministic-blizzard", "wait 10",
                    "echo ST_FIXED_REPLAY", "st_profileFrames 720"]
        if renderer.name.startswith("rd-vulkan"):
            commands.append("r_vkProfileFrames 720")
        commands.extend(["wait 2400", "disconnect", "wait 35"])
    else:
        commands = ["devmap mp/ffa3", "wait 110", "team free", "wait 25", "forcechanged", "devmap mp/ffa3",
                    "wait 110", "team free", "wait 60", "st_activeRenderer", "setviewpos 728 1424 -32 225",
                    "give all", "weapon 1", "wait 90"]
        commands.extend(f'addbot "{bot}" 3' for bot in ("Kyle Katarn", "Luke Skywalker", "Reborn", "Tavion"))
        commands.extend(["wait 1500", "god", "status", "cg_draw2D 1", "fixedtime 16", "record actorframe",
                         "wait 7200", "stoprecord", "wait 30"])
    commands.extend(["echo ST_SOLAR_CAPTURE_DONE", "quit"])
    run, frames = capture_scene(renderer, 0, commands, settings=gameplay_settings(), executable=executable,
                           ui=ui, output=destination / "runtime", size=(2560, 1440), samples=0,
                           timeout=210, replay=replay)
    if not replay:
        recorded = next(run.rglob("actorframe.dm_26"))
        shutil.copyfile(recorded, destination / recorded.name)
        return
    log = (run / "profile/SaberTrials/qconsole.log").read_text(errors="replace")
    section = log.partition("ST_FIXED_REPLAY")[2]
    metrics = re.findall(r"(?:ST_FRAME_PROFILE|ST_VULKAN_GPU) frames=720 [^\r\n]+", section)
    assert len(metrics) == (2 if renderer.name.startswith("rd-vulkan") else 1), section[-500:]
    with Image.open(frames / "deterministic-blizzard.tga") as frame:
        assert frame.size == (2560, 1440), frame.size
        frame.thumbnail((960, 540))
        frame.convert("RGB").save(destination / "blizzard.jpg", quality=90)
    report = dict(renderer_sha256=hashlib.sha256(renderer.read_bytes()).hexdigest(),
                  demo_sha256=hashlib.sha256(replay.read_bytes()).hexdigest(), measurements=metrics)
    (destination / "report.json").write_text(json.dumps(report, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--executable", type=Path)
    parser.add_argument("--ui", type=Path)
    parser.add_argument("--verify-storms", action="store_true")
    parser.add_argument("--profile-gameplay", action="store_true", help="Measure two 720-frame, 1440p gameplay samples")
    demo = parser.add_mutually_exclusive_group()
    demo.add_argument("--record-demo", action="store_true", help="Record four live bots to actorframe.dm_26")
    demo.add_argument("--replay-demo", type=Path, help="Measure the same recorded four-bot Blizzard scene on each renderer")
    parser.add_argument("--bots", type=int, choices=range(5), default=0, help="Add up to four stock bots to the gameplay profile")
    args = parser.parse_args()
    destination = args.destination.resolve()
    destination.mkdir(parents=True, exist_ok=False)
    renderer = args.renderer.resolve()
    if args.record_demo or args.replay_demo:
        return profile_replay(renderer, destination, args.executable, args.ui, args.replay_demo)
    if args.profile_gameplay:
        return profile_gameplay(renderer, destination, args.executable, args.ui, args.bots)
    settings = dict(st_weatherSource=2, st_weatherCycle=0, st_weatherType=0, st_weatherTransition=0,
                    st_weatherSeed=11, st_weatherIntensity=85, st_weatherWind=65, st_weatherWindDirection=40,
                    st_effectPreset=7, st_effectAdaptive=0, r_stWeatherDetail=2, r_stSurfaceQuality=2,
                    st_snowBuildRate=100, st_snowMaxDepth=80, r_stSnowAccumulation=1,
                    r_stSurfaceWetness=1, r_stPuddles=1, r_stLens=0, r_stClouds=1,
                    r_stFogDensity=0, st_lightingMode=0, r_stSunMode=0, r_stVulkanHDR=0,
                    r_autoExposure=0, r_forceAutoExposure=0, cg_fov=90, con_notifytime=0, sv_public=0)
    metrics = {}
    commands = route(args.verify_storms)
    run, frames = capture_scene(renderer, 0, commands, settings=settings, samples=0, size=(960, 540),
                                executable=args.executable, ui=args.ui, metrics=metrics, sound=args.verify_storms,
                                output=destination / "runtime", timeout=480)
    names = re.findall(r"^screenshot_tga (\S+)$", "\n".join(commands), re.M)
    for name in names:
        with Image.open(frames / (name + ".tga")) as frame:
            assert frame.size == (960, 540)
            frame.convert("RGB").save(destination / (name + ".png"))
    log = (run / "profile/SaberTrials/qconsole.log").read_text(errors="replace")
    cameras = re.findall(r"maps/mp/ffa3\.bsp \(([^)]+)\)", log)
    if len(cameras) != 3:
        raise RuntimeError(f"Could not verify all three benchmark viewpoints in {run}")
    report = dict(map="mp/ffa3", renderer=renderer.name, renderer_sha256=hashlib.sha256(renderer.read_bytes()).hexdigest(),
                  cameras=cameras, resolution=[960, 540], frames=names, settings=settings, memory=metrics,
                  storm_differences=storm_measurements(destination),
                  adapter=re.findall(r"(?:VK_RENDERER|GL_RENDERER): ([^\r\n]+)", log),
                  profile=re.findall(r"(?:ST_FRAME_PROFILE|ST_VULKAN_GPU) frames=96 [^\r\n]+", log))
    if args.verify_storms:
        section = log.partition("ST_THUNDER_AUDIO_BEGIN")[2].partition("ST_THUNDER_AUDIO_END")[0]
        report["mixed_thunder"] = sorted(set(re.findall(
            r"sound/ambience/(thunder[1-4])\b(?:\.(?:mp3|wav))? on [^\r\n]*?Ambient", section, re.I)))
    (destination / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    if args.verify_storms:
        d = report["storm_differences"]
        assert d["sand_vs_dust"] > 3 and d["blizzard_vs_clear"] > 7, d
        assert max(d["sheltered_sand"], d["sheltered_snow"]) < 2, d
        assert report["mixed_thunder"], f"No thunder mixed during the storm in {run}"
    print(destination)


if __name__ == "__main__":
    main()
