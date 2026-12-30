"""Verify light passes through the openings in a Vulkan daylight shadow.

Build sun_court.py --grate first. This exercise changes only the alpha plane
of the grate. All three runs use the very same BSP, camera and baked light.
"""
import argparse
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

from PIL import Image, ImageChops
from daylight import capture_scene, scene_commands


def variant(source, dest, coverage):
    with ZipFile(source) as original, ZipFile(dest, "w", ZIP_DEFLATED) as result:
        for name in original.namelist():
            data = original.read(name)
            if name == "textures/stsolar/grate.tga" and coverage != "grate":
                data = bytearray(data)
                data[21::4] = bytes([255 if coverage == "solid" else 0]) * (64*64)
            result.writestr(name, data)


def capture(renderer, court, out, name):
    package = out / (name + ".pk3")
    variant(court, package, name)
    scene = scene_commands(True, "rd-vulkan", True)
    start = scene.index("screenshot_tga authored")
    commands = scene[:start] + [
        "set r_stSunMode 1", "set r_stSunHour 12", "set r_stShadowStrength 0",
        "wait 24", "screenshot_tga light", "wait 8", "set r_stShadowStrength 100",
        "wait 24", "screenshot_tga shadow", "wait 12", "echo ST_SOLAR_CAPTURE_DONE", "quit",
    ]
    run, images = capture_scene(renderer, 0, commands, packages={"zz_st_sun_court.pk3": package},
                                settings={"r_autoExposure": 0, "r_forceAutoExposure": 0})
    print(name, run, flush=True)
    frames = []
    for key in ("light", "shadow"):
        with Image.open(images / (key + ".tga")) as image:
            image.save(out / f"{name}-{key}.png")
            frames.append(image.convert("L"))
    ImageChops.subtract(*frames).save(out / (name + "-cast.png"))


def verify(out):
    # Compare the floor alone, below the camera and below the suspended mesh.
    # Select pixels that the solid shutter demonstrably shades. Both lit gaps
    # and dark metal bars must occur in that footprint in the perforated case.
    box = (35, 320, 605, 465)
    def values(name):
        with Image.open(out / (name + "-cast.png")) as image:
            return image.crop(box).tobytes()
    solid, grate, opened = (values(name) for name in ("solid","grate","open"))
    footprint = [(g-o)/(s-o) for s,g,o in zip(solid,grate,opened) if s-o >= 15]
    assert len(footprint) >= 600, f"No solid reference shadow on floor ({len(footprint)} pixels)"
    result = {"floor_pixels": len(footprint),
              "lit_through_openings": sum(k < 0.32 for k in footprint)/len(footprint),
              "in_bar_shadows": sum(k > 0.68 for k in footprint)/len(footprint)}
    assert min(result["lit_through_openings"],result["in_bar_shadows"]) > 0.08, result
    (out / "grate-report.json").write_text(json.dumps(result,indent=2)+"\n")
    print(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("court",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--single",choices=("grate","solid","open"))
    args = parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    for mode in ([args.single] if args.single else ["grate","solid","open"]):
        capture(args.renderer.resolve(),args.court.resolve(),args.out.resolve(),mode)
    if not args.single:
        verify(args.out)
