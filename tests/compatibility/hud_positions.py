"""Capture the gameplay HUD through the shipping client on a private desktop."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
sys.path.insert(0, str(ROOT / "dist/compat/weather-tools"))
from PIL import Image, ImageChops
from world_frames import stage_private_runtime, run_private
from player_status import start_retail_server


def verify_positions(report, width, height):
    aspect = (height/480) / (width/640)
    for scale in (75,100,125):
        speed, graph, alone = (report[f"scale{scale}-{part}"] for part in ("speed","graph","speed-alone"))
        assert speed and graph and alone, f"A selected widget is missing at {scale}%"
        graph_bottom = 467 - 53*scale/100 - 6
        graph_top = graph_bottom - 24
        center = 29 * aspect
        assert abs((speed[0]+speed[2])/2-center) <= 2, (scale,"alignment",speed,center)
        assert abs((graph[0]+graph[2])/2-center) <= 2, (scale,"graph",graph)
        assert graph_top - 11 <= speed[1] < speed[3] <= graph_top - 2, (scale,"gap",speed,graph)
        assert 2 <= speed[3]-speed[1] <= 7 and speed[2]-speed[0]<36*aspect, (scale,"compact type",speed)
        assert abs(alone[1]-speed[1]-27) <= 2 and abs(graph[3]-graph_bottom)<=2, (scale,"collapse",alone,graph)


def measure_frames(output, phase, w, h, report):
    for scale in (75,100,125):
        prefix = f"scale{scale}-"
        def frame(tag):
            with Image.open(output/(prefix+tag+".png")) as image:
                return image.convert("RGB")
        for name, on, off in (("speed", "both", "graph"), ("graph", "graph", "clean"), ("speed-alone", "speed", "clean")):
            after, before = frame(on), frame(off)
            if name=="graph":
                # On dark walls the translucent graph's selected background can
                # differ by only a few levels. Its blue timing samples are brighter.
                box=(0, int(h*.67), int(w*.11), int(h*.89))
            elif phase=="before":
                box=(int(w*.445), int(h*402/480), int(w*.555), int(h*415/480))
            else:
                box=(0, int(h*.62), int(w*.17), int(h*.91))
            a,b=after.crop(box),before.crop(box)
            diff=ImageChops.difference(a,b)
            if name=="graph":
                dr,dg,db=diff.split()
                mask=ImageChops.lighter(dr,ImageChops.lighter(dg,db)).point(lambda v: 255 if v>3 else 0)
            else:
                mask=diff.convert("L").point(lambda v: 255 if v>20 else 0)
                red,green,blue=a.split()
                cyan=ImageChops.subtract(blue,red).point(lambda v: 255 if v>66 else 0)
                bright=green.point(lambda v: 255 if v>110 else 0)
                mask=ImageChops.multiply(mask,ImageChops.multiply(cyan,bright))
            bounds=mask.getbbox()
            if bounds:
                bounds=[round((x+box[i%2])*(640/w if i%2==0 else 480/h),1) for i,x in enumerate(bounds)]
            report[prefix+name]=bounds
    (output/"measurements.json").write_text(json.dumps(report,indent=2)+"\n")
    if phase=="after": verify_positions(report,w,h)
    return report


def preview_commands(prefix, match):
    def point(x,y):
        return ["st_emoteinputqa motion -1000 -1000",f"st_emoteinputqa motion {x} {y}","wait 3"]
    def click(x,y):
        return point(x,y)+["st_emoteinputqa MOUSE1 1","st_emoteinputqa MOUSE1 0","wait 12"]
    def slider(name,y):
        return point(484,y)+["st_emoteinputqa MOUSE1 1","wait 30",f"screenshot_tga {prefix}-{name}",
                             "wait 3","st_emoteinputqa MOUSE1 0","wait 30"]
    commands=["set st_trainSpeed 1","set st_trainKeys 1","set cg_lagometer 1",
              "set st_portraitPosition 1","set st_portraitSize 120","set st_hudScale 100","wait 75"]
    if match: commands+=["togglemenu","wait 12"]
    commands+=["ui_openmenu "+("ingame_setup" if match else "setup_menu"),"wait 16"]+click(205,123)
    commands+=click(82,162)+slider("hud",225)+click(82,213)+slider("portrait",280)
    return commands+["st_emoteuiqa resume","wait 18"]


def capture(args):
    w, h = map(int, args.size.split("x"))
    run, trials, home, command, env = stage_private_runtime(
        ROOT / "client/rd-vulkan_x86_64.dll", 0, "off", executable=args.engine,
        qa_ui=args.ui, prefix="hud-layout-")
    game = trials if args.game == "SaberTrials" else trials.parent/args.game
    server = None
    output = args.output / args.phase / f"{args.game}-{args.mode}-{w}x{h}"
    output.mkdir(exist_ok=True, parents=True)
    try:
        shutil.copyfile(args.cgame, trials/"cgamex86_64.dll")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        for key, value in (("net_port", 0), ("fs_game", args.game), ("r_customwidth", w), ("r_customheight", h)):
            command[command.index(key)+1] = str(value)
        config = home/"openjk.cfg"
        prefs = config.read_text().replace('r_customwidth "640"', f'r_customwidth "{w}"').replace(
            'r_customheight "480"', f'r_customheight "{h}"')
        config.write_text(prefs)
        foreign = args.game != "SaberTrials"
        if foreign:
            game.mkdir(exist_ok=True)
            for folder, module in (("stock", args.stock), ("ja-compat", args.ja)):
                dst = trials/"client"/folder
                dst.mkdir()
                shutil.copyfile(module, dst/"cgamex86_64.dll")
            shutil.copyfile(ROOT/"client/stock/uix86_64.dll", trials/"client/stock/uix86_64.dll")
            if args.game == "japlus":
                for pak in (ROOT.parent/"japlus").glob("*.pk3"):
                    os.link(pak.resolve(), game/pak.name)
            home = home.parent/args.game
            home.mkdir(exist_ok=True)
            (home/"openjk.cfg").write_text(prefs)
            server = start_retail_server(run, args.game, port, args.server_module)
        group = args.mode in ("team","multiteam")
        team = "red" if group else "free"
        steps = ["set developer 1", 'set sv_master1 ""', "set con_notifytime 0", "set cg_centertime 0", "set name LayoutTester",
                 "set cg_chatbox 0", "set cg_draw2d 1", "set cg_drawStatus 1", "set cg_drawScores 1",
                 "set cg_drawEnemyInfo 1", "set cg_drawgun 0", "set cg_thirdperson 0", "set cg_drawSnapshot 0",
                 "set st_menuTheme 1", "set st_hudStyle 1", "set st_personalHud 1", "set st_portraitMode 1",
                 "set st_portraitTarget 1", "set model kyle/default", "set r_stWeather 1", "set cg_drawFPS 1",
                 "set st_netStats 1", "set st_trainPitch 0", "set st_trainStrafe 0", "set g_doWarmup 0",
                 "set g_spawnInvulnerability 0", "set g_warmup 0", "set cg_drawRadar 0", "set bot_minplayers 0"]
        if args.previews:
            steps+=preview_commands("title-preview",False)
        if foreign:
            steps += [f"connect 127.0.0.1:{port}", "wait 170", "st_emoteuiqa resume", "cmd team free",
                      "wait 65", "cmd forcechanged", "wait 80", "st_emoteuiqa resume",
                      # Retail restricts rapid team changes while the first player profile is registering.
                      "wait 600", "cmd team free", "wait 45", "cmd forcechanged", "wait 80", "st_emoteuiqa resume"]
        else:
            steps += [f"set g_gametype {6 if group else 0}", f"set g_tffaTeams {6 if args.mode=='multiteam' else 2}",
                      "devmap mp/ffa3", "wait 125", f"team {team}",
                      "wait 55", "forcechanged", "wait 45", "devmap mp/ffa3", "wait 120",
                      "st_emoteuiqa resume", f"team {team}", "wait 45"]
        steps += ["st_emoteuiqa resume", "set cg_drawTeamOverlay 2"]
        if group:
            steps += ['addbot "Kyle Katarn" 1 red', "wait 90"]
        # A settled first-person camera permits paired on/off pixel measurements.
        steps += ["cmd setviewpos 728 1424 -32 225", "wait 230", "viewpos", "echo HUD_STATE", "configstrings", "echo HUD_STATE_END"]
        def shot(name):
            return ["wait 4", "screenshot_tga "+name, "wait 3"]
        cases = [(75, 48, 0), (100, 80, 1), (125, 144, 1)]
        for scale, size, position in cases:
            key = f"scale{scale}"
            steps += [f"set st_hudScale {scale}", f"set st_portraitSize {size}", f"set st_portraitPosition {position}",
                      "set st_trainKeys 0", "set st_trainSnap 0", "set st_trainSpeed 0", "set cg_lagometer 0"] + shot(key+"-clean")
            steps += ["set cg_lagometer 1"] + shot(key+"-graph")
            steps += ["set st_trainSpeed 1"] + shot(key+"-both")
            steps += ["set cg_lagometer 0"] + shot(key+"-speed")
            steps += ["set cg_lagometer 1", "set st_trainKeys 1", "set st_trainSnap 1"] + shot(key+"-training")
        steps += ["set st_trainKeys 0", "set st_trainSnap 0", "set st_hudStyle 0", "set st_personalHud 0",
                  "set st_menuTheme 0", "set st_trainSpeed 0"] + shot("classic-graph")
        steps += ["set st_trainSpeed 1"] + shot("classic-both")
        steps += ["set st_hudStyle 3", "set st_personalHud 3"] + shot("outcast-both")
        if group:
            steps += ["set st_menuTheme 1", "set st_hudStyle 1", "set cg_drawTeamOverlay 3",
                      "set st_trainKeys 1", "set st_trainSnap 1", "set st_portraitPosition 1"] + shot("team-left")
            steps += ["set cg_chatbox 10000", "say Ready on the bridge", "wait 90", "say Joining the team now",
                      "wait 90", "messagemode"] + shot("team-left-chat") + ["st_emoteinputqa ESCAPE 1","st_emoteinputqa ESCAPE 0","wait 10"]
        if args.previews:
            steps+=["set st_menuTheme 1","set st_personalHud 1","set st_hudStyle 1"]+preview_commands("match-preview",True)
        steps += ["set st_menuTheme 1", "set st_hudStyle 1", "set st_personalHud 1", "set st_portraitPosition 1",
                  "wait 580" if foreign else "wait 8", "cmd team spectator", "wait 100"] + shot("spectator-bottom")
        steps += ["echo HUD_LAYOUT_FINISHED", "wait 2", "quit"]
        (home/"hud-layout.cfg").write_text("\n".join(steps)+"\n")
        result = run_private(command+["+set","bot_enable","1","+exec","hud-layout.cfg"], trials.parent, env, timeout=150)
        log = re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
        if result or "HUD_LAYOUT_FINISHED" not in log:
            raise RuntimeError(f"HUD session returned {result} in {run}")
        for path in (game/"screenshots").glob("*.tga"):
            with Image.open(path) as im:
                assert im.size == (w,h)
                im.save(output/(path.stem+".png"))
        report = {"engine":hashlib.sha256((trials/"client/SaberTrials.x86_64.exe").read_bytes()).hexdigest(),
                  "module":hashlib.sha256((args.ja if args.game=="japlus" else args.stock if foreign else args.cgame).read_bytes()).hexdigest()}
        print(json.dumps(measure_frames(output,args.phase,w,h,report)), flush=True)
    finally:
        if server is not None and server.poll() is None:
            server.terminate()
            server.wait(timeout=10)
        log = home/"qconsole.log"
        if log.is_file():
            shutil.copyfile(log,output/"session.log")
        # Only this private session is disposable. Its package files are hard links.
        target = run.resolve()
        if target.parent == (ROOT/"dist/vk-world").resolve() and target.name.startswith("hud-layout-"):
            shutil.rmtree(target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=("before","after"))
    parser.add_argument("--size", default="640x480")
    parser.add_argument("--mode", choices=("ffa","team","multiteam"), default="ffa")
    parser.add_argument("--game", choices=("SaberTrials","base","japlus"), default="SaberTrials")
    parser.add_argument("--engine", type=Path, default=ROOT/"client/SaberTrials.x86_64.exe")
    parser.add_argument("--ui", type=Path, default=ROOT/"client/SaberTrialsUI.x86_64.dll")
    parser.add_argument("--cgame", type=Path, default=ROOT/"cgamex86_64.dll")
    parser.add_argument("--stock", type=Path, default=ROOT/"client/stock/cgamex86_64.dll")
    parser.add_argument("--ja", type=Path, default=ROOT/"client/ja-compat/cgamex86_64.dll")
    parser.add_argument("--server-module", type=Path)
    parser.add_argument("--previews", action="store_true")
    parser.add_argument("--output", type=Path, default=ROOT/"dist/verification/hud-layout-1.21")
    args = parser.parse_args()
    if args.game=="japlus" and not args.server_module:
        parser.error("JA+ needs its retail server module")
    capture(args)
