"""Stage the beta host from the released tournament sources for a Linux build."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import zipfile
from rcon_menu import stage_server

ROOT = Path(__file__).resolve().parents[1]


def stage(previous, work):
    source = work / "source"
    source.mkdir(parents=True)
    member = "source/SaberTrials-Linux-Source-beta-1.12.tar.gz"
    with zipfile.ZipFile(previous) as archive:
        checksums = dict(line.split("  ", 1)[::-1] for line in
                         archive.read("SHA256SUMS.txt").decode().splitlines())
        with archive.open(member) as raw:
            if hashlib.file_digest(raw, "sha256").hexdigest() != checksums[member]:
                raise ValueError("Tournament source checksum mismatch")
        with archive.open(member) as raw, tarfile.open(fileobj=raw, mode="r|gz") as tar:
            tar.extractall(source, filter="data")
    engine = source / "engine"
    for patch in ("staff/patches/02-native-guard.patch", "linux-beta/released-styles.patch"):
        subprocess.run(["git", "apply", "--no-index", "--ignore-space-change",
                        ROOT / "development-source" / patch], cwd=engine, check=True,
                       env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(source.resolve())))
    # Git for Windows can restore CRLF on these tracked headers and game files.
    stage_server(engine)
    from stage_weather_efx import linux_server as stage_weather
    stage_weather(engine)
    # Keep the staged inputs byte-identical to the Linux compiler's sources.
    for name in ("game/bg_st_hybrid.inc", "game/g_st_hybrid.inc", "game/st_hybrid.c",
                 "game/st_hybrid.h", "game/st_hybrid_anims.h", "qcommon/qcommon.h", "server/server.h"):
        path = engine / "codemp" / name
        path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
    header = "codemp/server/st_guard_traffic.h"
    shutil.copyfile(ROOT / "development-source/staff" / header, engine / header)
    shutil.copyfile(engine / header, source / "development-source/staff" / header)
    shutil.copyfile(ROOT / "tests/linux/released_styles.c", source / "tests/linux/released_styles.c")
    for name in ("services/__init__.py", "services/guard_watch.py", "services/guard.py",
                 "tests/test_guard.py", "tests/test_guard_watch.py"):
        path = source / name
        path.parent.mkdir(exist_ok=True)
        shutil.copyfile(ROOT / name, path)
    with (source / "build.sh").open("a", encoding="utf-8", newline="\n") as script:
        script.write("""
game=engine/codemp/game
cc -std=c99 -I"$game" tests/linux/released_styles.c "$game/st_hybrid.c" -o dist/linux-evidence/released-styles
dist/linux-evidence/released-styles
c++ -std=c++11 tests/guard-native/traffic.cpp -o dist/linux-evidence/guard-policy
dist/linux-evidence/guard-policy
python3 -m unittest discover -s tests -p 'test_guard*.py'
""")
    with tarfile.open(work / "source.tar.gz", "w:gz", compresslevel=3) as tar:
        for path in sorted(source.rglob("*")):
            if path.is_file():
                tar.add(path, arcname=path.relative_to(source).as_posix(), recursive=False)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("previous", type=Path)
    parser.add_argument("work", type=Path, help="A new staging directory")
    args = parser.parse_args()
    stage(args.previous, args.work)
