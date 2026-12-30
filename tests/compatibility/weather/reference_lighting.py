"""Measure native mp/ffa3 wall and fixture captures made with the same camera.

The blade pass uses setviewpos -755 -1069 0 0 with a player. The fixture
pass uses setviewpos 420 2016 256 180 in spectator mode. Each 720x480 image
is read directly from its run's frames folder. Each report checks the real
renderer, camera and executable, including the candidate DLL hash.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def frame(run, name):
    with Image.open(run / "frames" / (name + ".png")) as image:
        assert image.size == (720, 480), (run, image.size)
        return np.asarray(image.convert("RGB"), dtype=np.int16)


def report(run):
    data = json.loads((run / "report.json").read_text())
    assert len(data["cameras"]) == len(data["frames"]), run
    assert len({tuple(view) for view in data["cameras"]}) == 1, run
    return data


def check(before_blade, after_blade, before_lamp, after_lamp):
    reports = [report(folder) for folder in (before_blade, after_blade, before_lamp, after_lamp)]
    assert len({r["client_sha256"] for r in reports}) == len({r["renderer"] for r in reports}) == 1
    assert reports[0]["sha256"] == reports[2]["sha256"] != reports[1]["sha256"] == reports[3]["sha256"]
    assert reports[0]["cameras"][0] == reports[1]["cameras"][0] == ["-658 -1068 12", "359"]
    assert reports[2]["cameras"][0] == reports[3]["cameras"][0] == ["346 2016 293", "-180"]
    y, x = np.indices((480, 720))
    # Plaster below the dark trim on the right ramp. Exclude blade, actor, and floor.
    wall = (x >= 450) & (x < 660) & (y >= 369 - .43 * (x - 450)) & (y < 465)
    remote = (x >= 5) & (x < 245) & (y >= 30) & (y < 270)
    stats = {"backend": reports[1]["renderer"], "before": reports[0]["sha256"], "after": reports[1]["sha256"]}
    for color, sign in (("red", 1), ("cyan", -1)):
        results = []
        for run in (before_blade, after_blade):
            on = frame(run, color + "-on")
            delta = on - frame(run, color + "-off")
            hue = sign * (delta[:, :, 0] - .5 * (delta[:, :, 1] + delta[:, :, 2]))
            results.append({
                "colored_pixels": int((hue[wall] > 5).sum()),
                "mean_added_rgb": delta[wall].mean(axis=0).round(2).tolist(),
                "distant_change_p99": float(np.percentile(np.abs(delta[remote]), 99)),
                "white_wall_pixels": int(np.all(on[wall] == 255, axis=1).sum()),
            })
        old, new = results
        assert new["colored_pixels"] > 1.8 * old["colored_pixels"] > 0, (color, results)
        assert new["distant_change_p99"] <= 4 and new["white_wall_pixels"] == 0, (color, results)
        stats[color] = results
    # Cyan is sampled after automatic exposure has settled on the OpenGL backend.
    for name in ("cyan-map", "cyan-map-off"):
        difference = np.abs(frame(after_blade, name) - frame(before_blade, name))
        stats[name + "_wall_difference_p99"] = float(np.percentile(difference[wall], 99))
        assert stats[name + "_wall_difference_p99"] <= 2, (name, stats)

    bounds = {"lens": (55, 267, 69, 272), "plaster": (85, 214, 95, 226),
              "violet": (140, 22, 159, 43), "warm": (556, 44, 575, 75)}
    for run, key in ((before_lamp, "fixture_before"), (after_lamp, "fixture_after")):
        stats[key] = {}
        for hour in ("map", "afternoon", "midnight"):
            image = frame(run, hour)
            stats[key][hour] = {
                name: image[y0:y1, x0:x1].mean(axis=(0, 1)).round(1).tolist()
                for name, (x0, y0, x1, y1) in bounds.items()
            }
    old, new = stats["fixture_before"], stats["fixture_after"]
    assert min(new["midnight"]["lens"]) > max(old["midnight"]["lens"]) + 40
    assert max(new["midnight"]["lens"]) - min(new["midnight"]["lens"]) < 10
    for region in ("plaster", "violet", "warm"):
        assert np.allclose(old["midnight"][region], new["midnight"][region], atol=2)
        assert np.allclose(old["map"][region], new["map"][region], atol=2)
    assert sum(new["midnight"]["plaster"]) < .7 * sum(new["map"]["plaster"])
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("before_blade", "after_blade", "before_lamp", "after_lamp"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = json.dumps(check(args.before_blade, args.after_blade, args.before_lamp, args.after_lamp), indent=2)
    if args.output:
        args.output.write_text(result + "\n")
    print(result)
