"""Build the standalone Windows 1.21 weather playtest overlay from verified binaries."""
import argparse
import hashlib
import os
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
PACK_FILES = ROOT / "development-source" / "weather" / "playtest"
PACKAGE_ROOT = "SaberTrials-Weather-Preview"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def components(build):
    actors = build / "actors"
    surface = build / "surface" / "candidate"
    client = build / "private-build"
    cache = (client / "CMakeCache.txt").read_text()
    if "ST_PRIVATE_WEATHER_TESTING:BOOL=ON" not in cache.splitlines():
        raise ValueError("The legacy playtest needs a private weather client.")
    return {
        "SaberTrials.x86_64.exe": client / "Release/openjk.x86_64.exe",
        "rd-vulkan_x86_64.dll": surface / "rd-vulkan/build/Release/rd-vulkan_x86_64.dll",
        "rd-rend2_x86_64.dll": surface / "rd-rend2/build/Release/rd-rend2_x86_64.dll",
        "rd-vanilla_x86_64.dll": actors / "vanilla-build/Release/rd-vanilla_x86_64.dll",
        "SaberTrialsUI.x86_64.dll": actors / "ui-build/Release/uix86_64.dll",
        "modules/cgamex86_64.dll": actors / "trials-build/Release/cgamex86_64.dll",
        "stock/cgamex86_64.dll": actors / "base-build/Release/cgamex86_64.dll",
        "ja-compat/cgamex86_64.dll": actors / "ja-build/Release/cgamex86_64.dll",
        "Import-PrivateWeatherPlayer.exe": build / "private-pair-operator/Import-PrivateWeatherPlayer.exe",
        "source/Import-PrivateWeatherPlayer.cs": build / "private-pair-operator/Import-PrivateWeatherPlayer.cs",
        "Launch Weather Preview.cmd": PACK_FILES / "Launch Weather Preview.cmd",
        "READ ME FIRST.txt": PACK_FILES / "READ ME FIRST.txt",
        "LICENSE.txt": ROOT / "LICENSE.txt",
    }


def package(build, output):
    files = components(build)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False, suffix=".zip") as temporary:
        staged = Path(temporary.name)
    try:
        hashes = {}
        with ZipFile(staged, "w", ZIP_DEFLATED, compresslevel=7) as archive:
            for name, source in files.items():
                data = source.read_bytes()
                if not data or (name.endswith((".dll", ".exe")) and not data.startswith(b"MZ")):
                    raise ValueError(f"Invalid playtest file: {source}")
                if name.endswith((".cmd", ".txt")):
                    data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
                hashes[name] = digest(data)
                archive.writestr(f"{PACKAGE_ROOT}/{name}", data)
            receipt = "".join(f"{value}  {name}\n" for name, value in sorted(hashes.items()))
            archive.writestr(f"{PACKAGE_ROOT}/SHA256SUMS.txt", receipt)
        with ZipFile(staged) as archive:
            assert archive.testzip() is None
            assert len(archive.namelist()) == len(files) + 1
            for name, expected in hashes.items():
                assert digest(archive.read(f"{PACKAGE_ROOT}/{name}")) == expected
        os.replace(staged, output)
    finally:
        staged.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=Path, help="Compiled weather preview directory")
    parser.add_argument("--output", required=True, type=Path, help="Destination ZIP")
    args = parser.parse_args()
    package(args.build.resolve(), args.output.resolve())
    print(f"Verified {args.output.name} ({args.output.stat().st_size:,} bytes)")
