"""Sample Vulkan world frames on a private Windows desktop using stock maps."""
import argparse
from array import array
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import tempfile

from private_desktop import run_private


ROOT = Path(__file__).resolve().parents[2]
PREVIEW = ROOT / "dist/graphics-preview"
POSITIONS = {"ffa5": "1080 -2216 32 45", "ffa3": "-1208 -912 200 0", "ffa2": "-2624 2912 544 270"}


def summarize(path):
    data = path.read_bytes()
    width, height, bits = struct.unpack_from("<HHB", data, 12)
    if data[2] != 2 or bits != 24 or len(data) != 18 + width * height * 3:
        raise ValueError(f"Unexpected screen capture format in {path}")
    rgb = memoryview(data)[18:]
    # Exclude the HUD borders and sample a fixed grid. Keep the captures available for review.
    samples = array("B")
    for y in range(height // 10, height * 9 // 10, 4):
        for x in range(width // 10, width * 9 // 10, 4):
            b, g, r = rgb[(y * width + x) * 3:(y * width + x) * 3 + 3]
            samples.append((54 * r + 183 * g + 19 * b) >> 8)
    n = len(samples)
    counts = Counter(samples)
    return {
        "mean_luma": round(sum(samples) / n, 2),
        "dark_fraction": round(sum(v for k, v in counts.items() if k < 5) / n, 4),
        "white_fraction": round(sum(v for k, v in counts.items() if k > 249) / n, 4),
        "most_common_luma_fraction": round(max(counts.values()) / n, 4),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def stage_private_runtime(renderer, vertex, hdr=None, *, executable=None, qa_ui=None, prefix=None,
                          samples=None, supersample=False, link_binaries=False, output=None):
    output = output or ROOT / "dist/vk-world"
    output.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix=prefix or f"v{vertex}-", dir=output))
    print(run, flush=True)
    basepath, profile = run / "game", run / "profile"
    base, mod = basepath / "base", basepath / "SaberTrials"
    binary, home = mod / "client", profile / "SaberTrials"
    base.mkdir(parents=True)
    binary.mkdir(parents=True)
    home.mkdir(parents=True)
    # Use immutable game packages through hard links. Configs, screenshots and logs all resolve
    # to this independent base/home tree, including the game's Windows screenshot destination.
    same_volume = output.stat().st_dev == ROOT.stat().st_dev
    if same_volume:
        for source, dest in ((ROOT.parent / "base", base), (ROOT, mod)):
            for item in source.glob("*.pk3"):
                os.link(item, dest / item.name)
    # The shipping pointer is a loose UI asset in both Windows editions.
    cursor=Path("ui/assets/sabertrials/cursor.tga")
    (mod/cursor).parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(ROOT/cursor,mod/cursor)
    stage_binary=os.link if link_binaries and same_volume else shutil.copyfile
    for name in ("cgamex86_64.dll", "jampgamex86_64.dll"):
        stage_binary(ROOT / name, mod / name)
    for name in ("SDL2.dll", "OpenAL32.dll"):
        stage_binary(PREVIEW / name, binary / name)
    stage_binary(executable or PREVIEW / "SaberTrials.x86_64.exe", binary / "SaberTrials.x86_64.exe")
    stage_binary(qa_ui or PREVIEW / "SaberTrialsUI.x86_64.dll", binary / "SaberTrialsUI.x86_64.dll")
    stage_binary(qa_ui or ROOT / "uix86_64.dll", mod / "uix86_64.dll")
    stage_binary(renderer, binary / "rd-vulkan_x86_64.dll")
    settings = dict((key, value) for key, value in
                    re.findall(r'^seta (r_\w+) "([^"]*)"', (PREVIEW / "profile/SaberTrials/openjk.cfg")
                               .read_text(errors="replace"), re.MULTILINE))
    settings.update(r_fullscreen=0, r_mode=-1, r_customwidth=640, r_customheight=480,
                    r_ignorehwgamma=1, r_vertexLight=vertex, r_bloom=1, r_DynamicGlow=1,
                    cl_renderer="rd-vulkan", r_swapInterval=0,
                    com_maxfps=85, com_maxfpsUnfocused=85, com_maxfpsMinimized=85, com_introplayed=1,
                    s_initsound=0, in_nograb=1, cg_draw2D=0,
                    cg_drawGun=0, cg_thirdPerson=0, g_warmup=0, sv_pure=0, logfile=2)
    if hdr is not None:
        settings["r_stVulkanHDR"] = int(hdr == "auto")
    if samples is not None:
        settings["r_ext_multisample"] = samples
    if supersample:
        settings["r_ext_supersample"] = 1
    config = "\n".join(f'seta {name} "{value}"' for name, value in settings.items()) + "\n"
    (home / "openjk.cfg").write_text(config)
    (profile / "base").mkdir()
    (profile / "base/openjk.cfg").write_text(config)
    safe_cvars = dict(fs_basepath=basepath, fs_homepath=profile, fs_game="SaberTrials", r_fullscreen=0,
                      r_ignorehwgamma=1, in_nograb=1, in_mouse=0, s_initsound=0, logfile=2,
                      r_mode=-1, r_customwidth=640, r_customheight=480, cl_renderer="rd-vulkan",
                      net_ip="127.0.0.1", net_port=29941, com_unpackLibraries=0, st_discord=0)
    if not same_volume:
        safe_cvars["fs_cdpath"] = ROOT.parent
    cmd = [binary / "SaberTrials.x86_64.exe"]
    for key, value in safe_cvars.items():
        cmd.extend(["+set", key, value])
    env = {"LOCALAPPDATA": str(run / "local"), "SDL_AUDIODRIVER": "dummy"}
    return run, mod, home, cmd, env


def check(renderer, vertex, maps, validation=False, hdr=None, samples=None, supersample=False):
    run, mod, home, cmd, env = stage_private_runtime(renderer, vertex, hdr, samples=samples, supersample=supersample)
    # The first connection opens the profile picker. Re-enter a map once the server has stored
    # the player session, so each measured frame comes from a world view.
    cmds = ["set g_gametype 0", "set g_warmup 0", "set g_spawnInvulnerability 0",
            "devmap mp/" + maps[0], "wait 90", "team free", "wait 20", "forcechanged"]
    for name in maps:
        cmds += [f"devmap mp/{name}", "wait 90", "team free", "wait 30", f"setviewpos {POSITIONS[name]}",
                 # setviewpos spawns a bright column at the player's feet. Let that
                 # intentional effect finish before measuring the static world.
                 "wait 220", "viewpos", "st_activeRenderer", "r_stHDROutput", "r_vertexLight", "r_bloom",
                 "r_DynamicGlow", "r_ext_supersample"]
        for i in range(8):
            cmds += [f"screenshot_tga {name}-{i}", "wait 4"]
    cmds += ["echo ST_WORLD_FRAMES_COMPLETE", "wait 2", "quit"]
    (home / "frames.cfg").write_text("\n".join(cmds) + "\n")
    if validation:
        env["VK_INSTANCE_LAYERS"] = "VK_LAYER_KHRONOS_validation"
    code = run_private(cmd + ["+exec", "frames.cfg"], mod.parent, env, timeout=150)
    logfile = home / "qconsole.log"
    log = re.sub(r"\^[0-9]", "", logfile.read_text(errors="replace")) if logfile.exists() else ""
    if code or "ST_WORLD_FRAMES_COMPLETE" not in log or "Saved graphics settings retained." in log:
        raise RuntimeError(f"Private Vulkan session failed ({code}). Inspect {logfile}")
    if not re.search(r'(?i)st_activeRenderer[^\n]*"rd-vulkan"', log):
        raise RuntimeError(f"No active Vulkan renderer evidence in {logfile}")
    for name, value in (("r_vertexLight", vertex), ("r_bloom", 1), ("r_DynamicGlow", 1)):
        if len(re.findall(rf'Cvar {name} = "{value}"', log, flags=re.IGNORECASE)) < len(maps):
            raise RuntimeError(f"Missing per-map confirmation for {name}={value} in {logfile}")
    if supersample and log.count('Cvar r_ext_supersample = "1"') < len(maps):
        raise RuntimeError(f"Supersampling was not confirmed for all maps in {logfile}")
    modes = re.findall(r'Saber Trials display output: ([^(\r\n]+?) \(', log)
    if hdr == "off" and (not modes or modes[-1] != "SDR"):
        raise AssertionError("Explicit SDR did not select SDR output")
    active_samples = re.findall(r"MSAA max: \d+x, using (\d+)x", log)
    if samples is not None and int(active_samples[-1]) != max(1, samples):
        raise AssertionError(f"The device did not render with the requested sample count {samples}")
    report = {"renderer": hashlib.sha256(renderer.read_bytes()).hexdigest(), "vertex": vertex,
              "display_output": modes[-1] if modes else None, "bloom": True, "dynamic_glow": True,
              "samples": int(active_samples[-1]) if active_samples else None, "supersample": supersample, "maps": {}}
    for name in maps:
        frames = [summarize(mod / "screenshots" / f"{name}-{i}.tga") for i in range(8)]
        report["maps"][name] = frames
    (run / "frames.json").write_text(json.dumps(report, indent=2))
    for name, frames in report["maps"].items():
        print(name, "mean luma", [frame["mean_luma"] for frame in frames], flush=True)
        if any(frame["most_common_luma_fraction"] > .90 for frame in frames):
            raise AssertionError(f"Near-flat gameplay frame in {name}")
        if max(f["mean_luma"] for f in frames) - min(f["mean_luma"] for f in frames) > 25:
            raise AssertionError(f"Large frame-to-frame brightness change in {name}")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--renderer", type=Path, required=True)
    p.add_argument("--vertex", type=int, choices=(0, 1), default=1)
    p.add_argument("--maps", nargs="+", choices=POSITIONS, default=list(POSITIONS))
    p.add_argument("--validation", action="store_true")
    p.add_argument("--hdr", choices=("auto", "off"))
    p.add_argument("--samples", type=int, choices=(0, 2, 4, 8, 16))
    p.add_argument("--supersample", action="store_true")
    args = p.parse_args()
    check(args.renderer.resolve(), args.vertex, args.maps, args.validation, args.hdr, args.samples, args.supersample)
