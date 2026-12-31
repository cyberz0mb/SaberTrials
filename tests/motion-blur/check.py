"""Run the motion blur on a real Vulkan device, with validation, over a small test picture.

  python3 tests/motion-blur/check.py <extracted SaberTrials-Windows-source/Source>

The Source folder may be untouched or already have motion blur. It isn't changed. Needs g++,
glslangValidator, the Vulkan loader and headers, and VK_LAYER_KHRONOS_validation. A software
device (Mesa lavapipe) is enough.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODULE = HERE.parents[1] / "development-source/motion-blur"


def merge(source, tree):
    """Copy the overlays over OpenJK's source, whatever the case of their names."""
    known = {p.relative_to(tree).as_posix().lower(): p for p in tree.rglob("*")}
    for path in sorted(source.rglob("*")):
        name = path.relative_to(source).as_posix()
        target = known.get(name.lower())
        if target is None:
            parent = path.relative_to(source).parent.as_posix().lower()
            target = (known[parent] if parent != "." else tree) / path.name
            known[name.lower()] = target
        if path.is_dir():
            target.mkdir(exist_ok=True)
        else:
            shutil.copyfile(path, target)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    source = Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        with zipfile.ZipFile(source / "dependencies/OpenJK-Windows-source.zip") as z:
            wanted = [n for n in z.namelist() if n.split("/", 1)[-1].startswith(("codemp/", "shared/", "lib/"))]
            z.extractall(tmp, wanted)
        tree = next(tmp.glob("OpenJK-*"))
        merge(source / "overlays/renderer", tree)
        renderer = tree / "codemp/rd-vulkan"
        for path in MODULE.glob("*.inc"):
            shutil.copyfile(path, renderer / path.name)
        header = tmp / "gamma_vs.inc"
        subprocess.run(["glslangValidator", "-V", "--vn", "gammaVertex", "-o", header, renderer / "shaders/glsl/gamma.vert"],
                       check=True, stdout=subprocess.DEVNULL)
        header.write_text(header.read_text().replace("#pragma once", ""))
        folders = [tmp] + [tree / d for d in ("codemp", "shared", "codemp/rd-vulkan", "codemp/rd-vulkan/vulkan",
                                              "lib/gsl-lite/include", "lib/minizip/include", "lib")]
        shared = [next((tree / "shared/qcommon").glob(f"{name}.c*")) for name in ("q_math", "q_string")]
        subprocess.run(["g++", "-std=c++17", "-w", "-O1", '-DARCH_STRING="x86_64"', *[f"-I{d}" for d in folders],
                        HERE / "motion_blur.cpp", *shared, "-lvulkan", "-o", tmp / "check"], check=True)
        return subprocess.run([tmp / "check"], env=os.environ).returncode


if __name__ == "__main__":
    sys.exit(main())
