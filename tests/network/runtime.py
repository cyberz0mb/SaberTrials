"""Exercise the release client over IPv4 with a private loopback dedicated server."""
from contextlib import ExitStack
from importlib import import_module
from pathlib import Path
from tempfile import mkdtemp
import heapq
import re
import shutil
import socket
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "dist/net"
sys.path.insert(0, str(ROOT / "tools"))
runtime = import_module("Check-Emotes")


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def relay(sock, server, impaired, done):
    """Fixed 60 ms each way. During the trial, discard every fifth incoming message."""
    client = None
    queue = []
    count = serial = 0
    sock.settimeout(0.003)
    while not done.is_set():
        try:
            packet, sender = sock.recvfrom(65535)
            if sender == server:
                dest = client
                count += 1
                if impaired.is_set() and count % 5 == 0:
                    continue
            else:
                client = sender
                dest = server
            serial += 1
            if dest:
                heapq.heappush(queue, (time.monotonic() + .060, serial, dest, packet))
        except (TimeoutError, ConnectionResetError):
            # Windows reports an ICMP reply when the other endpoint shuts down.
            pass
        while queue and queue[0][0] <= time.monotonic():
            _, _, dest, packet = heapq.heappop(queue)
            sock.sendto(packet, dest)


def stop(process):
    if process.poll() is None:
        process.terminate()
    process.wait(timeout=10)


def wait_for(process, mod, pattern, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        log = runtime.log(mod)
        match = re.search(pattern, log)
        if match:
            return match
        if process.poll() is not None:
            break
        time.sleep(.15)
    raise RuntimeError(f"Missing {pattern!r} in {mod / 'qconsole.log'}")


def main(compat=False):
    directory = Path(mkdtemp(prefix="runtime-", dir=OUT))
    print(directory, flush=True)
    with ExitStack() as stack:
        sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        sock.bind(("127.0.0.1", 0))
        server_port = free_port()
        impaired, done = threading.Event(), threading.Event()
        thread = threading.Thread(target=relay, args=(sock, ("127.0.0.1", server_port), impaired, done))
        thread.start()
        stack.callback(thread.join)
        stack.callback(done.set)

        server, client = directory / "server", directory / "client"
        renderer = "rd-vanilla"
        ded, smod = runtime.stage(server, renderer, installed=True, server=True, use_pack=False)
        disable = [f'set sv_master{n} ""' for n in range(1, 6)]
        server_lines = disable + ["net_restart", "net_port", "set sv_fps 20", "set sv_maxRate 32000", "map mp/duel1"]
        dedicated = runtime.launch(server, ded, smod, server_lines, server_port, renderer, True)
        stack.callback(stop, dedicated)
        wait_for(dedicated, smod, r"(?i)InitGame:", 45)
        _, mod = runtime.stage(client, renderer, installed=True, use_pack=False)
        exe = client / "bin/SaberTrials.x86_64.exe"
        engine = ROOT/"dist/compat/build" if compat else OUT/"b-engine"
        frontend = ROOT/"dist/compat/ui-build" if compat else OUT/"b-frontend"
        cgame = ROOT/"dist/menu-audit-20261123/cgame-build" if compat else frontend
        shutil.copyfile(engine / "Release/openjk.x86_64.exe", exe)
        shutil.copyfile(frontend / "Release/uix86_64.dll", mod / "uix86_64.dll")
        shutil.copyfile(cgame / "Release/cgamex86_64.dll", mod / "cgamex86_64.dll")
        poll = mod / "net-poll.cfg"
        def commands(lines):
            temp = poll.with_suffix(".tmp")
            temp.write_text("\n".join(lines) + "\n", encoding="ascii")
            temp.replace(poll)
        commands(["st_netStatus", "wait 18", "exec net-poll.cfg"])
        lines = disable + [
            "net_restart", "net_port", "set cl_motd 0", "set cl_lanForcePackets 0", "set com_maxfps 60", "set rate 29000", "set snaps 17",
            "set cl_maxpackets 42", "set cl_timeNudge -11", "set cl_packetdup 3",
            "set st_netStats 1", 'set activeAction "exec net-poll.cfg"',
            f"connect 127.0.0.1:{sock.getsockname()[1]}"]
        player = runtime.launch(client, exe, mod, lines, free_port(), renderer)
        stack.callback(stop, player)
        wait_for(player, mod, r"Auto \(trial\).*\n[^\n]*Nudge \d+  MaxPPS \d+  Snaps req 20  Rate req 32000", 90)
        commands(["st_netStatus", "writeconfig during-auto.cfg", "wait 18", "exec net-poll.cfg"])
        wait_for(player, mod, "Writing during-auto.cfg", 6)
        impaired.set()
        restored = wait_for(player, mod, r"Auto \(restored\).*\n[^\n]*Nudge 0  MaxPPS (\d+)  Snaps req 20  Rate req 32000  Dup 3", 26)
        switch = ["set st_netMode 1"]
        if compat:
            def tap(key):
                return [f"st_emoteinputqa {key} 1", f"st_emoteinputqa {key} 0", "wait 3"]
            def click(x,y):
                return ["st_emoteinputqa motion -1000 -1000",f"st_emoteinputqa motion {x} {y}","wait 3"]+tap("MOUSE1")
            # Use the shipping Setup UI: Network, Optimization Auto -> Manual, Apply.
            switch = ["ui_openmenu ingame_setup","wait 15"] + tap("TAB")*4 + tap("ENTER")
            switch += click(230,217) + click(555,452)
        commands(switch + ["wait 3", "st_netStatus", "set cl_maxpackets 55",
                  "set st_netMode 0", "wait 3", "st_netStatus", "disconnect", "wait 3", "quit"])
        if player.wait(timeout=15):
            raise RuntimeError("Client exited with an error")
        log = runtime.log(mod)
        assert re.search(r"Manual .*\n[^\n]*Nudge 0  MaxPPS "+restored[1]+r"  Snaps req 20  Rate req 32000  Dup 3", log), "Manual lost the current Auto settings"
        assert re.search(r"Off .*\n[^\n]*Nudge 0  MaxPPS 55", log), "Off lost a manual edit"
        config = (mod / "during-auto.cfg").read_text()
        for name, value in (("rate", 29000), ("snaps", 17), ("cl_maxpackets", 42), ("cl_packetdup", 3)):
            assert f'seta {name} "{value}"' in config, name
        assert "Too many info changes" not in log
        print("Passed UDP join, advertised limits, rollback, Manual/Off and writeconfig.", flush=True)


if __name__ == "__main__":
    main(compat="--compat" in sys.argv)
