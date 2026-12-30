"""Refresh the regular beta editions from the previous distributed packages."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

import beta_fixes
import beta_release

ROOT = beta_release.ROOT
VERSION = beta_release.VERSION
MOD = "SaberTrials/"
PLAYER_GUIDE = "docs/Weather-and-Effects.md"
ADMIN_GUIDE = "docs/ADMIN_COMMANDS.md"
# A host references these PK3s by checksum. Reusing the old Linux copies
# drops the Green and Purple rows even when the module supports both.
SHARED_ANIMATIONS = (
    "z_sabertrials_combat_controls.pk3",
    "zz_sabertrials_styles_v1.pk3",
    "zzz_sabertrials_hybrid_v1.pk3",
)

# The native Play menu binds named items from these menus. Ship the matching
# loose and packaged copies, including the character stage used by Main/Profile.
WINDOWS_MENUS = (
    "ui/assets/sabertrials/main/starwars.png",
    "ui/jamp/main.menu", "ui/jamp/multiplayer.menu",
    "ui/jamp/joinserver.menu", "ui/jamp/rules.menu",
    "zzzzzzzz_sabertrials_main.pk3",
    "zzzzzzzzzzzzzzzz_sabertrials_tournament_lobby.pk3",
    "zzzzzzzzzzzzzzzzzz_sabertrials_interface_audit.pk3",
)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def readme(data, previous, linux=False):
    old = previous.removeprefix("beta-")
    new = VERSION.removeprefix("beta-")
    text = data.decode("utf-8-sig").replace("\r", "")
    text = text.replace(previous, VERSION).replace("beta " + old, "beta " + new)
    header, body = text.split("\n\n", 1)
    if linux:
        body = body[body.index("See Host-Playtest.md"):]
        note = (f"Install the dedicated engine and gameplay module together. Players using the {new} client "
                "can invite one another under Setup > Network > Shared weather.\n"
                "To offer rain from the server console, enter sv_stWeatherType 4 and sv_stWeatherSync 1. "
                "Select Server weather in the client to follow it. See upload/SaberTrials/docs/Weather-and-Effects.md.")
    else:
        note = ("Start this beta from the usual Saber Trials launcher. Use Setup > Network > Shared weather "
                "to find a player and sync. Base JKA and JA+ use your in-game Discord connection. "
                "See SaberTrials/docs/Weather-and-Effects.md for the controls.")
    return (header + "\n\n" + note + "\n\n" + body).encode("utf-8")


def windows(prior, previous, destination, sevenzip, client_build=None):
    names = ("client/SaberTrials.x86_64.exe", "SaberTrialsDed.x86_64.exe", "jampgamex86_64.dll", "cgamex86_64.dll",
             "uix86_64.dll", "client/SaberTrialsUI.x86_64.dll", "client/ja-compat/cgamex86_64.dll",
             "client/stock/cgamex86_64.dll", "client/SaberTrialsDiscord.dll", PLAYER_GUIDE, ADMIN_GUIDE,
             "docs/Character-Motion.md", "docs/Match-chat.txt", "README.md", "docs/Vulkan-Renderer.md",
             "docs/Vulkan-Validation.md", "docs/Enhanced-Graphics-Study.md",
             "docs/SaberTrials-Windows-source.zip", "CREDITS.txt") + WINDOWS_MENUS
    files = {MOD + n: ROOT / n for n in names}
    files.update({MOD + n: ROOT / n for n in SHARED_ANIMATIONS})
    if client_build:
        for name in ("client/SaberTrials.x86_64.exe", "client/SaberTrialsDiscord.dll",
                     "client/SaberTrialsUI.x86_64.dll", "uix86_64.dll"):
            files[MOD + name] = client_build / name
    for renderer in ("rend2", "vulkan", "vanilla"):
        name = f"client/rd-{renderer}_x86_64.dll"
        files[MOD + name] = ROOT / name
    beta_release.verify_engine(files[beta_fixes.ENGINE].read_bytes())
    baselines = beta_fixes.cumulative_baselines(prior)
    with tempfile.TemporaryDirectory(prefix="st-beta-", dir=destination) as scratch:
        work = Path(scratch)
        payload = work/"payload"
        for name, source in files.items():
            target = payload/name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
        expected = {name: digest(path.read_bytes()) for name, path in files.items()}
        for edition in beta_fixes.EDITIONS:
            old = prior/f"SaberTrials-{edition}-{previous}.zip"
            name = f"SaberTrials-{edition}-{VERSION}.zip"
            temp = work/name
            baselines[edition].append(beta_fixes.read_index(old)[2])
            with ZipFile(old) as original:
                original_files = {i.filename: (i.file_size, i.CRC) for i in original.infolist()}
                instructions = readme(original.read("README.txt"), previous)
            (payload/"README.txt").write_bytes(instructions)
            expected["README.txt"] = digest(instructions)
            listing = work/"files.txt"
            listing.write_text("\n".join(sorted(expected))+"\n", encoding="utf-8")
            shutil.copyfile(old, temp)
            subprocess.run([str(sevenzip), "u", "-bd", "-bb0", "-bsp0", "-mx=5", "-scsUTF-8",
                            "-up1q1r2x2y2z2w2", str(temp), "@"+str(listing)], cwd=payload, check=True)
            with ZipFile(temp) as archive:
                contents = {i.filename: (i.file_size, i.CRC) for i in archive.infolist()}
                if contents.keys() != original_files.keys() | expected.keys() or len(contents) != len(archive.infolist()):
                    raise ValueError("Unexpected Windows package contents")
                if any(original_files[n] != contents[n] for n in original_files.keys() - expected.keys()):
                    raise ValueError("Unrelated package content changed")
                if any(digest(archive.read(n)) != h for n, h in expected.items()) or archive.testzip():
                    raise ValueError("Windows package integrity check failed")
            os.replace(temp, destination/name)
            print("Verified", name, flush=True)
    current = beta_fixes.current_indexes(destination/beta_release.FULL, destination/beta_release.LITE)
    beta_fixes.make_fix(destination, current, baselines, prior/"Language-Packs")


def linux(prior, previous, destination, binaries, source):
    old = prior/f"SaberTrials-Linux-Server-x86_64-{previous}.zip"
    with ZipFile(old) as original:
        files = {n: original.read(n) for n in original.namelist()}
    previous_hashes = dict(line.split("  ", 1)[::-1] for line in files.pop("SHA256SUMS.txt").decode().splitlines())
    if previous_hashes != {n: digest(b) for n, b in files.items()}:
        raise ValueError("Previous Linux release checksums do not match")
    receipt = json.loads((binaries/"linux-binaries.json").read_text())
    for target in ("upload/openjkded.x86_64", "upload/SaberTrials/jampgamex86_64.so"):
        name = Path(target).name
        data = (binaries/name).read_bytes()
        if data[:5] != b"\x7fELF\x02" or int.from_bytes(data[18:20], "little") != 62 or digest(data) != receipt["artifacts"][name]["sha256"]:
            raise ValueError(f"Invalid x86_64 Linux build: {name}")
        files[target] = data
    module = files["upload/" + MOD + "jampgamex86_64.so"]
    for name in SHARED_ANIMATIONS:
        asset = ROOT / name
        with ZipFile(asset) as pk3:
            rows = pk3.read("models/players/_humanoid/animation.cfg").splitlines()
        for color in (b"GREEN", b"PURPLE", b"ORANGE"):
            prefix = b"BOTH_ST_" + color + b"_"
            names = {row.split()[0] for row in rows if row.lstrip().startswith(prefix)}
            if not names or any(token + b"\0" not in module for token in names):
                raise ValueError(f"Linux animation table does not match {name} for {color.decode()}")
        files["upload/" + MOD + name] = asset.read_bytes()
    files.pop(f"source/SaberTrials-Linux-Source-{previous}.tar.gz")
    data = source.read_bytes()
    if digest(data) != receipt["source_archive_sha256"]:
        raise ValueError("Linux source and build receipt do not match")
    files[f"source/SaberTrials-Linux-Source-{VERSION}.tar.gz"] = data
    files["verification/linux-binaries.json"] = (binaries/"linux-binaries.json").read_bytes()
    files["READ ME FIRST.txt"] = readme(files["READ ME FIRST.txt"], previous, linux=True)
    for name in (PLAYER_GUIDE, ADMIN_GUIDE):
        files["upload/"+MOD+name] = (ROOT/name).read_text(encoding="utf-8").encode("utf-8")
    example = "upload/"+MOD+"server.cfg.example"
    files[example] = (ROOT/"templates/linux/server.cfg.example").read_bytes().replace(b"\r\n", b"\n")
    files["SHA256SUMS.txt"] = "".join(f"{digest(b)}  {n}\n" for n, b in sorted(files.items())).encode()
    name = f"SaberTrials-Linux-Server-x86_64-{VERSION}.zip"
    with tempfile.TemporaryDirectory(prefix="st-linux-", dir=destination) as scratch:
        temp = Path(scratch)/name
        with ZipFile(temp, "w", ZIP_DEFLATED) as archive:
            for n, b in sorted(files.items()):
                info = ZipInfo(n)
                info.create_system = 3
                mode = 0o755 if n in ("upload/openjkded.x86_64", "upload/start-sabertrials.sh") else 0o644
                info.external_attr = (stat.S_IFREG | mode) << 16
                archive.writestr(info, b, compress_type=ZIP_DEFLATED)
        with ZipFile(temp) as archive:
            if archive.testzip() or set(archive.namelist()) != files.keys() or any(archive.read(n) != b for n, b in files.items()):
                raise ValueError("Linux package integrity check failed")
        os.replace(temp, destination/name)
    print("Verified", name, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=("linux", "windows"))
    parser.add_argument("prior", type=Path)
    parser.add_argument("previous", help="Version of the previous full release, e.g. beta-1.20")
    parser.add_argument("destination", type=Path)
    parser.add_argument("--7zip", dest="sevenzip", type=Path)
    parser.add_argument("--client-build", type=Path, help="Stage tested Windows client, Discord and menu files from this folder")
    parser.add_argument("--binaries", type=Path, default=beta_release.LINUX_BUILD)
    parser.add_argument("--source", type=Path)
    args = parser.parse_args()
    if beta_fixes.version_number(args.previous) >= beta_fixes.version_number(VERSION):
        parser.error("Choose an older baseline")
    args.destination = args.destination.resolve()
    args.destination.mkdir(exist_ok=True, parents=True)
    if args.platform == "linux":
        linux(args.prior, args.previous, args.destination, args.binaries, args.source or args.binaries/"source.tar.gz")
    elif args.platform == "windows" and args.sevenzip:
        windows(args.prior, args.previous, args.destination, args.sevenzip.resolve(), args.client_build)
    else:
        parser.error("Specify --7zip for Windows")
