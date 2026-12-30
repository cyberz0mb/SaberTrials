"""Exercise real input and capture a second player's view on loopback."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from world_frames import run_private, stage_private_runtime


class Controller:
    def __init__(self, home):
        self.home = home
        self.step = 0
        home.mkdir(parents=True, exist_ok=True)
        for index in range(32):
            (home / f"gate{index}.cfg").write_text("// waiting for next action\n")

    @staticmethod
    def poll(index):
        return f'set st_gate "wait 10; exec gate{index}.cfg; vstr st_gate"'

    def send(self, *actions):
        path = self.home / f"gate{self.step}.cfg"
        marker = f"STATUS_GATE_DONE_{self.step:02d}"
        self.step += 1
        pending = path.with_suffix(".pending")
        pending.write_text("\n".join((*actions, self.poll(self.step), "echo " + marker, "")))
        os.replace(pending, path)
        self.wait(marker)

    def wait(self, text, timeout=70):
        limit = time.monotonic() + timeout
        log = self.home / "qconsole.log"
        while time.monotonic() < limit:
            if log.is_file() and text in log.read_text(errors="replace"):
                return
            time.sleep(.12)
        raise RuntimeError(f"Missing {text} in {log}")

    def log(self):
        return re.sub(r"\^[0-9]", "", (self.home / "qconsole.log").read_text(errors="replace"))


def start_retail_server(run, game, port, module, *, settings=None):
    server = run / "dedicated"
    base = server / "base"
    base.mkdir(parents=True)
    for n in range(4):
        name = f"assets{n}.pk3"
        os.link(ROOT.parent/"base"/name,base/name)
    with zipfile.ZipFile(base/"assets3.pk3") as pak:
        (base/"jampgamex86.dll").write_bytes(pak.read("jampgamex86.dll"))
    if game=="japlus":
        directory=server/game
        directory.mkdir()
        shutil.copyfile(module,directory/"jampgamex86.dll")
        for pak in (ROOT.parent/game).glob("*.pk3"):
            os.link(pak.resolve(),directory/pak.name)
        anim=ROOT.parent/"base/japlus_gla_anims.pk3"
        if anim.exists():
            os.link(anim.resolve(),base/anim.name)
    exe=server/"jampDed.exe"
    shutil.copyfile(ROOT.parent/"jampDed.exe",exe)
    # The retail executable tokenizes absolute paths containing spaces itself.
    opts=dict(fs_basepath=".",fs_homepath=".",
              net_ip="127.0.0.1",net_port=port,dedicated=1,sv_maxclients=4,sv_pure=0,
              g_doWarmup=0,g_gametype=0,g_spawnInvulnerability=0,logfile=2)
    if game!="base": opts["fs_game"]=game
    if settings: opts.update(settings)
    command=[str(exe)]
    for name,value in opts.items(): command+=["+set",name,str(value)]
    command+=["+devmap","mp/ffa3"]
    startup=subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    proc=subprocess.Popen(command,cwd=server,creationflags=subprocess.CREATE_NO_WINDOW,startupinfo=startup)
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
            sock.settimeout(.3)
            for _ in range(100):
                sock.sendto(b"\xff\xff\xff\xffgetstatus\n",("127.0.0.1",port))
                try:
                    if b"statusResponse" in sock.recv(16384): return proc
                except (TimeoutError, ConnectionResetError): pass
                if proc.poll() is not None: break
                time.sleep(.1)
        raise RuntimeError(f"Retail {game} server did not start in {server}")
    except BaseException:
        if proc.poll() is None: proc.terminate()
        proc.wait(timeout=10)
        raise


def main(args):
    run, mod, host_home, params, env = stage_private_runtime(
        args.renderer.resolve(), 0, "off", executable=args.engine.resolve(),
        qa_ui=args.ui.resolve(), prefix="status-peer-")
    binary = mod / "client"
    shutil.copyfile(args.cgame, mod / "cgamex86_64.dll")
    for kind, folder in (("stock", "stock-build"), ("ja-compat", "ja-build")):
        (binary / kind).mkdir()
        shutil.copyfile(ROOT/"dist/compat"/folder/"Release/cgamex86_64.dll",binary/kind/"cgamex86_64.dll")
    shutil.copyfile(ROOT/"client/stock/uix86_64.dll",binary/"stock/uix86_64.dll")
    gamedir = mod if args.game == "SaberTrials" else mod.parent/args.game
    if args.game == "japlus":
        gamedir.mkdir(exist_ok=True)
        for pak in (ROOT.parent/"japlus").glob("*.pk3"):
            os.link(pak.resolve(),gamedir/pak.name)
    host_home = host_home.parent / args.game
    host = Controller(host_home)
    guest = Controller(run/"reader"/args.game)
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1",0))
        port = sock.getsockname()[1]
    common = ["set developer 1","set com_maxfps 60","set com_maxfpsUnfocused 60",
              "set com_maxfpsMinimized 60", "set cg_draw2D 0","set cg_drawGun 0","set cg_thirdPerson 0",
              "set cg_drawFriend 0","set st_menuTheme 1","set st_chatAppearance 0","set con_notifytime 0"]
    enter = ["wait 100","st_emoteuiqa resume","team free","wait 45","forcechanged","wait 35",
             "st_emoteuiqa resume"]
    def script(client, start, position, spectate=False):
        launch=["wait 150","st_emoteuiqa resume","team spectator","wait 40"] if spectate else enter
        (client.home/"status-test.cfg").write_text("\n".join(common+start+launch+[
            "wait 20",f"setviewpos {position}",
            "wait 150","viewpos","echo ST_PEER_READY",client.poll(0),"vstr st_gate",""]))
    external=args.game!="SaberTrials"
    connect=f"connect 127.0.0.1:{port}"
    host_start=[connect] if external else ["set sv_maxclients 4","set g_doWarmup 0","set sv_pure 0",
                "set g_spawnInvulnerability 0",'set sv_master1 ""',"set g_gametype 0","devmap mp/ffa3"]
    script(host,["set name Sender"]+host_start,"704 -1135 96 90")
    script(guest,["set name Observer",f"connect 127.0.0.1:{port}"],"704 -825 -46 270",True)
    def launch(ctrl,local_port):
        cmd=list(params)
        for key,val in (("fs_game",args.game),("fs_homepath",str(ctrl.home.parent)),("net_port",str(local_port))):
            cmd[cmd.index(key)+1]=val
        cmd.extend(("+set","developer","1","+set","cl_allowDownload","0","+exec","status-test.cfg"))
        return run_private(cmd,mod.parent,{**env,"LOCALAPPDATA":str(ctrl.home.parent/"local")},230)
    with ThreadPoolExecutor(max_workers=2) as pool:
        dedicated=start_retail_server(run,args.game,port,args.server_module) if external else None
        writer=pool.submit(launch,host,port-2 if external else port)
        reader=None
        try:
            host.wait("ST_PEER_READY")
            reader=pool.submit(launch,guest,port+1 if port<65534 else port-1)
            guest.wait("ST_PEER_READY")
            if external:
                # Both clients have now finished the retail server's handshake.
                host.send("cmd team free","wait 40","cmd forcechanged","wait 20",
                          "cmd setviewpos 704 -1135 96 90","wait 100","viewpos")
            if external:
                # Retail mods place free spectators at their own map camera.
                # Their follow command gives the reader the sender's real position.
                guest.send("cmd follow Sender", "set cg_thirdPerson 1",
                           "set cg_thirdPersonRange 155", "set cg_thirdPersonVertOffset 12",
                           "wait 60", "viewpos")
            else:
                # Teleport applies a forward impulse. Aim from the settled position.
                pos=re.findall(r"maps/mp/ffa3\.bsp \((-?\d+) (-?\d+) (-?\d+)\)",host.log())
                if not pos: raise RuntimeError("Actor position missing after entering the arena")
                x,y,z=map(int,pos[-1])
                guest.send("cmd team spectator","wait 20",f"cmd setviewpos {x} {y+315} {z-32} 270",
                           "wait 45","viewpos")
            # Real console/menu input, with the reader in the world throughout.
            def capture(name, expected=None):
                guest.send(f"echo BEGIN_{name}","configstrings",f"echo END_{name}",
                           f"screenshot_tga status-{name}","wait 2")
                section=guest.log().split(f"BEGIN_{name}")[-1].split(f"END_{name}")[0]
                players=[line for line in section.splitlines() if "Sender" in line and "\\c2\\" in line]
                assert players, f"Reader did not receive Sender's config in {name}"
                assert "\\t\\0\\" in players[0], f"Actor is outside the arena in {name}"
                match=re.search(r"\\c[12]\\[0-9]+~([tjsa])",players[0])
                assert (match.group(1) if match else None)==expected,(name,players[0])
                print("Peer", name, expected or "present", flush=True)
            idle_marker = "t" if external else None
            capture("baseline", idle_marker)
            # This calls the command bound to Enter. Synthetic bindings queue at
            # the end of the engine's command buffer behind our test gate.
            host.send("messagemode","wait 40","cl_stPlayerStatus")
            time.sleep(.4)
            capture("typing","t")
            guest.send("set st_menuTheme 0","wait 24","screenshot_tga status-classic","wait 3","set st_menuTheme 1")
            host.send("st_emoteinputqa ESCAPE 1","st_emoteinputqa ESCAPE 0","wait 12",
                      "togglemenu","wait 50","cl_stPlayerStatus")
            time.sleep(6.2)
            capture("jedi","j")
            host.send("set st_pauseHolocron 1","wait 80","cl_stPlayerStatus")
            time.sleep(6.2)
            capture("sith","s")
            if args.afk:
                host.send("st_emoteuiqa resume","set cl_run 0")
                time.sleep(60.8)
                capture("away","a")
                host.send("st_emoteinputqa motion 9 0","wait 10")
                time.sleep(.5)
                capture("returned", idle_marker)
        finally:
            for ctrl,job in ((guest,reader),(host,writer)):
                if job and not job.done():
                    path=ctrl.home/f"gate{ctrl.step}.cfg"
                    path.write_text("quit\n")
            if dedicated and dedicated.poll() is None:
                dedicated.terminate()
                dedicated.wait(timeout=10)
        assert writer.result()==0 and reader.result()==0


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game",choices=("SaberTrials","base","japlus"),default="SaberTrials")
    p.add_argument("--server-module",type=Path)
    p.add_argument("--afk",action="store_true")
    p.add_argument("--engine",type=Path,default=ROOT/"dist/compat/build/Release/openjk.x86_64.exe")
    p.add_argument("--renderer",type=Path,default=ROOT/"client/rd-vulkan_x86_64.dll")
    p.add_argument("--ui",type=Path,default=ROOT/"dist/compat/ui-build/Release/uix86_64.dll")
    p.add_argument("--cgame",type=Path,default=ROOT/"dist/menu-audit-20261123/cgame-build/Release/cgamex86_64.dll")
    options=p.parse_args()
    if options.game=="japlus" and not options.server_module:
        p.error("--game japlus requires its server module")
    main(options)
