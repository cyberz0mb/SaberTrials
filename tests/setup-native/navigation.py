"""Capture the actual Setup menu with shipping mouse input in an isolated profile."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/compatibility/weather"))
from scene_check import at, tap, run_private, stage_private_runtime


def click(x, y):
    return at(x, y) + tap("MOUSE1") + ["wait 15"]


def exercise(mod, home):
    header=(ROOT/"dist/compat/frontend/codemp/ui/st_setup_catalog.h").read_text()
    names=re.findall(r'^ \{"([^"]+)"',header,re.M)
    def hit(identifier,expected):
        return f"st_setupqa asserthit {identifier} {int(expected)}"
    def press(identifier):
        return [f"st_setupqa click {identifier}","wait 4"]
    def search(phrase,name,expected,open_result=False):
        identifier=2600+names.index(name)
        commands=press(2100)+[f"st_setupqa text {phrase}","wait 6",hit(identifier,expected)]
        return commands+(press(identifier) if open_result else tap("ESCAPE")+["wait 6"])
    def choose(backend):
        return press(4100+("rd-vulkan","rd-rend2","rd-vanilla").index(backend))
    commands=[]
    for backend in ("rd-rend2","rd-vanilla","rd-vulkan"):
        commands+=choose(backend)+[hit(4003,backend!="rd-vanilla")]
        for name,show in (("r_floatLightmap",backend=="rd-rend2"),("r_stVulkanHDR",backend=="rd-vulkan"),
                          ("r_stDust",backend!="rd-vanilla"),("r_flares",True)):
            commands+=search(name,name,show)
        commands+=search("hair","r_stHairMotion",backend!="rd-vanilla")
        commands+=["st_setupqa assertvar st_activeRenderer rd-vulkan"]
    commands+=search("cloth","r_stModelMotion",True,True)+[hit(4110,True),hit(4111,True)]
    commands+=press(4110)+press(4111)+["st_setupqa assertdirty 1"]+press(2902)+["st_setupqa assertvar r_stModelMotion 0"]
    commands+=press(4110)+press(2901)+["st_setupqa assertvar r_stModelMotion 0"]
    # Physical renderer restarts recreate the UI. Resume from an independent config
    # at each boundary, exactly as the display confirmation path does at startup.
    sequence=("rd-vanilla","rd-rend2","rd-vulkan")
    for idx,backend in enumerate(sequence):
        continuation=f"layout-step-{idx}.cfg"
        commands+=choose(backend)+press(2902)[:1]+["st_setupqa continue "+continuation]
        out=home/("layout-step-"+str(idx-1)+".cfg") if idx else None
        if out: out.write_text("\n".join(commands)+"\n")
        else: start=commands
        commands=["wait 65","ui_openmenu setup_menu","wait 12",
                  f"st_setupqa assertvar st_activeRenderer {backend}",*press(3201),
                  f"st_setupqa assertvar cl_renderer {backend}",hit(4003,backend!="rd-vanilla")]
    # These two controls use different numeric conventions in Vulkan and OpenGL.
    commands+=search("r_swapInterval","r_swapInterval",True,True)
    for _ in range(3):commands+=press(2200+names.index("r_swapInterval"))
    commands+=search("r_ext_texture_filter_anisotropic","r_ext_texture_filter_anisotropic",True,True)
    commands+=["st_setupqa set r_ext_texture_filter_anisotropic 8","st_setupqa assertdirty 1",
               "st_setupqa click 2902","st_setupqa continue layout-sampler.cfg"]
    (home/"layout-step-2.cfg").write_text("\n".join(commands)+"\n")
    (home/"layout-sampler.cfg").write_text("\n".join(["wait 65","st_setupqa assertvar st_activeRenderer rd-vulkan",
        "st_setupqa assertvar r_swapInterval 3","st_setupqa assertvar r_ext_max_anisotropy 8","echo ST_SETUP_SWITCH_COMPLETE","quit"])+"\n")
    return start


def capture(args):
    engine = args.engine.resolve()
    ui = args.ui.resolve()
    run, mod, home, command, env = stage_private_runtime(
        ROOT / "client/rd-vulkan_x86_64.dll", 0, "off", executable=engine,
        qa_ui=ui, prefix="setup-layout-")
    for backend in ("rd-vanilla", "rd-rend2"):
        dll = backend + "_x86_64.dll"
        os.link(ROOT / "client" / dll, mod / "client" / dll)
    for name, value in (("cl_renderer", args.renderer), ("r_customwidth", args.width),
                        ("r_customheight", args.height)):
        command[command.index(name) + 1] = str(value)
    for cfg in (home/"openjk.cfg",home.parent/"base/openjk.cfg"):
        cfg.write_text(cfg.read_text().replace('cl_renderer "rd-vulkan"',f'cl_renderer "{args.renderer}"'))
    script = ["set developer 1", "set con_notifytime 0", "set st_menuTheme 1",
              "wait 65", "ui_openmenu setup_menu", "wait 25"]
    def shot(name):
        script.extend(["screenshot_tga " + name, "wait 4"])
    if args.classic:
        # Follow the actual retail Video rows with the cursor. Each route should
        # open the matching rich page and Back should restore the retail layout.
        script=["set developer 1","set con_notifytime 0","set st_menuTheme 0",
                "wait 65","ui_openmenu setup_menu","wait 25"]
        rows=[("graphics",194)]
        if args.renderer=="rd-vulkan":
            rows.extend((("hdr",237),("sync",335),("glow",321)))
        for name,y in rows:
            if name=="glow":
                script+=click(200,220)
            shot("retail-"+name)
            script+=click(422,y)+["st_setupqa asserthit 4100 1"]
            shot("opened-"+name)
            script+=click(50,453)
    elif args.exercise:
        script+=exercise(mod,home)
    elif args.before:
        shot("display")
        script += click(194, 129)
        shot("interface")
    else:
        pages=["display","lighting","shadows","world","details","textures"]
        if args.renderer=="rd-vanilla": pages.remove("world")
        for idx,name in enumerate(pages):
            script += click(82, 162 + 26 * idx)
            shot(name)
        script += click(205, 123)
        shot("interface")
        script += click(82, 188)
        shot("chat")
    if not args.exercise:
        script += ["st_activeRenderer","echo ST_SETUP_LAYOUT_COMPLETE", "wait 3", "quit"]
    (home / "layout.cfg").write_text("\n".join(script) + "\n")
    code = run_private(command + ["+exec", "layout.cfg"], mod.parent, env, timeout=95)
    log = (home / "qconsole.log").read_text(errors="replace")
    marker="ST_SETUP_SWITCH_COMPLETE" if args.exercise else "ST_SETUP_LAYOUT_COMPLETE"
    if code or marker not in log or "ST_SETUP_FAIL" in log or 'Unknown command "st_setupqa' in log:
        raise RuntimeError(f"Missing completed Setup capture in {run}")
    if not args.exercise:
        assert f'Cvar st_activeRenderer = "{args.renderer}"' in re.sub(r"\^[0-9]","",log)
    output = ROOT / "dist/verification/setup-navigation-1.21" / (
        ("classic" if args.classic else "before" if args.before else "after") + f"-{args.renderer}-{args.width}x{args.height}")
    output.mkdir(parents=True, exist_ok=True)
    if args.exercise:
        report={"filter_and_search":["rd-vulkan","rd-rend2","rd-vanilla"],"restarted_and_confirmed":3,
                "vulkan_presentation_and_sampler":{"requested_mode":"mailbox","anisotropy":8},
                "engine_sha256":hashlib.sha256(engine.read_bytes()).hexdigest(),
                "qa_ui_sha256":hashlib.sha256(ui.read_bytes()).hexdigest()}
        (output.parent/"renderer-switch.json").write_text(json.dumps(report,indent=2)+"\n")
        print(marker)
        return
    sys.path.insert(0, str(ROOT / "dist/compat/weather-tools"))
    from PIL import Image
    for path in (mod / "screenshots").glob("*.tga"):
        with Image.open(path) as frame:
            frame.convert("RGB").save(output / (path.stem + ".png"))
    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, default=ROOT / "client/SaberTrials.x86_64.exe")
    parser.add_argument("--ui", type=Path, default=ROOT / "client/SaberTrialsUI.x86_64.dll")
    parser.add_argument("--renderer", choices=("rd-vulkan", "rd-rend2", "rd-vanilla"), default="rd-vulkan")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--height", type=int, default=720)
    parser.add_argument("--before", action="store_true")
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument("--exercise",action="store_true",help="Use a QA UI to verify filtering, Apply and three actual renderer restarts.")
    mode.add_argument("--classic",action="store_true",help="Use a QA UI to verify the original JKA Video menu routes.")
    capture(parser.parse_args())
