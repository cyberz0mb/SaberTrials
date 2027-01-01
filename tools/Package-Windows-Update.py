"""Wrap an edition-independent, verified Windows Fix in an in-place installer."""
import argparse
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

import windows_launchers

ROOT = windows_launchers.ROOT
ASSET = "SaberTrials-Windows-Update.exe"
ENGINE = "SaberTrials/client/SaberTrials.x86_64.exe"


def version(text):
    if not re.fullmatch(r"[0-9]+(?:\.[0-9]+){1,3}", text):
        raise argparse.ArgumentTypeError("Use the numeric release version.")
    return text


def build(fix, target, supported, output, compiler):
    if any(tuple(map(int, v.split("."))) >= tuple(map(int, target.split("."))) for v in supported):
        raise ValueError("The update must advance each supported version")
    launch = windows_launchers.build()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temporary:
        stage = Path(temporary).resolve()
        files = {}
        with ZipFile(fix) as archive:
            seen = set()
            for entry in archive.infolist():
                if entry.is_dir():
                    continue
                name = entry.filename
                parts = name.split("/")
                if (not (name in windows_launchers.NAMES or parts[0] == "SaberTrials" and len(parts) > 1)
                        or any(not p or p in (".", "..") or p.endswith((".", " "))
                               or re.search(r'[\x00-\x1f\\:<>"|?*{}]', p) for p in parts)
                        or name.casefold() in seen):
                    raise ValueError(f"Unexpected Fix entry {name!r}")
                seen.add(name.casefold())
                dest = stage.joinpath(*parts)
                dest.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(entry) as source, dest.open("xb") as sink:
                    shutil.copyfileobj(source, sink)
                files[name] = dest
        if ("Saber Trials Windows beta-" + target + "\n").encode() not in files[ENGINE].read_bytes():
            raise ValueError("The engine inside this Fix has a different release label")
        # Older patches predate startup updates. Retain the update-enabled launcher after applying one.
        files.update({key: path for key, path in launch.items() if key != windows_launchers.NAMES[1]})
        files["SaberTrials/SaberTrials.cmd"] = ROOT / "templates/windows/SaberTrials.cmd"
        files["SaberTrials/tools/launchers/SaberTrials.cmd"] = ROOT / "tools/launchers/SaberTrials.cmd"
        lines = []
        for name, path in sorted(files.items()):
            dest = Path(name)
            # Unpack beside the game. UpdateFiles.cs swaps these in and keeps existing .cfg settings.
            flags = "ignoreversion"
            directory = "{app}\\SaberTrials\\.update\\new"
            if dest.parent != Path("."):
                directory += "\\" + str(dest.parent)
            lines.append(f'Source: "{path}"; DestDir: "{directory}"; DestName: "{dest.name}"; Flags: {flags}')
        manifest = stage / "files.iss"
        manifest.write_text("\n".join(lines), encoding="utf-8-sig")
        subprocess.run([compiler, "/Q", "/DTargetVersion=" + target, "/DSourceVersions=" + ",".join(supported),
                        f"/DBrandIcon={ROOT / 'assets/branding/SaberTrials.ico'}", f"/DFileList={manifest}",
                        "/O" + str(stage / "out"), ROOT / "templates/windows/update.iss"], check=True)
        os.replace(stage / "out" / ASSET, output / ASSET)
        bootstrap = stage / "SaberTrials-Launcher-Update.zip"
        with ZipFile(bootstrap, "w", ZIP_DEFLATED) as archive:
            for name in (windows_launchers.NAMES[0], "SaberTrials/client/SaberTrialsUpdate.exe",
                         "SaberTrials/SaberTrials.cmd", "SaberTrials/tools/launchers/SaberTrials.cmd"):
                archive.write(files[name], name)
            archive.write(ROOT / "docs/Launcher-Updates.md", "SaberTrials/docs/Launcher-Updates.md")
            archive.write(ROOT / "LICENSE.txt", "SaberTrials/docs/Launcher-LICENSE.txt")
        sources = stage / "SaberTrials-Launcher-Source.zip"
        with ZipFile(sources, "w", ZIP_DEFLATED) as archive:
            for name in ("tools/windows_launchers.py", "tools/Package-Windows-Update.py",
                         "templates/windows/SaberTrials.cmd", "tools/launchers/SaberTrials.cmd",
                         "templates/windows/update.iss", "LICENSE.txt", "docs/Launcher-Updates.md",
                         "assets/branding/SaberTrials.ico", "tests/packaging/startup_update.py",
                         "tests/vulkan-native/private_desktop.py", "tests/update-prompt/CMakeLists.txt",
                         "tests/update-prompt/core.cpp", "tests/update-prompt/stand_in_game.cpp",
                         "tests/update-prompt/UpdateFilesTest.cs", "tools/Check-Release-Update.py",
                         *(f"development-source/update-prompt/{file}" for file in
                           ("st_update_core.h", "update_link.h", "update_link.cpp"))):
                archive.write(ROOT / name, name)
            for name in ("CMakeLists.txt", "launcher.cpp", "launcher.rc", "Update.cs", "UpdateFiles.cs"):
                path = ROOT / "development-source/windows-launchers" / name
                archive.write(path, path.relative_to(ROOT).as_posix())
        for path in (bootstrap, sources):
            with ZipFile(path) as archive:
                if archive.testzip():
                    raise ValueError(f"{path.name} failed verification")
            os.replace(path, output / path.name)
    print(f"Release asset label: Windows update from {', '.join(supported)}")
    print("Players are only offered the update with exactly that label. After publishing, run tools/Check-Release-Update.py.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fix", type=Path, required=True)
    parser.add_argument("--version", type=version, required=True)
    parser.add_argument("--from-version", type=version, action="append", required=True)
    parser.add_argument("--compiler", default="ISCC.exe")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    build(args.fix, args.version, args.from_version, args.output, args.compiler)
