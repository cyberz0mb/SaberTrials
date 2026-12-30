"""Compare fixed Tatooine map surfaces with stock and enhanced characters in a private Windows client."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import struct

from private_desktop import run_private
from world_frames import ROOT, stage_private_runtime


MODELS = ("kyle", "t800_endo", "ichigo_blood_chains")
# The lintel, inner door frame and skirting all reference textures/desert/stucco_grime.
# These boxes are inside that surface, away from the light fixture, players and HUD.
VIEWS = {
    "courtyard": ("704 -710 -120 270", {"lintel": (259, 102, 293, 117), "skirting": (42, 286, 85, 293)}),
    "doorway": ("704 -990 -120 270", {"lintel": (230, 10, 292, 55)}),
}


def sample(path, boxes):
    data = path.read_bytes()
    width, height, bits = struct.unpack_from("<HHB", data, 12)
    assert (width, height, bits, data[2]) == (640, 480, 24, 2), path
    result = {}
    for name, (left, top, right, bottom) in boxes.items():
        colors = Counter()
        for y in range(top, bottom):
            row = y if data[17] & 32 else height - y - 1
            for x in range(left, right):
                offset = 18 + (row * width + x) * 3
                colors[data[offset:offset + 3]] += 1
        result[name] = {"colors": len(colors), "dominant_fraction": max(colors.values()) / colors.total()}
    return result


def check(renderer, vertex, world_cache, model_cache, hdr, expect_failure):
    backend = renderer.name.split("_")[0]
    assert backend in ("rd-vulkan", "rd-rend2")
    installed = ROOT / "client"
    vulkan = renderer if backend == "rd-vulkan" else installed / "rd-vulkan_x86_64.dll"
    run, mod, home, command, env = stage_private_runtime(
        vulkan, vertex, hdr, executable=installed / "SaberTrials.x86_64.exe",
        qa_ui=ROOT / "uix86_64.dll", prefix="character-material-" + backend + "-", samples=0)
    if backend != "rd-vulkan":
        shutil.copyfile(renderer, mod / "client" / renderer.name)
        command[command.index("rd-vulkan")] = backend
    settings = dict(cl_renderer=backend, r_vbo=world_cache, r_vbo_models=model_cache, r_enhancedModels=1,
                    r_lodscale=12, r_lodbias=0, r_stFogDensity=0, r_stWeather=1,
                    r_mapOverBrightBits=0, r_gamma=1, r_bloom=1, r_DynamicGlow=1,
                    cg_forceModel=0, cg_deferPlayers=0, cg_thirdPerson=1, cg_thirdPersonRange=130,
                    cg_thirdPersonVertOffset=16, cg_thirdPersonAngle=0, cg_drawCrosshair=0)
    for config in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with config.open("a") as stream:
            stream.writelines(f'seta {key} "{value}"\n' for key, value in settings.items())
    lines = ["set g_gametype 0", "set g_spawnInvulnerability 0", "set bot_minplayers 0", "set developer 1",
             "set con_notifytime 0", "set fixedtime 16", "devmap mp/ffa3", "wait 90", "team free", "wait 25",
             "forcechanged", "devmap mp/ffa3", "wait 90", "team free", "wait 30", "weapon 3", "wait 10",
             "+attack", "wait 10", "-attack", "wait 20"]
    frames = {}
    for model in MODELS:
        lines += [f"model {model}/default", "wait 85"]
        for view, (position, boxes) in VIEWS.items():
            capture = f"{model}-{view}"
            frames[capture] = boxes
            lines += ["setviewpos " + position, "wait 220", "viewpos", "screenshot_tga " + capture,
                      "wait 3", "screenshot_png " + capture, "wait 3"]
    lines += ["st_activeRenderer", "r_enhancedModels", "r_vbo_models", "r_vbo", "r_vertexLight",
              "r_stHDROutput", "echo ST_CHARACTER_WORLD_COMPLETE", "wait 3", "quit"]
    (home / "character-world.cfg").write_text("\n".join(lines) + "\n")
    exit_code = run_private(command + ["+exec", "character-world.cfg"], mod.parent, env, 160)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    assert exit_code == 0 and "ST_CHARACTER_WORLD_COMPLETE" in log, run
    assert f'Cvar st_activeRenderer = "{backend}"' in log and "Saved graphics settings retained." not in log, run
    assert all(f"visual=models/cosmetics/{m}/model.glm" in log for m in MODELS[1:]), run
    assert log.count("maps/mp/ffa3.bsp (") >= len(frames), run
    if backend == "rd-vulkan":
        for name, value in (("r_vertexLight", vertex), ("r_vbo", world_cache), ("r_vbo_models", model_cache)):
            assert f'Cvar {name} = "{value}"' in log, (run, name)
    output = mod / "screenshots"
    measurements = {name: sample(output / f"{name}.tga", boxes) for name, boxes in frames.items()}
    flat = [f"{name}/{region}" for name, results in measurements.items() for region, stats in results.items()
            if stats["colors"] < 5 or stats["dominant_fraction"] > .90]
    report = dict(renderer=backend, renderer_sha256=sha256(renderer.read_bytes()).hexdigest(),
                  vertex_lighting=vertex, world_cache=world_cache, model_cache=model_cache,
                  output=re.findall(r'Saber Trials display output: (.*?) \(', log), samples=measurements,
                  flat_regions=flat, captures={n: sha256((output / f"{n}.png").read_bytes()).hexdigest()
                                               for n in frames})
    (run / "character-world.json").write_text(json.dumps(report, indent=2) + "\n")
    if expect_failure:
        assert {"t800_endo-courtyard/lintel", "t800_endo-courtyard/skirting",
                "t800_endo-doorway/lintel"} <= set(flat), (run, flat)
        assert not any(n.startswith("kyle-") for n in flat), (run, flat)
    else:
        assert not flat, (run, flat)
    print("Flat world regions:", flat, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--renderer", type=Path, required=True)
    parser.add_argument("--vertex", type=int, choices=(0, 1), default=1)
    parser.add_argument("--world-cache", type=int, choices=(0, 1), default=0)
    parser.add_argument("--model-cache", type=int, choices=(0, 1), default=1)
    parser.add_argument("--hdr", choices=("auto", "off"), default="off")
    parser.add_argument("--expect-old-failure", action="store_true")
    args = parser.parse_args()
    check(args.renderer.resolve(), args.vertex, args.world_cache, args.model_cache, args.hdr, args.expect_old_failure)
