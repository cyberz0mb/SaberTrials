"""Exercise normal Vulkan map startup and re-entry with a private copy of a Windows profile."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import tempfile

from private_desktop import run_private


ROOT = Path(__file__).resolve().parents[2]


def settings_hashes(profile):
    files = (p for folder in ("base", "SaberTrials") for p in (profile / folder).glob("*"))
    return {p.relative_to(profile): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in files if p.is_file() and p.suffix.lower() in (".cfg", ".txt")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", type=Path, default=Path(os.environ["LOCALAPPDATA"]) / "SaberTrials")
    parser.add_argument("--engine", type=Path, default=ROOT / "client/SaberTrials.x86_64.exe")
    parser.add_argument("--scratch", type=Path, required=True, help="Directory for the temporary profile and GPU cache")
    args = parser.parse_args()
    engine = args.engine.resolve()
    original = args.profile.resolve()
    settings = original / "SaberTrials/openjk.cfg"
    if not re.search(r'^seta\s+cl_renderer\s+"rd-vulkan"', settings.read_text(errors="replace"), re.M | re.I):
        parser.error("Choose a profile with Vulkan selected")

    before = settings_hashes(original)
    scratch = args.scratch.resolve()
    scratch.mkdir(exist_ok=True, parents=True)
    cache = scratch / "gpu-cache"
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vulkan-map-", dir=scratch) as directory:
        local = Path(directory)
        profile = local / "SaberTrials"
        for name in before:
            target = profile / name
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(original / name, target)
        assert settings_hashes(profile) == before
        game = profile / "SaberTrials"
        (game / "map-check.cfg").write_text("\n".join((
            "wait 65", "vid_restart", "wait 100", "vid_restart", "wait 100",
            "map mp/ffa3", "wait 180", "viewpos", "disconnect", "wait 100",
            "map mp/ffa3", "wait 180", "viewpos", "st_activeRenderer",
            "echo ST_SAVED_PROFILE_MAP_COMPLETE", "wait 10", "quit", "",
        )))
        command = [engine, "+set", "fs_basepath", ROOT.parent, "+set", "fs_homepath", profile,
                   "+set", "fs_game", "SaberTrials", "+set", "sv_pure", "0", "+set", "logfile", "2",
                   "+set", "net_ip", "127.0.0.1", "+set", "net_port", "0", "+set", "sv_public", "0",
                   "+set", "st_discord", "0", "+exec", "map-check.cfg"]
        environment = {"LOCALAPPDATA": str(local), "TEMP": str(local), "TMP": str(local),
                       "__GL_SHADER_DISK_CACHE_PATH": str(cache), "SDL_AUDIODRIVER": "dummy"}
        try:
            code = run_private(command, ROOT.parent, environment, 180)
        finally:
            assert settings_hashes(original) == before, "Original profile changed during the test"
        log = re.sub(r"\^[0-9]", "", (game / "qconsole.log").read_text(errors="replace"))
        positions = re.findall(r"maps/mp/ffa3\.bsp \(-?\d+ -?\d+ -?\d+\)", log)
        assert code == 0, f"Client exited with {code:#x}"
        assert "ST_SAVED_PROFILE_MAP_COMPLETE" in log and len(positions) == 2
        assert re.search(r'st_activeRenderer[^\n]*"rd-vulkan"', log, re.I)
    print("Saved Vulkan settings passed two display restarts and two normal map loads.")


if __name__ == "__main__":
    main()
