"""Check light on Tatooine plaster and on Hollow Ichigo with the saber put away.

Run with an enhanced renderer DLL to capture the stock map using the installed
Hollow Ichigo ST package. Use --frames to recheck existing native captures.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def commands():
    lines = ["set fixedtime 16", "set g_gametype 0", "set g_spawnInvulnerability 0",
             "set con_notifytime 0", "devmap mp/ffa3", "wait 100", "team free", "wait 25",
             "forcechanged", "devmap mp/ffa3", "wait 100", "team spectator", "wait 140",
             "st_activeRenderer", "cg_thirdPerson 0"]

    def move(position):
        lines.extend(["setviewpos " + position, "wait 190"])

    def capture(name, setting, slow=False):
        if slow:
            lines.extend(["set fixedtime 0", "set timescale .01"])
        # Repeat the original setting to distinguish lighting from actor motion.
        for i, value in enumerate((0, 1, 0)):
            lines.extend([f"{setting} {value}", "wait 12", f"screenshot_tga {name}-{i}", "wait 5"])
        if slow:
            lines.extend(["set timescale 1", "set fixedtime 16"])

    move("-1208 -912 200 0")
    for name, sun, lamps, lightmaps in (
        ("enhanced", 1, 1, 0), ("sun-only", 1, 0, 0), ("map-only", 0, 0, 0),
        ("lightmap", 0, 0, 1), ("map-repeat", 0, 0, 0),
    ):
        lines.extend([f"r_stSunMode {sun}", f"r_stLampLights {lamps}", f"r_lightmap {lightmaps}",
                      "wait 25", f"screenshot_tga wall-{name}", "wait 8"])
    lines.extend(["r_stSunMode 1", "r_stLampLights 1"])
    move("2352 160 176 178")
    capture("blue-wall", "r_stLampLights")
    lines.extend(["forceteam 0 free", "wait 190", "model ichigo_hollow_st/default", "wait 180",
                  "cg_thirdPerson 1", "cg_thirdPersonRange 82", "cg_thirdPersonVertOffset 12",
                  "cg_thirdPersonAngle 22", "give weapons", "weaponclean 4", "wait 90"])
    for scene, position in (("blue-hair", "2736 -320 227 270"), ("lamp-close", "2676 -210 223 85"),
                            ("lamp-far", "2580 -210 223 85")):
        move(position)
        capture(scene, "r_stLampLights", slow=True)
    move("-166 1117 248 28")
    lines.append("r_stLampLights 1")
    capture("lamp-cast", "r_stLampShadows", slow=True)
    return lines + ["wait 30", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def check(directory):
    def sample(scene, box):
        images = []
        for index in range(3):
            stem = directory / f"{scene}-{index}"
            path = next(p for p in (stem.with_suffix(".png"), stem.with_suffix(".tga")) if p.is_file())
            with Image.open(path) as image:
                assert image.size == (960, 600), (path, image.size)
                images.append(np.asarray(image.convert("RGB").crop(box), dtype=float))
        before, after, repeat = images
        added = after - (before + repeat) * .5
        return added.mean(axis=(0, 1)).round(2).tolist(), round(float(np.abs(repeat - before).mean()), 2)

    # The wall patch is bare plaster above the emitting strip. The distant patch
    # is past the light's reach. The actor samples follow the same shoulder pose.
    result = {name: sample(scene, box) for name, scene, box in (
        ("plaster", "blue-wall", (470, 253, 820, 322)), ("distant", "blue-wall", (98, 9, 202, 66)),
        ("blue_on_model", "blue-hair", (404, 459, 432, 504)),
        ("shoulder_near", "lamp-close", (429, 418, 447, 448)), ("shoulder_far", "lamp-far", (429, 418, 447, 448)),
        ("cast_on_wall", "lamp-cast", (501, 370, 781, 555)))}
    for name in ("plaster", "blue_on_model"):
        (red, green, blue), noise = result[name]
        assert blue > max(8, 3 * max(red, green), 4 * noise), (name, result[name])
    assert max(map(abs, result["distant"][0])) < 2, result["distant"]
    assert np.mean(result["shoulder_near"][0]) > max(5, 2 * np.mean(result["shoulder_far"][0])), result
    assert result["shoulder_near"][1] < 2, result["shoulder_near"]
    assert np.mean(result["cast_on_wall"][0]) < -2 - result["cast_on_wall"][1], result["cast_on_wall"]
    return result


def save_benchmark_review(frames, output):
    output.mkdir(parents=True, exist_ok=True)
    font = ImageFont.truetype("segoeui.ttf", 19)

    def read(stem):
        path = next(path for ext in ("png", "tga") if (path := frames / f"{stem}.{ext}").is_file())
        with Image.open(path) as im:
            return im.convert("RGB")

    def panels(name, shots, crop=None):
        board = Image.new("RGB", (1080, 724), (18, 23, 28))
        draw = ImageDraw.Draw(board)
        for index, (stem, title) in enumerate(shots):
            im = read(stem)
            if crop:
                im = im.crop(crop)
            x, y = 540 * (index % 2), 362 * (index // 2)
            im.thumbnail((540, 331), Image.Resampling.LANCZOS)
            board.paste(im, (x + (540 - im.width) // 2, y + 29))
            draw.text((x + 10, y + 1), title, font=font)
        board.save(output / name, quality=94)

    panels("model-lamp-distance.jpg", [
        ("lamp-close-0", "Near fixture  /  lamp off"), ("lamp-close-1", "Near fixture  /  lamp on"),
        ("lamp-far-0", "96 units farther  /  lamp off"), ("lamp-far-1", "96 units farther  /  lamp on"),
    ], crop=(302, 315, 681, 559))
    panels("courtyard-wall-lighting.jpg", [
        ("wall-enhanced", "Full lighting"), ("wall-sun-only", "Sun on, lamps off"),
        ("wall-map-only", "Sun and lamps off"), ("wall-lightmap", "Lightmap view, sun and lamps off"),
    ])
    report = {}
    for name in ("enhanced", "sun-only", "map-only", "map-repeat", "lightmap"):
        image = np.asarray(read("wall-" + name), dtype=float)
        report[name] = dict(hotspot_rgb=image[244:272, 235:258].mean((0, 1)).round(2).tolist(),
                            adjacent_plaster_rgb=image[245:272, 129:156].mean((0, 1)).round(2).tolist())
    results = dict(lamps=check(frames), courtyard=report)
    (output / "fixture-review.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--frames", type=Path)
    source.add_argument("--renderer", type=Path)
    parser.add_argument("--review", type=Path, help="Save labeled native comparisons and measured RGB values")
    args = parser.parse_args()
    directory = args.frames
    if args.renderer:
        from daylight import capture_scene

        renderer = args.renderer.resolve()
        settings = dict(st_lightingMode=0, r_stSunMode=1, r_stSunHour=12, r_dynamiclight=1,
                        r_dlightMode=2 if renderer.name.startswith(("rd-vulkan", "rd-solar")) else 1,
                        r_stLampReach=4, r_stEmissionLight=1, r_stModelPixelLight=1, r_stLampShadows=1,
                        r_autoExposure=0, r_forceAutoExposure=0, cg_fov=90,
                        cg_thirdPersonCameraDamp=1, cg_thirdPersonTargetDamp=1,
                        model="ichigo_hollow_st/default", team_model="ichigo_hollow_st/default")
        _, directory = capture_scene(renderer, 0, commands(), settings=settings, samples=0, size=(960, 600))
    print(json.dumps(check(directory), indent=2))
    if args.review:
        save_benchmark_review(directory, args.review)

