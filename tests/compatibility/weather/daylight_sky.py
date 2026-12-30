"""Reproduce the overlapping suns in the stock Tatooine sky on a private desktop."""
import argparse
import hashlib
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from PIL import Image, ImageChops, ImageDraw, ImageStat

from daylight import capture_scene


def replacement_sky(path):
    # Same virtual filename and dimensions as the retail face. Its bright
    # authored marking must survive Fixed and Cycle when a mod replaces it.
    face = Image.new("RGB", (1024, 1024), (77, 118, 152))
    mark = ImageDraw.Draw(face)
    mark.ellipse((520, 459, 642, 581), fill=(234, 96, 63))
    mark.rectangle((540, 501, 622, 539), fill=(30, 50, 28))
    image = io.BytesIO()
    face.save(image, format="JPEG", quality=94)
    with ZipFile(path, "w") as package:
        package.writestr("textures/skies/desert_up.jpg", image.getvalue())


def commands():
    start = [
        "set g_gametype 0", "set g_spawnInvulnerability 0", "set bot_minplayers 0",
        "set con_notifytime 0", "set fixedtime 16", "devmap mp/ffa3", "wait 90", "team free",
        "wait 25", "forcechanged", "devmap mp/ffa3", "wait 90", "team free", "wait 30",
        "team spectator", "wait 12", "setviewpos 728 1424 40 270", "wait 180",
        "set cl_pitchspeed 100", "+lookup", "wait 150", "-lookup", "wait 10", "st_activeRenderer",
    ]
    for name, mode, hour in (("map", 0, 12), ("fixed", 1, 12), ("cycle", 2, 12),
                             ("night", 1, 0), ("restored", 0, 12)):
        start.extend([f"set r_stSunMode {mode}", f"set r_stSunHour {hour}", "wait 15",
                      f"screenshot_tga {name}", "wait 6"])
    return start + ["wait 100", "echo ST_SOLAR_CAPTURE_DONE", "quit"]


def white_pixels(image):
    red, green, blue = image.split()
    darkest_channel = ImageChops.darker(red, ImageChops.darker(green, blue))
    return sum(darkest_channel.histogram()[236:])


def check(renderer, out, reference, custom):
    out.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out) as scratch:
        packages = {}
        if custom:
            package = Path(scratch) / "zzzz_solar_replacement.pk3"
            replacement_sky(package)
            packages[package.name] = package
        # Native bloom and multisampling reproduce the reported white silhouette.
        # Disable bloom for the custom-art control to isolate the source image.
        settings = dict(r_stWeather=0, r_stFogDensity=17.6, r_stShadowStrength=48,
                        r_autoExposure=0, r_forceAutoExposure=0, r_gamma=1.01,
                        r_dynamicGlow=1, r_bloom=int(not custom), r_bloom_threshold=.65,
                        r_bloom_intensity=.15)
        run, shots = capture_scene(renderer, 0, commands(), packages=packages, settings=settings, samples=8)

    report = {"renderer": renderer.name, "sha256": hashlib.sha256(renderer.read_bytes()).hexdigest(),
              "run": str(run), "custom_face": custom, "frames": {}}
    for name in ("map", "fixed", "cycle", "night", "restored"):
        with Image.open(shots / (name + ".tga")) as shot:
            frame = shot.convert("RGB")
        frame.save(out / (name + ".png"))
        patch = frame.crop((241, 220, 408, 362))
        values = {"painted_sun_luma": ImageStat.Stat(patch.convert("L")).mean[0],
                  "painted_sun_white_pixels": white_pixels(patch),
                  "moving_sun_core_pixels": white_pixels(frame.crop((292, 389, 348, 441)))}
        if reference:
            with Image.open(reference / (name + ".png")) as old:
                values["reference_identical"] = not ImageChops.difference(frame, old.convert("RGB")).getbbox()
        report["frames"][name] = values
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    if reference:
        frames = report["frames"]
        assert all(frames[name]["reference_identical"] for name in ("map", "restored")), report
        if custom:
            assert all(row["reference_identical"] for row in frames.values()), report
        else:
            old = json.loads((reference / "report.json").read_text())["frames"]
            for name in ("fixed", "cycle"):
                assert old[name]["painted_sun_luma"] > frames[name]["painted_sun_luma"] + 4, report
                if renderer.name.startswith("rd-vulkan"):
                    assert old[name]["painted_sun_white_pixels"] > 1000, report
                    assert frames[name]["painted_sun_white_pixels"] == 0, report
                    assert frames[name]["moving_sun_core_pixels"] > 40, report
            assert frames["night"]["moving_sun_core_pixels"] == 0, report
    print(out / "report.json", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--reference", type=Path, help="Output of the same check using the prior 1.21 renderer")
    parser.add_argument("--custom", action="store_true", help="Use a replacement sky with the same filename")
    args = parser.parse_args()
    check(args.renderer.resolve(), args.out.resolve(), args.reference, args.custom)
