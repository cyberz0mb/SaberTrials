"""Exercise the Vulkan teleport prediction transition in an isolated stock-geometry fixture."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from zipfile import ZipFile, ZIP_DEFLATED

from private_desktop import run_private
from world_frames import stage_private_runtime, summarize


def make_fixture(base, mod):
    with ZipFile(base / "assets0.pk3") as archive:
        bsp = bytearray(archive.read("maps/mp/ffa3.bsp"))
    assert bsp[:8] == b"RBSP\x01\0\0\0"
    start, size = struct.unpack_from("<II", bsp, 8)
    entities = bsp[start:start + size - 1]
    lift_trigger = re.search(rb'\{[^}]*"classname" "trigger_multiple"[^}]*"model" "\*2"[^}]*\}', entities)
    assert lift_trigger, "The stock Tatooine lift trigger could not be identified"
    # The unfulfilled destination holds prediction until the player leaves the test volume.
    # The server log confirms contact. Only the private copy of this separate map is changed.
    entities[lift_trigger.start():lift_trigger.end()] = (
        b'{\n"classname" "trigger_teleport"\n"model" "*2"\n"target" "st_hold_teleport_for_qa"\n}')
    while len(bsp) % 4:
        bsp.append(0)
    struct.pack_into("<II", bsp, 8, len(bsp), len(entities) + 1)
    bsp.extend(entities + b"\0")
    with ZipFile(mod / "st-qa-teleport.pk3", "w", ZIP_DEFLATED) as archive:
        archive.writestr("maps/mp/st_qa_teleport.bsp", bsp)
    # Bind bounds are also checked so that a different retail BSP cannot silently sample a wall.
    start, _ = struct.unpack_from("<II", bsp, 8 + 7 * 8)
    low_x, low_y, low_z, high_x, high_y, high_z = struct.unpack_from("<6f", bsp, start + 2 * 40)
    return f"{(low_x + high_x) / 2:g} {(low_y + high_y) / 2:g} {high_z:g} 0"


def check(renderer):
    run, mod, home, cmd, env = stage_private_runtime(renderer, 1, "off", prefix="teleport-")
    position = make_fixture(mod.parent / "base", mod)
    outside = "setviewpos -1208 -912 200 0"
    cmds = ["set g_gametype 0", "set g_spawnInvulnerability 0", "devmap mp/ffa3", "wait 90",
            "team free", "wait 20", "forcechanged", "devmap mp/st_qa_teleport", "wait 100",
            "team free", "wait 30", outside, "wait 220", "screenshot_tga outside-before", "wait 5",
            "setviewpos " + position, "wait 60", "viewpos"]
    for i in range(16):
        cmds += [f"screenshot_tga teleport-{i}", "wait 3"]
    cmds += [outside, "wait 220", "screenshot_tga outside-after", "wait 3",
             "echo ST_TELEPORT_FRAMES_COMPLETE", "quit"]
    (home / "teleport.cfg").write_text("\n".join(cmds) + "\n")
    code = run_private(cmd + ["+exec", "teleport.cfg"], mod.parent, env, timeout=120)
    log = (home / "qconsole.log").read_text(errors="replace")
    if code or "ST_TELEPORT_FRAMES_COMPLETE" not in log or "Couldn't find teleporter destination" not in log:
        raise RuntimeError(f"Private map did not reach the teleport trigger. Inspect {home / 'qconsole.log'}")
    captures = mod / "screenshots"
    before = summarize(captures / "outside-before.tga")
    after = summarize(captures / "outside-after.tga")
    frames = [summarize(captures / f"teleport-{i}.tga") for i in range(16)]
    report = {"renderer": hashlib.sha256(renderer.read_bytes()).hexdigest(), "before": before,
              "after": after, "transition": frames, "position": position}
    (run / "teleport.json").write_text(json.dumps(report, indent=2))
    assert max(before["most_common_luma_fraction"], after["most_common_luma_fraction"]) < .5
    assert all(f["most_common_luma_fraction"] > .97 for f in frames), "Missing full-frame transition"
    levels = [f["mean_luma"] for f in frames]
    assert max(levels) - min(levels) < 1, "Teleport transition luminance changed"
    assert max(levels) < 95, "Teleport transition too bright"
    print(f"World views before and after. Sixteen private teleport frames at {levels} / 255.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--renderer", type=Path, required=True)
    check(parser.parse_args().renderer.resolve())
