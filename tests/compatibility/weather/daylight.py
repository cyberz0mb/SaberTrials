"""Capture local sunlight, cast shadows and dust in a private native client.

The stock Tatooine courtyard exercises production materials. A separately built
sun_court fixture supplies a static neutral floor, opaque pillar and plain skybox
for reproducible measurements of the moving shadow and sun disc.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import sys

from PIL import Image, ImageChops, ImageDraw, ImageStat

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private
from world_frames import stage_private_runtime


def scene_commands(court, backend, baseline):
    level = "devmap " + ("st_sun_court" if court else "mp/ffa3")
    lines = [
        "set g_gametype 0", "set g_spawnInvulnerability 0", "set bot_minplayers 0",
        "set con_notifytime 0", "set fixedtime 16", level, "wait 90", "team free",
        "wait 25", "forcechanged", level, "wait 90", "team free", "wait 30",
    ]

    def picture(name):
        lines.extend(["wait 6", "screenshot_tga " + name, "wait 3"])

    if court:
        lines.extend([
            "team spectator", "wait 10", "set cg_thirdPerson 0", "setviewpos 0 -265 84 90",
            "wait 210", "set cl_pitchspeed 100", "+lookdown", "wait 6", "-lookdown", "wait 10",
            "set r_autoExposure 0", "set r_forceAutoExposure 0", "wait 16",
        ])
    else:
        lines.extend(["setviewpos 728 1424 -32 225", "wait 240"])

    lines.extend(["viewpos", "st_activeRenderer", "r_vertexLight"])
    if backend == "rd-vulkan":
        lines.append("r_stHDROutput")

    picture("authored")
    if not baseline:
        for period, hour in (("morning", 8), ("noon", 12), ("evening", 16), ("night", 0)):
            lines.extend(["set r_stSunMode 1", f"set r_stSunHour {hour}"])
            strengths = (0, 50, 100) if period in ("morning", "evening") else (100,)
            for strength in strengths:
                lines.append(f"set r_stShadowStrength {strength}")
                picture(f"{period}-{strength}")

        lines.extend(["set r_stSunMode 2", "set r_stSunHour 8", "set fixedtime 250"])
        picture("cycle-start")
        lines.extend(["wait 360", "set fixedtime 16"])
        picture("cycle-later")
        lines.extend(["set r_stSunMode 0", "set r_stDust 25"])
        picture("dust-low")
        lines.append("set r_stDust 100")
        picture("dust")
        lines.append("wait 80")
        picture("dust-moved")
        lines.append("set r_stDust 0")
        picture("restored")

        if court:
            # Pitch all the way up. The spectator clamp gives a reproducible
            # horizon-independent view of the disc's transit either side of noon.
            lines.extend([
                "setviewpos 0 -265 84 270", "wait 15", "set cl_pitchspeed 100",
                "+lookup", "wait 160", "-lookup", "wait 10", "set r_stSunMode 1",
            ])
            for hour in (11, 13, 0):
                lines.append(f"set r_stSunHour {hour}")
                picture(f"sky-{hour}")
            lines.append("set r_stSunMode 0")

        lines.extend(["r_stSunMode", "r_stShadowStrength", "r_stDust"])

    # Rend2 writes deferred GPU screenshot readbacks on subsequent frames.
    return lines + ["wait 100", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def capture(renderer, vertex, court, baseline):
    packages = {"zz_st_sun_court.pk3": court} if court else {}
    settings = dict(r_autoExposure=0, r_forceAutoExposure=0) if court else {}
    return capture_scene(renderer, vertex, scene_commands(court, renderer.name.split("_")[0], baseline),
                         packages=packages, settings=settings)


def capture_scene(renderer, vertex, commands, *, packages=None, settings=None, samples=4, size=None,
                  executable=None, ui=None, metrics=None, sound=False, output=None, timeout=180,
                  replay=None, cgame=None):
    backend = renderer.name.split("_")[0]
    if backend not in ("rd-vulkan", "rd-rend2", "rd-solar"):
        raise ValueError(f"Unsupported renderer {backend}")

    client = ROOT / "client"
    vulkan = renderer if backend == "rd-vulkan" else client / "rd-vulkan_x86_64.dll"
    run, mod, home, command, env = stage_private_runtime(
        vulkan, vertex, "auto", executable=executable or client / "SaberTrials.x86_64.exe", qa_ui=ui,
        prefix=f"solar-{backend}-", samples=samples, output=output,
    )
    if backend != "rd-vulkan":
        shutil.copyfile(renderer, mod / "client" / renderer.name)
        command[command.index("rd-vulkan")] = backend
    if cgame is not None:
        shutil.copyfile(cgame, mod / "cgamex86_64.dll")
    for name, package in (packages or {}).items():
        shutil.copyfile(package, mod / name)
    if replay:
        (mod / "demos").mkdir(exist_ok=True)
        shutil.copyfile(replay, mod / "demos/actorframe.dm_26")
    command[command.index("net_port") + 1] = 0
    if sound:
        command[command.index("s_initsound") + 1] = 1
        env["ALSOFT_DRIVERS"] = "null"

    options = dict(
        cl_renderer=backend, r_vertexLight=vertex, r_stSunMode=0, r_stDust=0,
        r_stFogDensity=0, r_stWeather=1, r_sunlightMode=1, r_sunShadows=1,
        r_depthPrepass=1, cg_draw2D=0, cg_drawCrosshair=0, cg_drawGun=0,
        cg_thirdPerson=0, com_maxfps=125,
    )
    options.update(settings or {})
    if sound:
        options["s_initsound"] = 1
    if size is not None:
        for name, pixels in zip(("r_customwidth", "r_customheight"), size):
            options[name] = pixels
            command[command.index(name) + 1] = str(pixels)
    for config in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with config.open("a") as stream:
            stream.writelines(f'seta {name} "{value}"\n' for name, value in options.items())

    (home / "daylight.cfg").write_text("\n".join(commands) + "\n")
    code = run_private(command + ["+exec", "daylight.cfg"], mod.parent, env, timeout, metrics=metrics)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    assert code == 0 and "ST_SOLAR_CAPTURE_DONE" in log, (code, run)
    assert re.search(f'st_activeRenderer.*"{backend}"', log), run
    assert "Saved graphics settings retained" not in log and "Validation Error:" not in log, run
    return run, mod / "screenshots"


def changed_fraction(delta, threshold=5):
    return sum(delta.histogram()[threshold:]) / (delta.width * delta.height)


def floor_shadow(gray):
    # Fixed-court strips flank the pillar and exclude its silhouette, sky and
    # receiver edges. Use the lit floor on each scanline as the local reference,
    # so a uniform change in exposure cannot register as a cast shadow.
    strips = (range(24, 271), range(369, 616))
    pixels = gray.load()
    energy = [0, 0]
    for y in range(365, 442):
        row = sorted(pixels[x, y] for strip in strips for x in strip)
        lit = row[len(row) * 9 // 10]
        for side, strip in enumerate(strips):
            energy[side] += sum(max(0, lit - pixels[x, y] - 4) for x in strip)
    return dict(zip(("left", "right"), energy))


def sun_disc(gray):
    histogram = gray.histogram()
    background = histogram.index(max(histogram))
    mask = gray.point(lambda value: 255 if value > background + 24 else 0)
    box = mask.getbbox()
    if not box:
        return {"pixels": 0}
    left, top, right, bottom = box
    columns = mask.load()
    points = [(x, y) for y in range(top, bottom) for x in range(left, right) if columns[x, y]]
    return {
        "pixels": len(points),
        "center": [round(sum(axis) / len(axis), 2) for axis in zip(*points)],
    }


def save_comparison(frames, out):
    board = Image.new("RGB", (960, 530), (27, 29, 33))
    draw = ImageDraw.Draw(board)
    panels = (
        ("authored", "Map lighting"), ("morning-100", "08:00  /  full shadows"),
        ("evening-100", "16:00  /  full shadows"), ("noon-100", "12:00"),
        ("night-100", "Midnight"), ("dust", "Airborne dust"),
    )
    for i, (name, label) in enumerate(panels):
        x, y = (i % 3) * 320, (i // 3) * 265
        board.paste(frames[name].resize((320, 240), Image.Resampling.LANCZOS), (x, y))
        draw.text((x + 8, y + 245), label, fill="white")
    board.save(out / "comparison.jpg", quality=92)


def measure(frames, court, shipped):
    gray = {name: frame.convert("L") for name, frame in frames.items()}
    luma = {name: round(ImageStat.Stat(frame).mean[0], 2) for name, frame in gray.items()}

    def difference(first, second, threshold=5):
        delta = ImageChops.difference(frames[first], frames[second]).convert("L")
        return changed_fraction(delta, threshold)

    shadow = {}
    mask = {}
    for period in ("morning", "evening"):
        light = gray[f"{period}-0"]
        # Preserve sign to exclude animated highlights from the measured footprint.
        mask[period] = ImageChops.subtract(light, gray[f"{period}-100"])
        shadow[period] = {
            "at_50": difference(period + "-0", period + "-50"),
            "at_100": changed_fraction(mask[period]),
        }

    am, pm = mask["morning"], mask["evening"]
    result = dict(
        luma=luma, shadow=shadow,
        morning_only_shadow=changed_fraction(ImageChops.subtract(am, pm), 8),
        evening_only_shadow=changed_fraction(ImageChops.subtract(pm, am), 8),
        cycle_changed=difference("cycle-start", "cycle-later"),
        dust_changed=difference("dust", "restored", 4),
        dust_motion=difference("dust", "dust-moved", 4),
        restore_difference=difference("authored", "restored", 4),
    )
    if "dust-low" in frames:
        result["dust_low"] = difference("dust-low", "restored", 4)
    if court:
        result["floor_shadow"] = {
            f"{period}-{strength}": floor_shadow(gray[f"{period}-{strength}"])
            for period in ("morning", "evening") for strength in (0, 50, 100)
        }
        result["sun_disc"] = {f"sky-{h}": sun_disc(gray[f"sky-{h}"]) for h in (11, 13, 0)}
        result["authored_restored_identical"] = frames["authored"].tobytes() == frames["restored"].tobytes()
        if shipped:
            with Image.open(shipped) as original:
                result["previous_release_identical"] = original.convert("RGB").tobytes() == frames["authored"].tobytes()
    return result


def accept(result):
    luma = result["luma"]
    for period in ("morning", "evening"):
        assert luma[f"{period}-0"] > luma[f"{period}-50"] > luma[f"{period}-100"], period
        assert result["shadow"][period]["at_50"] > .001, period
    assert luma["noon-100"] > luma["night-100"] + 3, luma
    assert result["cycle_changed"] > .01, result["cycle_changed"]
    assert result["dust_changed"] > .00015 and result["dust_motion"] > .00015, result
    assert result["restore_difference"] < .03, result["restore_difference"]

    if "floor_shadow" in result:
        assert result["authored_restored_identical"], result
        assert result.get("previous_release_identical", True), result
        assert 0 < result["dust_low"] < result["dust_changed"], result
        for period, side, opposite in (("morning", "left", "right"), ("evening", "right", "left")):
            floor = result["floor_shadow"]
            off, medium, full = [floor[f"{period}-{s}"][side] for s in (0, 50, 100)]
            assert full > medium > off and full > 5000, (period, floor)
            assert full > 4 * floor[f"{period}-100"][opposite], (period, floor)
        disc = result["sun_disc"]
        assert min(disc["sky-11"]["pixels"], disc["sky-13"]["pixels"]) > 50, disc
        assert disc["sky-0"]["pixels"] == 0, disc
        assert abs(disc["sky-11"]["center"][0] - disc["sky-13"]["center"][0]) > 50, disc


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("--vertex", type=int, choices=(0, 1), default=1)
    parser.add_argument("--images", type=Path, help="Recheck a saved native TGA capture directory")
    parser.add_argument("--court", type=Path, help="Compiled private pillar test PK3")
    parser.add_argument("--baseline", action="store_true", help="Capture the previous release's Map image")
    parser.add_argument("--compare-shipped", type=Path, help="Map PNG made by a previous release")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    renderer = args.renderer.resolve()
    if args.images:
        images = args.images.resolve()
        run = images.parents[2] if images.name == "screenshots" else images
    else:
        run, images = capture(renderer, args.vertex, args.court, args.baseline)

    args.out.mkdir(parents=True, exist_ok=True)
    if args.baseline:
        with Image.open(images / "authored.tga") as image:
            image.save(args.out / "shipped-map.png")
        return

    frames = {}
    for path in sorted(images.glob("*.tga")):
        with Image.open(path) as image:
            frames[path.stem] = image.convert("RGB")
        frames[path.stem].save(args.out / (path.stem + ".png"))
    save_comparison(frames, args.out)
    result = measure(frames, args.court, args.compare_shipped)
    result.update(
        renderer=renderer.name, sha256=sha256(renderer.read_bytes()).hexdigest(),
        vertex_lighting=args.vertex, run=str(run),
    )
    (args.out / "report.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2), flush=True)
    accept(result)


if __name__ == "__main__":
    main()
