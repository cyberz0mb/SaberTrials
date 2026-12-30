"""Measure native cast-shadow transitions and assemble the matched camera views."""
from argparse import ArgumentParser
import json
from pathlib import Path
from statistics import median

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat


def load(directory, name, mode="L"):
    with Image.open(directory / (name + ".png")) as image:
        return image.convert(mode)


def cast(directory, name, off="0", on="100"):
    return ImageChops.subtract(load(directory, name + "-" + off), load(directory, name + "-" + on))


def transition(shadow, columns):
    # Follow the upper edge of the stationary pillar's shadow. Subtract the
    # scanline background so an exposure change cannot count as a softer edge.
    samples = []
    for x in columns:
        profile = [shadow.getpixel((x, y)) for y in range(340, 462)]
        floor, peak = min(profile), max(profile)
        contrast = peak - floor
        if contrast < 5:
            continue

        def crossing(fraction):
            target = floor + fraction * contrast
            for i in range(1, len(profile)):
                if profile[i - 1] < target <= profile[i]:
                    return i - 1 + (target - profile[i - 1]) / (profile[i] - profile[i - 1])
            raise ValueError((x, target))

        samples.append(crossing(.8) - crossing(.2))
    return round(median(samples), 2)


def measure(before, after, before_poses, after_poses):
    def metrics(frames, poses):
        pillar = cast(frames, "pillar-afternoon")
        wall = cast(poses, "wall", "off", "on").crop((259, 312, 288, 388))
        fraction = sum(wall.histogram()[4:]) / (wall.width * wall.height)
        ground = cast(poses, "ground", "off", "on").crop((352, 305, 549, 378))
        return {
            "pillar_near_edge_20_to_80_px": transition(pillar, range(370, 395)),
            "pillar_far_edge_20_to_80_px": transition(pillar, range(530, 596)),
            "unoccluded_floor_mean_luma_loss": round(ImageStat.Stat(pillar.crop((44, 349, 124, 418))).mean[0], 2),
            "wall_shadow_pixels_over_3_luma": sum(wall.histogram()[4:]),
            "wall_shadow_fraction": round(fraction, 4),
            "ground_shadow_peak_luma_loss": ground.getextrema()[1],
        }

    report = {"before": metrics(before, before_poses), "after": metrics(after, after_poses)}
    world = ImageChops.difference(load(before, "map", "RGB"), load(after, "map", "RGB"))
    # The live player's animated body and the moving saber cross the centre.
    # The two outer strips cover the stationary floor, pillar and sky.
    report["authored_map_stationary_pixels"] = 480 * (244 + 170)
    report["authored_map_stationary_identical"] = all(
        world.crop(box).getbbox() is None for box in ((0, 0, 244, 480), (470, 0, 640, 480)))
    for name in ("pillar-morning-0", "pillar-afternoon-0"):
        d = ImageChops.difference(load(before, name, "RGB"), load(after, name, "RGB"))
        report[name + "_identical"] = d.getbbox() is None
    return report


def board(root, out):
    labels = (("vulkan-poses-before", "ground-on", "Vulkan before"),
              ("vulkan-poses-final", "ground-on", "Vulkan with posed shadows"),
              ("vulkan-poses-final", "airborne", "Vulkan during a jump"),
              ("rend2-poses-before", "ground-on", "Rend2 before"),
              ("rend2-poses-final", "ground-on", "Rend2 with filtered shadows"),
              ("rend2-poses-final", "wall-on", "Rend2 on the pillar face"))
    canvas = Image.new("RGB", (1200, 652), (24, 27, 32))
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default(size=16)
    for i, (folder, frame, label) in enumerate(labels):
        x, y = i % 3 * 400, i // 3 * 326
        shot = load(root / folder, frame, "RGB")
        canvas.paste(shot.resize((400, 300), Image.Resampling.LANCZOS), (x, y))
        draw.text((x + 8, y + 304), label, font=font, fill="white")
    canvas.save(out, quality=94)


def architectural_board(root, result):
    canvas = Image.new("RGB", (1000, 536), (24, 27, 32))
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default(size=15)
    for row, renderer in enumerate(("vulkan", "rend2")):
        for col, (folder, label) in enumerate((("matched-before", "Before"), ("final", "After"))):
            shot = load(root / f"{renderer}-{folder}", "pillar-afternoon-100", "RGB")
            # Each pair uses the same native crop and scale; neither image receives
            # a contrast adjustment, including Rend2's previously darkened floor.
            panel = shot.crop((260, 291, 640, 468)).resize((500, 233), Image.Resampling.LANCZOS)
            x, y = col * 500, row * 268
            canvas.paste(panel, (x, y))
            state = result[renderer][label.lower()]
            draw.text((x + 10, y + 243), f"{renderer.title()}  |  {label}  |  Far edge "
                      f"{state['pillar_far_edge_20_to_80_px']:.2f} native pixels",
                      font=font, fill="white")
    canvas.save(root / "architectural-shadow-comparison.jpg", quality=95)


def main(root):
    result = {}
    for name in ("vulkan", "rend2"):
        groups = [root / f"{name}-{suffix}" for suffix in
                  ("matched-before", "final", "poses-before", "poses-final")]
        stats = measure(*groups)
        stats["sha256"] = json.loads((groups[1] / "capture.json").read_text())["sha256"]
        for key in ("pillar-morning-0_identical", "pillar-afternoon-0_identical", "authored_map_stationary_identical"):
            assert stats[key], (name, key)
        assert stats["after"]["unoccluded_floor_mean_luma_loss"] < .1, (name, stats)
        assert stats["after"]["pillar_far_edge_20_to_80_px"] > stats["before"]["pillar_far_edge_20_to_80_px"], (name, stats)
        assert stats["after"]["wall_shadow_pixels_over_3_luma"] > 100, (name, stats)
        result[name] = stats
    board(root, root / "shadow-comparison.jpg")
    architectural_board(root, result)
    (root / "shadow-verification.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    main(parser.parse_args().results)
