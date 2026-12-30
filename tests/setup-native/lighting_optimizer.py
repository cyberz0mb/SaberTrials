"""Exercise the shared lighting editor and the retail Classic links in an isolated client."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/compatibility/weather"))
from scene_check import at, tap, run_private, stage_private_runtime

MODES = {"rd-vulkan": (1280, 720), "rd-rend2": (1920, 810), "rd-vanilla": (640, 480)}


def click(x, y):
    return at(x, y) + tap("MOUSE1") + ["wait 8"]


def press(button):
    return [f"st_setupqa click {button}", "wait 6"]


def shot(name):
    return ["screenshot_tga " + name, "wait 10"]


def snapshot(tag, names):
    return [f"echo ST_LIGHT_BEGIN_{tag}", *("st_setupqa draft " + name for name in names),
            f"echo ST_LIGHT_END_{tag}"]


def read_draft(log, tag):
    block = log.split("ST_LIGHT_BEGIN_" + tag)[1].split("ST_LIGHT_END_" + tag)[0]
    return {name: (value, int(locked)) for name, value, locked in
            re.findall(r"ST_SETUP_DRAFT (\w+) value=([^\r\n ]*) disabled=(\d+)", block)}


def release_test_copies(run):
    # Keep the private log and settings. The binaries and raw captures are reproducible.
    run = run.resolve()
    if run.parent != (ROOT / "dist/vk-world").resolve() or not run.name.startswith("lighting-setup-"):
        raise ValueError(f"Unexpected private capture folder: {run}")
    mod = run / "game/SaberTrials"
    for folder, pattern in ((mod / "screenshots", "*.tga"), (mod / "client", "*.dll"),
                            (mod / "client", "*.exe"), (mod, "*.dll")):
        for path in folder.glob(pattern):
            path.unlink()


def check(renderer, engine, ui, before, renderer_dll=None, output=None):
    width, height = MODES[renderer]
    world = renderer != "rd-vanilla"
    dll = renderer + "_x86_64.dll"
    render = renderer_dll or ROOT / "client" / dll
    vulkan = render if renderer=="rd-vulkan" else ROOT / "client/rd-vulkan_x86_64.dll"
    same_drive = all(path.drive==ROOT.drive for path in (vulkan, engine, ui))
    run, mod, home, game, env = stage_private_runtime(
        vulkan, 0, "off", executable=engine, qa_ui=ui, prefix="lighting-setup-", link_binaries=same_drive)
    if renderer != "rd-vulkan":
        stage_binary = os.link if render.drive==ROOT.drive else shutil.copyfile
        stage_binary(render, mod / "client" / dll)
    fixture = {"cl_renderer": renderer, "r_customwidth": width, "r_customheight": height,
               "st_lightingMode": 0, "r_dynamiclight": 0, "cg_shadows": 0,
               "r_stSunMode": 1, "r_stSunHour": 7.5, "r_stShadowStrength": 47,
               "r_gamma": 1.1, "r_stWeather": 4, "r_stFogDensity": 17}
    if world:
        fixture.update(r_stLampLights=1, r_stLampReach=4, r_stEmissionLight=1, r_stBouncedLight=1,
                       r_stIndirectLight=1, r_stSunBrightness=1, r_stAmbientFill=0.025)
    for cfg in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with cfg.open("a") as file:
            for name, value in fixture.items():
                file.write(f'seta {name} "{value}"\n')
    for name in ("cl_renderer", "r_customwidth", "r_customheight"):
        game[game.index(name) + 1] = str(fixture[name])
    game[game.index("net_port") + 1] = str(29871 + list(MODES).index(renderer))
    managed = ["r_dynamiclight", "r_dynamicglow", "r_vertexLight", "r_intensity", "cg_shadows"]
    personal = ["r_gamma", "r_flares"]
    if world:
        managed += ["r_dlightMode", "r_stShadowStrength", "r_stBouncedLight", "r_stIndirectLight",
                    "r_stLampLights", "r_stLampReach", "r_stEmissionLight", "r_stModelPixelLight",
                    "r_stLampShadows", "r_stActorSunShadows", "r_stShadowSoftness", "r_stAmbientFill", "r_stSunBrightness"]
        personal += ["r_stSunMode", "r_stSunHour", "r_stWeather", "r_stFogDensity",
                     "r_enhancedModels", "r_stModelMotion", "r_stHairMotion"]
    if renderer=="rd-vulkan":
        managed += ["r_fbo", "r_bloom", "r_bloom_threshold", "r_bloom_intensity", "r_stWorldSunShadows",
                    "r_stSunShadowQuality", "r_stShadowDistance"]
        personal += ["r_stVulkanHDR", "r_stHDRPeak", "r_stHDRPaperWhite"]
    if renderer=="rd-rend2":
        managed += ["r_sunShadows", "r_shadowMapSize", "r_ssao", "r_hdr", "r_tonemap", "r_autoexposure",
                    "r_shadowCascadeZFar", "r_shadowFilter", "r_drawSunRays", "r_cubemapping",
                    "r_normalMapping", "r_specularMapping"]
        personal += ["r_floatLightmap"]
    controls = ["st_lightingMode", *managed, *personal]
    catalog = (ROOT / "dist/compat/frontend/codemp/ui/st_setup_catalog.h").read_text()
    names = re.findall(r'^ \{"([^"]+)"', catalog, re.M)
    light = 2200 + names.index("r_dynamiclight")
    glow = 2200 + names.index("r_dynamicglow")
    shadow = 2200 + names.index("cg_shadows")
    strength = 2400 + names.index("r_stShadowStrength")
    hit = lambda key, shown: f"st_setupqa asserthit {key} {int(shown)}"
    detail=press(4121) if world else []
    extra_captures=[]
    lighting, shadows = click(80, 188), click(80, 214)
    away = at(9, 140)
    startup = ["set developer 1", "set con_notifytime 0", "set fixedtime 16", "set st_menuTheme 1", "wait 75",
               "ui_openmenu setup_menu", "wait 24"]
    classic = ["set st_menuTheme 0", "wait 20", "ui_openmenu setup_menu", "wait 22"]
    if before:
        commands = (startup + lighting + away + shot("lighting") + shadows + away + shot("shadows")
                    + classic + away + shot("classic-video"))
    else:
        commands = startup + lighting + snapshot("base", controls) + click(465, 198)
        commands += [hit(light, False), "st_setupqa assertvar st_lightingMode 0"]
        commands += away + shot("lighting") + shadows + away + shot("shadows")
        commands += detail + [hit(shadow, False), hit(strength, False)] + snapshot("auto", controls)
        commands += ["st_setupqa focus 4112"] + tap("RIGHTARROW") + tap("ENTER") + ["wait 8"]
        commands += [hit(shadow, True), hit(strength, world)] + snapshot("seed", controls)
        if world:
            lamp_toggle=2200+names.index("r_stLampLights")
            lamp_slider=2400+names.index("r_stLampReach")
            lamp_edit=2200+names.index("r_stLampReach")
            # Every bounded page is captured. The lower scroll positions include
            # technical controls when a backend supplies more options than fit.
            for category,button in (("sources",4120),("sun-and-glow",4121),("materials",4122)):
                commands+=lighting+press(button)+away+shot(category)
                commands+=["st_setupqa scroll 9999","wait 6"]+away+shot(category+"-bottom")
                extra_captures.extend((category,category+"-bottom"))
            commands+=lighting+press(4120)+[hit(lamp_slider,True)]
            commands+=press(lamp_edit)+["st_setupqa text 537%"]+tap("ENTER")+["wait 5"]
            commands+=snapshot("typed",["r_stLampReach"])+press(lamp_toggle)+[hit(lamp_slider,False)]
            commands+=press(lamp_toggle)+[hit(lamp_slider,True),f"st_setupqa dragstart {lamp_slider} 0.72",
                                         "wait 25","st_setupLampReachPreview","st_setupqa assertvar r_stLampReach 4",
                                         "st_setupqa dragend","wait 25","st_setupqa assertvar st_setupLampReachPreview -1"]
            # Re-select Auto, then Manual to seed the same pending hardware settings
            # and isolate the character-shadow edit exercised below.
            commands+=press(4112)+press(4113)+shadows+press(4120)+away+shot("cast-shadows")
            commands+=detail+away+shot("shadow-detail")+["st_setupqa scroll 9999","wait 6"]+away+shot("shadow-detail-bottom")
            extra_captures.extend(("cast-shadows","shadow-detail","shadow-detail-bottom"))
            commands+=detail
        commands += press(shadow)
        if world:
            commands += [f"st_setupqa dragstart {strength} 0.78", "wait 24",
                         "st_setupShadowStrengthPreview", "st_setupqa dragend", "wait 24",
                         "st_setupqa assertvar st_setupShadowStrengthPreview -1"]
        commands += click(555, 198) + snapshot("edited", controls) + shot("manual")
        commands += ["st_setupqa assertvar cg_shadows 0"] + press(2901) + snapshot("cancel", controls)
        commands += press(shadow) + press(2902) + ["st_setupqa assertvar cg_shadows 1"]
        commands += click(465, 198) + ["st_setupqa click 2902", "st_setupqa continue optimizer-saved.cfg"]
        after = ["wait 85", "ui_openmenu setup_menu", "wait 18",
                 "st_setupqa assertvar st_lightingMode 1", f"st_setupqa assertvar st_activeRenderer {renderer}"]
        reopen = click(52, 454) + ["ui_openmenu setup_menu", "wait 18"]
        after += lighting + snapshot("saved", controls) + click(555, 198) + press(2902) + reopen
        after += shadows + detail + snapshot("manual_saved", controls) + press(shadow) + press(2902) + reopen
        after += shadows + detail + snapshot("edit_saved", controls) + click(465, 198)
        after += ["st_setupqa click 2902", "st_setupqa continue optimizer-classic.cfg"]
        (home / "optimizer-saved.cfg").write_text("\n".join(after) + "\n")
        retail = ["wait 85"] + classic + away + shot("classic-video")
        retail += click(422, 209) + [hit(4112, True), hit(light, False), "st_setupqa assertfocus 4112"]
        retail += shadows + away + shot("classic-shadows") + detail + click(555, 198) + [hit(shadow, True)]
        retail += press(2901) + click(52, 454)
        for identifier, y in ((light, 307), (glow, 321)):
            retail += click(200, 220) + click(422, y) + [hit(4112, True), f"st_setupqa assertfocus {identifier}"]
            retail += click(52, 454)
        retail += ["echo ST_LIGHTING_SETUP_DONE", "wait 15", "quit"]
        (home / "optimizer-classic.cfg").write_text("\n".join(retail) + "\n")
    if before:
        commands += ["echo ST_LIGHTING_SETUP_DONE", "wait 15", "quit"]
    (home / "optimizer.cfg").write_text("\n".join(commands) + "\n")
    rc = run_private(game + ["+exec", "optimizer.cfg"], mod.parent, env, timeout=155)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    failures = [line for line in log.splitlines() if "ST_SETUP_FAIL" in line]
    assert not failures and rc == 0 and "ST_LIGHTING_SETUP_DONE" in log, (run, rc, failures)
    report = {"renderer": renderer, "renderer_sha256": hashlib.sha256(render.read_bytes()).hexdigest(),
              "size": [width, height], "engine": hashlib.sha256(engine.read_bytes()).hexdigest(),
              "ui": hashlib.sha256(ui.read_bytes()).hexdigest()}
    if not before:
        states = {tag: read_draft(log, tag) for tag in
                  ("base", "auto", "seed", "edited", "cancel", "saved", "manual_saved", "edit_saved")}
        assert all(set(state) == set(controls) for state in states.values()), (run, states)
        base, auto, seed, edited, cancel, saved, manual_saved, edit_saved = states.values()
        assert base["st_lightingMode"] == ("0", 0) and auto["st_lightingMode"] == ("1", 0)
        assert seed["st_lightingMode"] == ("0", 0) and edited["st_lightingMode"] == ("0", 0)
        for name in managed:
            disabled=name in ("r_bloom_threshold","r_bloom_intensity") and seed.get("r_bloom")==("0",0)
            assert auto[name][1] == 1 and seed[name] == (auto[name][0], int(disabled)), (run, name, states)
        assert edited["cg_shadows"][0] != seed["cg_shadows"][0], (run, states)
        if world:
            assert read_draft(log,"typed")["r_stLampReach"]==("5.37",0),run
            held=re.search(r'Cvar st_setupLampReachPreview = "([0-9.]+)"',log)
            assert held and 5.6<float(held[1])<5.9,run
            assert 76 <= float(edited["r_stShadowStrength"][0]) <= 80
            assert re.search(r'Cvar st_setupShadowStrengthPreview = "7[6-9](?:\.\d*)?"', log), run
        for name in personal:
            assert len({state[name] for state in states.values()}) == 1 and base[name][1] == 0, (run, name, states)
        assert cancel == base and saved == auto and manual_saved == seed, (run, states)
        assert edit_saved == {**manual_saved, "cg_shadows": edited["cg_shadows"]}, (run, states)
        report["drafts"] = states
    evidence = (output or ROOT/"dist/verification/lighting-optimizer/menu") / renderer / ("before" if before else "candidate")
    evidence.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(ROOT / "dist/compat/weather-tools"))
    from PIL import Image
    captures = ("lighting", "shadows", "classic-video") if before else (
        "lighting", "shadows", "manual", "classic-video", "classic-shadows")
    for name in (*captures,*extra_captures):
        path = mod / "screenshots" / (name + ".tga")
        with Image.open(path) as frame:
            assert frame.size == (width, height), (run, frame.size)
            frame.convert("RGB").save(evidence / (path.stem + ".png"))
    (evidence / "interaction.json").write_text(json.dumps(report, indent=2) + "\n")
    release_test_copies(run)
    print(evidence)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", choices=MODES)
    parser.add_argument("engine", type=Path)
    parser.add_argument("ui", type=Path)
    parser.add_argument("--before", action="store_true")
    parser.add_argument("--renderer-dll", type=Path, help="Candidate renderer to use in the isolated client.")
    parser.add_argument("--output",type=Path,help="Directory for this candidate's screenshots and interaction evidence.")
    args = parser.parse_args()
    check(args.renderer, args.engine.resolve(), args.ui.resolve(), args.before,
          args.renderer_dll.resolve() if args.renderer_dll else None,args.output)
