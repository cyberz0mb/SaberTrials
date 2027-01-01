"""Draw smoke and flashes, and take screenshot_max pictures, in a small test room. It uses the
real Vulkan renderer, with validation.

  python3 tests/soft-effects/check.py <extracted SaberTrials-Windows-source/Source> [folder for the pictures]

The Source folder may be untouched or already have both features. It isn't changed. The whole
renderer is built for Linux, which can take a few minutes. Needs g++, libjpeg, libpng and zlib with
their headers, the Vulkan loader, and VK_LAYER_KHRONOS_validation. A software device that has
VK_EXT_headless_surface (Mesa lavapipe) is enough; no window or game files are used.
"""
import os
import subprocess
import sys
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path[:0] = [str(REPO / "development-source/soft-effects"), str(REPO / "development-source/max-screenshot"), str(REPO / "tests/motion-blur")]
import max_screenshot  # noqa: E402
import soft_effects  # noqa: E402
from check import merge  # noqa: E402  (tests/motion-blur/check.py)

SHARED = ["codemp/ghoul2/G2_gore.cpp", "codemp/qcommon/matcomp.cpp", "codemp/qcommon/q_shared.cpp",
          "shared/qcommon/q_color.c", "shared/qcommon/q_math.c", "shared/qcommon/q_string.c",
          *(f"codemp/rd-common/tr_{n}.cpp" for n in ("font", "image_load", "image_jpg", "image_tga", "image_png", "noise"))]


def build(source, tmp):
    """Build the renderer and the program that drives it. Returns both."""
    with zipfile.ZipFile(source / "dependencies/OpenJK-Windows-source.zip") as z:
        z.extractall(tmp, [n for n in z.namelist() if n.split("/", 1)[-1].startswith(("codemp/", "shared/", "lib/"))])
    tree = next(tmp.glob("OpenJK-*"))
    for overlay in ("engine", "renderer"):
        merge(source / "overlays" / overlay, tree)
    renderer = tree / "codemp/rd-vulkan"
    soft_effects.stage(renderer)
    max_screenshot.stage(renderer)
    # the sources were written on Windows, where the case of a name doesn't matter
    for path in list(renderer.iterdir()):
        for name in {path.name.replace("g2_", "G2_").replace("worldeffects", "WorldEffects"), path.name.lower()}:
            if not (path.parent / name).exists():
                (path.parent / name).symlink_to(path)
    known = {p.relative_to(tree).as_posix().lower(): p for p in tree.rglob("*.c*")}
    sources = [known[name.lower()] for name in SHARED]
    sources += [p for p in renderer.glob("*.cpp") if not p.is_symlink() and p.name != "tr_terrain.cpp"]
    flags = ["-w", "-msse2", "-fPIC", '-DARCH_STRING="x86_64"', "-DFINAL_BUILD",
             *(f"-I{tree / d}" for d in ("codemp", "shared", "codemp/rd-vulkan", "codemp/rd-vulkan/vulkan",
                                         "lib/gsl-lite/include", "lib/minizip/include", "lib"))]

    def compile_one(job):
        path, out = job
        language = ["gcc"] if path.suffix == ".c" else ["g++", "-std=c++17"]
        subprocess.run([*language, *flags, "-O1", "-DNDEBUG", "-fvisibility=hidden", "-c", path, "-o", out], check=True)
        return out

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        objects = list(pool.map(compile_one, [(p, tmp / f"{i}.o") for i, p in enumerate(sources)]))
    library = tmp / "renderer.so"
    subprocess.run(["g++", "-shared", *objects, "-ljpeg", "-lpng", "-lz", "-o", library], check=True)
    program = tmp / "check"
    subprocess.run(["g++", "-std=c++17", "-O1", *flags, HERE / "soft_effects.cpp",
                    *(known[f"shared/qcommon/q_{n}.c"] for n in ("color", "math", "string")), "-ldl", "-lpng", "-o", program], check=True)
    return library, program


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    environment = {**os.environ, "VK_INSTANCE_LAYERS": "VK_LAYER_KHRONOS_validation"}
    good = True
    with tempfile.TemporaryDirectory() as tmp:
        library, program = build(Path(sys.argv[1]), Path(tmp))

        def draw(job):
            samples, *more = job
            command = [program, library, samples, "r_fbo", "1", "r_DynamicGlow", "1", *more]
            if len(sys.argv) == 3:
                command += ["folder", sys.argv[2]]
            return subprocess.run(command, env=environment, capture_output=True, text=True)

        jobs = [("0",), ("4",), ("0", "max", "1"), ("4", "max", "1")]
        with ThreadPoolExecutor(2) as pool:
            for job, run in zip(jobs, pool.map(draw, jobs)):
                print("screenshot_max," if "max" in job else "Soft effects,", f"{job[0]}x MSAA" if job[0] != "0" else "no MSAA")
                print(run.stdout, flush=True)
                good &= run.returncode == 0 and "done" in run.stdout and "validation" not in (run.stdout + run.stderr).lower()
    print("PASSED" if good else "FAILED")
    return not good


if __name__ == "__main__":
    sys.exit(main())
