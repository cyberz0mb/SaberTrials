"""Use native menu clicks and isolated game restarts to verify the eight profile slots."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
import shutil
import socket
from statistics import correlation
import sys
import tempfile
from zipfile import ZipFile

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "development-source/community"))
from check_profile import clean, click, run_private, stage, tap


MODELS = ("alora", "kyle", "luke", "jan", "desann", "tavion", "reborn", "boba_fett")
PLAYERS = ("Talon Voss", "Mira Sol", "Kestrel", "Juno", "Obsidian", "Solstice", "Ash", "Vigil")


def avatars(mod, home):
    target = home / "profiles/st_identity"
    target.mkdir(parents=True, exist_ok=True)
    paths = {}
    for package in sorted((mod.parent / "base").glob("assets*.pk3")):
        with ZipFile(package) as pk3:
            folded = {p.lower(): p for p in pk3.namelist()}
            for name in MODELS:
                key = f"models/players/{name}/icon_default.jpg"
                if key not in folded:
                    continue
                with Image.open(BytesIO(pk3.read(folded[key]))) as thumb:
                    image = thumb.convert("RGBA").resize((256, 256), Image.Resampling.LANCZOS)
                digest = 14695981039346656037
                for byte in (*image.tobytes(), 256, 256):
                    digest = ((digest ^ byte) * 1099511628211) & 0xffffffffffffffff
                ref = f"profiles/st_identity/avatar_{digest:016x}.tga"
                # Match the native avatar crop writer, including its TGA origin and exact payload length.
                header = bytearray(18)
                header[2] = 2
                header[12:18] = bytes((0, 1, 0, 1, 32, 0x28))
                (home / ref).write_bytes(header + image.tobytes("raw", "BGRA"))
                paths[name] = ref
    if len(paths) != len(MODELS):
        raise RuntimeError("Stock portrait fixtures are missing")
    return paths


def card(i):
    return click(108 + 201 * (i % 2), 116 + 61 * (i // 2))


def expect(condition, message):
    if not condition:
        raise AssertionError(message)


def check_retail_slot(run, game, module, game_home, portrait, output, session):
    sys.path.insert(0, str(ROOT / "tests/compatibility"))
    from player_status import start_retail_server

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        port = udp.getsockname()[1]
    host_directory = Path(tempfile.mkdtemp(prefix="host-" + game + "-", dir=run))
    host = start_retail_server(host_directory, game, port, module)
    try:
        remote = ['set name "Before shared load"', 'set st_trailPrimaryR "9"', 'set st_menuTheme "1"',
                  f"connect 127.0.0.1:{port}", "wait 200", "st_emoteuiqa resume", "team free", "wait 45",
                  "forcechanged", "wait 40", "st_emoteuiqa resume", "togglemenu", "wait 24",
                  "ui_openmenu ingame_player", "wait 36", "st_personalStatus"]
        remote += click(320, 418) + card(0) + ["screenshot_tga shared-profile-" + game, "wait 6"] + click(80, 358)
        remote += ["fs_game", "name", "model", "st_trailPrimaryR", "st_identityPicture", "st_personalStatus"]
        log = session("shared-" + game, remote, game)
    finally:
        host.terminate()
        host.wait(timeout=15)
    server_log = host_directory / "dedicated" / game / "qconsole.log"
    if server_log.is_file():
        shutil.copyfile(server_log, output / ("host-" + game + ".log"))
    active_game = "" if game == "base" else game
    expect("PERSONAL_UI frontend=ingame_player" in log and 'name = "Talon Voss"' in log and
           f'fs_game = "{active_game}"' in log and 'st_trailPrimaryR = "80"' in log and
           f'st_identityPicture = "{portrait}"' in log,
           f"{game} personal frontend did not load the shared slot on its retail server in {run}")
    expect(not (game_home / "profiles/profile_01.cfg").exists(), f"{game} created a separate shelf")
    capture = next(run.glob("**/screenshots/shared-profile-" + game + ".tga"))
    with Image.open(capture) as frame:
        remote = frame.convert("RGB")
        remote.save(output / ("shared-profile-" + game + ".png"))
        similarities = []
        with Image.open(output / "eight-saved-profiles.png") as stage:
            # Names 1 and 2 have both retained their original, different avatar crops after editing.
            for box in ((70, 163, 97, 191), (472, 163, 499, 191)):
                # World lighting can alter exposure, so compare each portrait's underlying pattern.
                reference = stage.crop(box).convert("L").tobytes()
                observed = remote.crop(box).convert("L").tobytes()
                match = correlation(reference, observed) if max(observed) > min(observed) else 0
                expect(match > .94, f"{game} did not display the original saved portrait")
                similarities.append(round(match, 5))
        platform = remote.crop((948, 463, 1224, 556)).tobytes()
        channels = tuple(zip(platform[0::3], platform[1::3], platform[2::3]))
        amber = sum(r > 125 and r > g*1.3 and g > 55 and b < g*.72 for r,g,b in channels)
        cyan = sum(b > 90 and g > 72 and r < g*.77 and b > r*1.5 for r,g,b in channels)
        expect(amber > 160 and cyan > 600, f"{game} did not render the illuminated character stage")
        return {"avatar_correlations": similarities, "stage_amber_pixels": amber, "stage_cyan_pixels": cyan}


def check(qa, kit, stock_server=False, japlus_module=None):
    output = qa / "profile-slots-native"
    output.mkdir(parents=True, exist_ok=True)
    run, mod, home, args, env = stage(qa, kit, "rd-vulkan", 1280, 720, label="slot-management")
    # Other private graphics jobs may be running on the same machine.
    args[args.index("net_port") + 1] = 29958
    paths = avatars(mod, home)
    root = home / "profiles"
    report = {"ui_sha256": sha256((mod / "uix86_64.dll").read_bytes()).hexdigest(), "checks": []}

    def session(name, sequence, game=None):
        active_home = home if game is None else home.parent / game
        active_home.mkdir(exist_ok=True)
        launch = list(args)
        if game:
            launch[launch.index("fs_game") + 1] = game
        config = active_home / f"slot-acceptance-{name}.cfg"
        marker = "ST_SLOT_END_" + name.upper()
        commands = ["wait 56", "set developer 1", "set con_notifytime 0", "ui_openmenu main", "wait 24"]
        config.write_text("\n".join(commands + sequence + ["st_activeRenderer", "echo " + marker, "wait 5", "quit"]) + "\n")
        code = run_private(launch + ["+exec", config.name], mod.parent, env, timeout=240)
        log_path = active_home / "qconsole.log"
        expect(log_path.is_file(), f"{name} exited with code {code:#x} before creating {log_path}")
        log = log_path.read_text(errors="replace")
        (output / f"{name}.log").write_text(log, encoding="utf-8")
        log = re.sub(r"\^[0-9]", "", log)
        expect(code == 0 and marker in log and 'st_activeRenderer = "rd-vulkan"' in log, f"{name} failed in {run}")
        return log

    close_to_main = click(78, 397) + click(58, 417)
    open_identity = click(84, 198)
    load_menu = click(320, 418)
    accept = click(309, 278)
    save_file = lambda i: root / f"profile_{i + 1:02d}.cfg"

    create = []
    for i, (model, name) in enumerate(zip(MODELS, PLAYERS)):
        setup = {
            "name": name, "model": model + "/default", "st_identitySaved": f"2.JP.70.{16 + i:04x}.e6ae55..",
            "st_identityPicture": paths[model], "st_identityShared": "1", "st_profileTagline": "Native setup " + str(i + 1),
            "saber1": "dual_1" if i % 2 else "single_1", "saber2": "none",
            "saberStyleLoadout": "6 2 4", "saberStances": "a03200bbcdee", "st_trailStyle": str(i + 1),
            "st_trailPrimaryR": str(80 + i), "st_crystal1": f"ffff{32 + i:02x}", "char_color_red": str(41 + i),
            "st_outfit_" + (model + "/default").encode().hex(): "hat_1,cape-A",
        }
        create += [f'set {key} "{val}"' for key, val in setup.items()]
        create += open_identity + click(554, 418) + card(i) + click(115, 359) + accept
        if i != 7:
            create += close_to_main
    create += ["screenshot_tga eight-saved-profiles", "wait 5"]
    session("create", create)
    for i in range(8):
        expect(save_file(i).is_file(), f"UI did not create slot {i + 1} in {run}")
        data = save_file(i).read_text()
        for key, val in (("profile", "Profile " + str(i + 1)), ("name", PLAYERS[i]), ("model", MODELS[i] + "/default"),
                         ("st_identityPicture", paths[MODELS[i]]), ("st_trailPrimaryR", str(80 + i))):
            expect(f'// {key} "{val}"' in data, f"incorrect {key} in slot {i + 1}: {run}")
    with Image.open(mod / "screenshots/eight-saved-profiles.tga") as im:
        expect(im.size == (1280, 720), "screenshot dimensions")
        im.convert("RGB").save(output / "eight-saved-profiles.png")
    report["checks"].append("Eight native UI saves contain their own names, models, avatars and equipment.")

    restart = ['set name "Fresh launch"', 'set model "kyle/blue"', 'set st_trailPrimaryR "10"', 'set rate "24567"'] + open_identity
    for i in range(8):
        outfit = "st_outfit_" + (MODELS[i] + "/default").encode().hex()
        restart += [f'set {outfit} "-,-"', 'set st_crystal1 ""', 'set saberStyleLoadout "1 2 3"']
        restart += load_menu + card(i) + click(80, 358)
        restart += [f"echo ST_LOAD_{i + 1}", "name", "model", "ui_Name", "saber1", "saber2", "saberStyleLoadout", "st_crystal1",
                    "saberStances", outfit, "st_trailPrimaryR", "st_profileTagline", "st_identityPicture", "rate", f"echo ST_LOADED_{i + 1}"]
    log = session("restart", restart)
    for i in range(8):
        section = log.split(f"ST_LOAD_{i+1}\n")[-1].split(f"ST_LOADED_{i+1}\n")[0]
        flat = re.sub(r"\^[0-9]", "", section)
        for key, val in (("name", PLAYERS[i]), ("model", MODELS[i]+"/default"), ("ui_Name", PLAYERS[i]),
                         ("st_trailPrimaryR", str(80 + i)), ("st_profileTagline", "Native setup " + str(i + 1)),
                         ("st_identityPicture", paths[MODELS[i]]), ("saberStyleLoadout", "6 2 4"),
                         ("saber1", "dual_1" if i % 2 else "single_1"), ("saberStances", "a03200bbcdee"),
                         ("st_outfit_" + (MODELS[i] + "/default").encode().hex(), "hat_1,cape-A"),
                         ("st_crystal1", f"ffff{32 + i:02x}"), ("rate", "24567")):
            expected = re.escape(val)
            expect(re.search(rf'\b{key}(?: = "{expected}"| is set to {expected}\s*$)', flat, re.I | re.M),
                   f"restarted slot {i + 1} did not restore {key}: {run}")
    expect((root / "last_loaded.slot").read_text().startswith("8 "), "last-loaded marker")
    report["checks"].append("A second client process loaded all eight setups and retained the unrelated network setting.")

    # Exercise confirmations through their visible controls. Removing two trailing
    # characters using physical keys renames "Profile 1" to "Profile".
    actions = open_identity + load_menu + card(0) + click(360, 357) + tap("END") + tap("BACKSPACE") * 2 + accept
    actions += click(350, 395) + click(107, 276)  # Delete, then Cancel.
    actions += card(1) + click(215, 398) + card(2) + accept + accept  # Duplicate over slot 3.
    actions += card(3) + click(350, 395) + accept  # Confirm deletion of slot 4.
    actions += card(4) + click(210, 358) + click(107, 276)  # Cancel initial overwrite.
    actions += click(210, 358) + accept  # Confirm overwrite from the active setup.
    session("manage", actions)
    expect('// profile "Profile"' in save_file(0).read_text(), "rename or delete cancellation failed")
    expect('// profile "Copy of Profile 2"' in save_file(2).read_text() and '// name "Mira Sol"' in save_file(2).read_text(),
           "duplicate over existing slot failed")
    expect(not save_file(3).exists(), "confirmed delete did not remove slot 4")
    # The last loaded profile before reopening this process was slot 8.
    expect('// name "Vigil"' in save_file(4).read_text(), "confirmed overwrite did not use the active setup")
    report["checks"].append("A third process renamed, duplicated, deleted and overwrote through the confirmation dialogs.")

    tampered = save_file(5)
    tampered.write_text(tampered.read_text().replace("// end\n", 'set st_slotTamperMarker "1"\n// end\n'))
    check_bad = ['set st_slotTamperMarker "0"', 'set name "Still equipped"'] + open_identity + load_menu + card(5)
    check_bad += ["screenshot_tga unreadable-profile", "wait 4", "st_slotTamperMarker", "name"]
    log = session("tamper", check_bad)
    expect('st_slotTamperMarker = "0"' in log and 'name = "Still equipped"' in log, "malformed CFG affected the live setup")
    with Image.open(mod / "screenshots/unreadable-profile.tga") as im:
        im.convert("RGB").save(output / "unreadable-profile.png")
    report["checks"].append("A fourth process isolated the tampered slot and left the test marker and player name intact.")
    if stock_server or japlus_module:
        client = mod / "client"
        for folder, role in (("stock", "base"), ("ja-compat", "ja")):
            (client / folder).mkdir(exist_ok=True)
            shutil.copyfile(kit / role / "build/Release/cgamex86_64.dll", client / folder / "cgamex86_64.dll")
        shutil.copyfile(ROOT / "client/stock/uix86_64.dll", client / "stock/uix86_64.dll")
        servers = ([("base", None)] if stock_server else []) + ([("japlus", japlus_module)] if japlus_module else [])
        for game, module in servers:
            game_data = mod.parent / game
            if game == "japlus":
                game_data.mkdir(exist_ok=True)
                for pak in (ROOT.parent / game).glob("*.pk3"):
                    os.link(pak, game_data / pak.name)
            game_home = home.parent / game
            game_home.mkdir(exist_ok=True)
            shutil.copyfile(home / "openjk.cfg", game_home / "openjk.cfg")
            report[game + "_visuals"] = check_retail_slot(run, game, module, game_home, paths[MODELS[0]], output, session)
            report["checks"].append(f"The {game} client's personal menu loaded the same slot on a retail {game} server.")
            if module:
                report["japlus_server_module_sha256"] = sha256(module.read_bytes()).hexdigest()
    (output / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    clean(run)
    print(json.dumps(report), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qa", type=Path)
    parser.add_argument("kit", type=Path)
    parser.add_argument("--stock-server", action="store_true", help="Also load a shared slot on a retail Base server.")
    parser.add_argument("--japlus-module", type=Path, help="Also load a shared slot on a retail JA+ server using this 32-bit server module.")
    options = parser.parse_args()
    check(options.qa.resolve(), options.kit.resolve(), options.stock_server,
          options.japlus_module.resolve() if options.japlus_module else None)
