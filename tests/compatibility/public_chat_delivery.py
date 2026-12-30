"""Send through the digital keyboard and check a second client on a retail Base server."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import socket
from tempfile import TemporaryDirectory
import time

from player_status import Controller, ROOT, run_private, start_retail_server


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def main(engine, cgame):
    with TemporaryDirectory(prefix="stchat-") as temp:
        run = Path(temp)
        port = free_port()
        server = start_retail_server(run, "base", port, None,
                                    settings={"g_gametype": 6, "sv_floodProtect": 1})
        try:
            test_clients(run, port, engine, cgame)
        finally:
            server.terminate()
            server.wait(timeout=10)


def test_clients(run, port, engine, cgame):
    game = run / "dedicated"
    binary = game / "SaberTrials/client"
    (binary / "stock").mkdir(parents=True)

    def stage(src, dst):
        if src.stat().st_dev == dst.parent.stat().st_dev:
            os.link(src, dst)
        else:
            shutil.copyfile(src, dst)

    stage(engine, binary / "SaberTrials.x86_64.exe")
    stage(cgame, binary / "stock/cgamex86_64.dll")
    for name in ("SDL2.dll", "OpenAL32.dll", "rd-vanilla_x86_64.dll", "SaberTrialsUI.x86_64.dll",
                 "stock/uix86_64.dll"):
        stage(ROOT / "client" / name, binary / name)
    sender = Controller(run / "sender/base")
    peer = Controller(run / "peer/base")

    def launch(ctrl, name):
        opts = dict(fs_basepath=game, fs_homepath=ctrl.home.parent, fs_game="base",
                    net_ip="127.0.0.1", net_port=free_port(), name=name, developer=1,
                    cl_allowDownload=0, st_discord=0, com_introplayed=1, s_initsound=0,
                    r_fullscreen=0, r_mode=-1, r_customwidth=640, r_customheight=480,
                    r_ignorehwgamma=1, r_picmip=2, in_nograb=1, cl_renderer="rd-vanilla",
                    com_maxfps=60, com_maxfpsUnfocused=60, com_maxfpsMinimized=60,
                    st_virtualKeyboard=1, st_keyboardLanguage=1, logfile=2, cg_teamChatsOnly=0)
        command = [binary / "SaberTrials.x86_64.exe"]
        for key, val in opts.items():
            command.extend(("+set", key, str(val)))
        (ctrl.home / "chat-test.cfg").write_text("\n".join((
            f"connect 127.0.0.1:{port}", "wait 180", "st_emoteuiqa resume", "wait 60",
            "echo CHAT_PEER_READY", ctrl.poll(0), "vstr st_gate", "")))
        return run_private(command + ["+exec", "chat-test.cfg"], game,
                           {"LOCALAPPDATA": str(ctrl.home.parent / "local")}, 80)

    with ThreadPoolExecutor(max_workers=2) as pool:
        jobs = []
        try:
            for ctrl, name in ((sender, "STSender"), (peer, "STReader")):
                jobs.append(pool.submit(launch, ctrl, name))
                ctrl.wait("CHAT_PEER_READY", 55)
                time.sleep(1.5)
                ctrl.send("cmd team red", "wait 90", "cmd forcechanged", "wait 80",
                          "st_emoteuiqa resume", "configstrings")
                if not re.search(r"\bn\\" + name + r"\\t\\1\\", ctrl.log()):
                    raise AssertionError(f"{name} did not enter the red team")
            time.sleep(6.3)
            click = ("st_emoteinputqa MOUSE1 1", "st_emoteinputqa MOUSE1 0")
            enter = ("st_emoteinputqa ENTER 1", "st_emoteinputqa ENTER 0")
            for count in (3, 4, 5):
                time.sleep(1.5)
                started = time.monotonic()
                sender.send("messagemode", "wait 3", *(click * count), *enter, "wait 2",
                            "messagemode")
                message = "1" * count
                pattern = re.compile(r'serverCommand: \d+ : chat "STSender: ' + message + r'"')
                deadline = time.monotonic() + 4
                while not pattern.search(peer.log().replace("\x19", "")) and time.monotonic() < deadline:
                    time.sleep(.04)
                lines = pattern.findall(peer.log().replace("\x19", ""))
                if len(lines) != 1:
                    raise AssertionError(f"Receiver logged {len(lines)} copies of {message}")
                elapsed_ms = round(1000 * (time.monotonic() - started))
                print(f"Observer received {message} once, within {elapsed_ms} ms of opening chat", flush=True)
        except BaseException:
            for ctrl in (sender, peer):
                if (ctrl.home / "qconsole.log").exists():
                    diagnostic = [line for line in ctrl.log().splitlines() if
                                  any(s in line for s in ("STSender", "ST_EMOTE_INPUT", "CHAT_PEER_READY", "ERROR"))]
                    print("\n".join(diagnostic[-14:]), flush=True)
            raise
        finally:
            for ctrl in (sender, peer):
                (ctrl.home / f"gate{ctrl.step}.cfg").write_text("quit\n")
        for job in jobs:
            assert job.result() == 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, default=ROOT / "client/SaberTrials.x86_64.exe")
    parser.add_argument("--cgame", type=Path, default=ROOT / "client/stock/cgamex86_64.dll")
    args = parser.parse_args()
    main(args.engine.resolve(), args.cgame.resolve())
