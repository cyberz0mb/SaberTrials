"""Check mp/ffa3 snow carried across a host weather edit using a Linux dedicated server."""
import argparse
import json
from pathlib import Path
import socket
import subprocess
import tempfile
import time


def server_status(port):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(1.5)
        sock.sendto(b"\xff\xff\xff\xffgetstatus ffa3\n", ("127.0.0.1", port))
        reply, _ = sock.recvfrom(16384)
    assert reply.startswith(b"\xff\xff\xff\xffstatusResponse\n"), reply[:45]
    info = reply.splitlines()[1].decode("latin1").split("\\")[1:]
    return dict(zip(info[::2], info[1::2]))


def policy_id(policy):
    value = 2166136261
    for char in policy.encode("ascii"):
        value = (value ^ char) * 16777619 & 0xffffffff
    return value & 0x3fffffff


def test(binary, data, output, legacy):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free:
        free.bind(("127.0.0.1", 0))
        port = free.getsockname()[1]
    with tempfile.TemporaryDirectory(prefix="ffa3-weather-") as home, output.open("wb") as log:
        settings = dict(dedicated=1, fs_basepath=data, fs_homepath=home, fs_game="SaberTrials",
                        net_ip="127.0.0.1", net_port=port, sv_pure=0, sv_public=0,
                        sv_stWeatherSync=1, sv_stWeatherType=7, sv_stWeatherIntensity=100,
                        sv_stSnowBuildRate=100, sv_stSnowMaxDepth=100, sv_stSnowMelting=0,
                        sv_stWeatherTransition=0, bot_minplayers=0)
        settings.update({f"sv_master{i}": "" for i in range(1, 6)})
        command = [str(binary)]
        for key, value in settings.items():
            command.extend(["+set", key, str(value)])
        proc = subprocess.Popen(command + ["+map", "mp/ffa3"], cwd=data,
                                stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)
        def wait_for(check):
            deadline = time.monotonic() + 45
            while time.monotonic() < deadline and proc.poll() is None:
                try:
                    message = server_status(port)
                except (TimeoutError, socket.timeout, ConnectionError):
                    continue
                if check(message):
                    return message
                time.sleep(.35)
            raise RuntimeError(f"Host did not advertise the requested state ({output})")

        def change(line):
            proc.stdin.write((line + "\n").encode("ascii"))
            proc.stdin.flush()

        try:
            storm = wait_for(lambda info: info.get("mapname") == "mp/ffa3" and
                             info.get("stwx", "").startswith("1.7.7."))
            time.sleep(5)
            change("sv_stWeatherType 0")
            clear = wait_for(lambda info: info.get("stwx", "").startswith("1.0.7."))
            wire = clear["stwx"]
            fields = list(map(int, wire.split(".")))
            assert len(fields) == 17 and fields[2] == 7 and fields[3] > 0
            if legacy:
                assert not clear.get("stwxfilm")
            else:
                assert list(map(int, storm["stwxfilm"].split(".")))[4] == 0
                version, checksum, stamp, wet, snow, puddle = map(int, clear["stwxfilm"].split("."))
                assert version == 1 and checksum == policy_id(wire) and stamp == fields[3]
                assert 500 < snow <= 10000 and wet == puddle == 0
                assert server_status(port)["stwxfilm"] == clear["stwxfilm"]
            change("sv_stWeatherSync 0")
            wait_for(lambda info: info.get("mapname") == "mp/ffa3" and not info.get("stwx") and
                     not info.get("stwxfilm"))
            change("quit")
            assert proc.wait(12) == 0
            return dict(initial=storm["stwx"], clear=wire, checkpoint=clear.get("stwxfilm"), opt_out=True)
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(12)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("game_data", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--previous-server", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    data = args.game_data.resolve()
    result = {"current": test(args.server.resolve(), data, args.output / "dedicated.log", False)}
    if args.previous_server:
        old = test(args.previous_server.resolve(), data, args.output / "previous-dedicated.log", True)
        # Map clocks differ across runs. Both hosts must advertise identical policy fields.
        for state in ("initial", "clear"):
            current_fields = result["current"][state].split(".")
            old_fields = old[state].split(".")
            assert current_fields[:3] + current_fields[4:] == old_fields[:3] + old_fields[4:]
        result["previous"] = old
    (args.output / "ground-checkpoint.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
