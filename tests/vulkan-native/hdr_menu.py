"""Verify the native Setup menu can apply HDR Off and return to Auto from the same profile."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

from private_desktop import run_private
from world_frames import ROOT, stage_private_runtime


def check(renderer, executable, qa_ui, samples=None, supersample=False):
    run, mod, home, cmd, env = stage_private_runtime(renderer, 1, "auto", executable=executable,
                                                    qa_ui=qa_ui, prefix="hdr-menu-", samples=samples,
                                                    supersample=supersample)
    catalog = (ROOT / "dist/compat/frontend/codemp/ui/st_setup_catalog.h").read_text()
    index = re.findall(r'^ \{"([^"]+)"', catalog, re.MULTILINE).index("r_stVulkanHDR")

    def step(name, lines):
        (home / name).write_text("\n".join(lines) + "\n")

    def change(label, value, continuation):
        return ["ui_openmenu setup_menu", "wait 20", "st_setupqa assertmenu setup_menu",
                f"st_setupqa assertvar r_stVulkanHDR {value}", "st_setupqa click 2100",
                "st_setupqa text r_stVulkanHDR", "wait 6", f"st_setupqa click {2600 + index}",
                "wait 6", f"st_setupqa click {2200 + index}", "wait 6", "st_setupqa assertdirty 1",
                f"screenshot_png hdr-{label}-selected", "wait 3", "st_setupqa click 2902",
                f"st_setupqa continue {continuation}"]

    step("hdr-menu.cfg", ["wait 80", *change("off", 1, "hdr-off-applied.cfg")])
    step("hdr-off-applied.cfg", ["wait 80", "st_setupqa assertvar r_stHDROutput SDR",
                                "echo ST_MENU_SDR_VERIFIED", *change("auto", 0, "hdr-auto-applied.cfg")])
    step("hdr-auto-applied.cfg", ["wait 80", "st_setupqa assertvar r_stVulkanHDR 1",
                                 "st_activeRenderer", "r_stVulkanHDR", "r_stHDROutput",
                                 "seta r_customwidth 800", "seta r_customheight 600",
                                 "vid_restart", "st_setupqa continue hdr-resized.cfg"])
    step("hdr-resized.cfg", ["wait 80", "ui_openmenu setup_menu", "wait 20",
                                 "st_setupqa assertmenu setup_menu", "st_setupqa assertvar r_stVulkanHDR 1",
                                 "screenshot_tga hdr-resized", "wait 5",
                                 "echo ST_MENU_HDR_RETURN_COMPLETE", "wait 3", "quit"])
    code = run_private(cmd + ["+exec", "hdr-menu.cfg"], mod.parent, env, timeout=105)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    if code or "ST_MENU_HDR_RETURN_COMPLETE" not in log or "ST_SETUP_FAIL" in log or 'Unknown command "st_' in log:
        raise RuntimeError(f"Native Setup interaction failed. Inspect {home / 'qconsole.log'}")
    modes = re.findall(r"Saber Trials display output: (.+?) \(HDR setting (Auto|Off), display HDR (active|inactive)\)", log)
    assert len(modes) >= 3, modes
    first, off, last = modes[0], modes[1], modes[-1]
    assert first[1] == "Auto" and off[:2] == ("SDR", "Off") and last[1] == "Auto", modes
    if last[2] == first[2]:
        assert first[0] == last[0], modes
    assert 'seta r_stVulkanHDR "1"' in (home / "openjk.cfg").read_text(errors="replace")
    assert struct.unpack_from("<HH", (mod / "screenshots/hdr-resized.tga").read_bytes(), 12) == (800, 600)
    if samples is not None:
        assert len(re.findall(rf"MSAA max: \d+x, using {max(1,samples)}x", log)) >= 4
    for label in ("off", "auto"):
        assert (mod / "screenshots" / f"hdr-{label}-selected.png").is_file()
    report = {"renderer": hashlib.sha256(renderer.read_bytes()).hexdigest(),
              "engine": hashlib.sha256(executable.read_bytes()).hexdigest(),
              "qa_ui": hashlib.sha256(qa_ui.read_bytes()).hexdigest(), "display_modes": modes,
              "resized_capture": [800, 600], "samples": samples, "supersample": supersample}
    (run / "hdr-menu.json").write_text(json.dumps(report, indent=2))
    print(modes)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--renderer", type=Path, required=True)
    p.add_argument("--engine", type=Path, required=True)
    p.add_argument("--qa-ui", type=Path, required=True, help="Current UI built with ST_CONTROLS_QA")
    p.add_argument("--samples", type=int, choices=(0, 2, 4, 8, 16))
    p.add_argument("--supersample", action="store_true")
    opts = p.parse_args()
    check(opts.renderer.resolve(), opts.engine.resolve(), opts.qa_ui.resolve(), opts.samples, opts.supersample)
