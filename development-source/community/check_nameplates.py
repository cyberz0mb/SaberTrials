"""Private loopback nameplate checks on mp/ffa3. Compare actual game framebuffers."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import json
import os
import re
import shutil
import time
import sys
import tempfile
from PIL import Image
from check_profile import ROOT,stage,clean,run_private,click
sys.path.insert(0,str(ROOT/"tests/compatibility"))
from player_status import start_retail_server

def text(client):
    p=client[2]/"qconsole.log"
    return p.read_text(errors="replace") if p.exists() else ""

def until(client,token,seconds=45):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        if token in text(client):return
        time.sleep(.12)
    raise RuntimeError(str(client[0])+" timed out on "+token)

def command(client,label,body):
    actions=client[2]/"actions.cfg";temp=actions.with_suffix(".input")
    temp.write_text(body+"\necho ST_CAPTURE_"+label+"\n");os.replace(temp,actions)
    until(client,"ST_CAPTURE_"+label)
    temp.write_text("// idle\n");os.replace(temp,actions)

def peer(qa,kit,role,label,port,hosting):
    c=stage(qa,kit,"rd-vulkan",640,480,role,label)
    run,mod,home,args,env=c
    if role!="trials":
        gamedir="base" if role=="base" else "japlus"
        basepath=mod.parent;profile=home.parent;home=profile/gamedir;home.mkdir(exist_ok=True)
        foreign=basepath/gamedir;foreign.mkdir(exist_ok=True)
        args[args.index("fs_game")+1]=gamedir
        band=mod/"client"/("stock" if role=="base" else "ja-compat");band.mkdir(exist_ok=True)
        shutil.copyfile(kit/role/"build/Release/cgamex86_64.dll",band/"cgamex86_64.dll")
        # The stock UI is needed before we enter a foreign-server game. The
        # installed launcher supplies this library under its stock package.
        stock=mod/"client/stock";stock.mkdir(exist_ok=True)
        shutil.copyfile(ROOT/"client/stock/uix86_64.dll",stock/"uix86_64.dll")
        shutil.copyfile(ROOT/"client/stock/uix86_64.dll",foreign/"uix86_64.dll")
        shutil.copyfile(kit/role/"build/Release/cgamex86_64.dll",foreign/"cgamex86_64.dll")
        (home/"openjk.cfg").write_bytes((profile/"SaberTrials/openjk.cfg").read_bytes())
        q=ROOT.parent/gamedir
        if role=="ja" and foreign.stat().st_dev==q.stat().st_dev:
            for item in q.glob("*.pk3"):
                dst=foreign/item.name
                if not dst.exists():os.link(item,dst)
        c=run,foreign,home,args,env
    args[args.index("net_port")+1]=str(port+(0 if hosting else 1) if role=="trials" else port+(1 if hosting else 2))
    args+=["+set","sv_pure","0","+set","sv_master1","","+set","sv_master2","","+set","name",label,"+exec","peer.cfg"]
    (home/"actions.cfg").write_text("// idle\n")
    start="devmap mp/ffa3" if hosting and role=="trials" else "connect 127.0.0.1:"+str(port)
    (home/"peer.cfg").write_text("set developer 1\nset con_notifytime 0\nset cg_draw2D 1\nset cg_drawCrosshair 1\nset cg_drawCrosshairNames 1\nset cg_drawGun 0\nset cg_dynamicCrosshair 0\nset bot_minplayers 0\nset g_gametype 0\n"+start+"\nwait 240\ncmd team free\nwait 125\ncmd forcechanged\nwait 110\nui_openmenu __qa_resume\nwait 75\necho ST_READY_"+label+"\n"+"exec actions.cfg\nwait 15\n"*1000+"quit\n")
    return c

def snap(label):return "wait 42\nscreenshot_tga "+label+"\nwait 4\n"

def retail_views(qa,a,b,out,role):
    # Retail servers choose different spawn points. Read the settled player's
    # real position, then put a free spectator at a known angle to that player.
    command(b,"place","cmd team free\nwait 50\ncmd forcechanged\nwait 48\ncmd setviewpos 704 -1135 96 90\nwait 160\nviewpos")
    match=re.findall(r"maps/mp/ffa3\.bsp \((-?\d+) (-?\d+) (-?\d+)\)",text(b))
    if not match:raise AssertionError("Retail actor position unavailable")
    x,y,z=map(int,match[-1])
    command(a,"place",f"cmd team spectator\nwait 50\ncmd setviewpos {x} {y+234} {z-28} 270\nwait 140\nviewpos")
    command(a,"retail","ui_openmenu __qa_resume\nset cg_thirdPerson 0\nset cg_dynamicCrosshair 0\nset st_plateMode 0\n"+snap("off")+"set st_plateMode 1\n"+snap("always")+"set st_plateShowAvatar 0\nset st_plateShowEmblem 0\n"+snap("name-only"))
    metrics={}
    for label in ("off","always","name-only"):
        img=a[1]/"screenshots"/(label+".tga")
        with Image.open(img) as f:f.convert("RGB").save(out/(label+".png"))
        metrics[label]=plate_pixels(img)
    metrics["actor"]=match[-1]
    metrics["spectator"]=re.findall(r"maps/mp/ffa3\.bsp \((-?\d+) (-?\d+) (-?\d+)\)",text(a))[-1]
    (out/"frame-metrics.json").write_text(json.dumps(metrics,indent=1))
    print("Retail plate observations",metrics,flush=True)
    if metrics["always"][0]<28 or metrics["off"][0]>=28:
        raise AssertionError("Retail camera did not capture the visible player's frame")

def plate_pixels(path):
    # The transmitted test portrait has teal, plum and yellow patches. Locate
    # that specific signature at the left of the name, at any screen position.
    from collections import defaultdict
    with Image.open(path) as im:
        px=im.convert("RGB").load()
        clusters=defaultdict(list)
        for y in range(8,465):
            for x in range(55,570):
                r,g,b=px[x,y]
                if r>218 and g>174 and g<232 and b<29:
                    clusters[(x//8,y//8)].append((x,y))
        best=(0,0,0)
        for group,gold in clusters.items():
            if len(gold)<4:continue
            x=sum(p[0] for p in gold)//len(gold);y=sum(p[1] for p in gold)//len(gold)
            teal=plum=0
            for yy in range(y-10,y+11):
                for xx in range(x-10,x+11):
                    r,g,b=px[xx,yy]
                    teal+=int(40<r<99 and 170<g<245 and 165<b<238 and abs(g-b)<28)
                    plum+=int(88<r<134 and 53<g<90 and 83<b<143 and abs(r-b)<20)
            score=min(15,len(gold))+min(15,teal)+min(15,plum) if min(teal,plum)>=3 else 0
            if score>best[0]:best=score,x,y
        return best

def check(qa,kit,role,port,fixture,module=None):
    out=qa/("multiplayer-"+role);out.mkdir(exist_ok=True)
    a=peer(qa,kit,role,"Viewer",port,True);b=peer(qa,kit,role,"Talon",port,False)
    wire=re.search(r'st_identityThumbnail = "([a-zA-Z0-9_-]{171})"',re.sub(r"\^[0-9]","",fixture.read_text(errors="replace"))).group(1)
    files=a[1]/"screenshots"
    host=None;server_run=None
    if role!="trials":
        if role=="ja" and (not module or not module.is_file()):raise ValueError("A JA+ server game module is required")
        # Retail expects its readonly base packages on the same volume for hard links.
        scratch=ROOT/"dist/profile-overhaul-qa";scratch.mkdir(parents=True,exist_ok=True)
        server_run=Path(tempfile.mkdtemp(prefix="retail-server-",dir=scratch))
        host=start_retail_server(server_run,"japlus" if role=="ja" else "base",port,module)
    with ThreadPoolExecutor(2) as pool:
        try:
            def play(c):return run_private(c[3],c[1].parent,c[4],timeout=230)
            aa=pool.submit(play,a);until(a,"ST_READY_Viewer",65)
            bb=pool.submit(play,b);until(b,"ST_READY_Talon",65)
            command(a,"spawn","cmd team free\nwait 55\ncmd forcechanged\nwait 45\n")
            command(b,"spawn","cmd team free\nwait 55\ncmd forcechanged\nwait 45\n")
            command(b,"publish",'setu stpc "2.US.31.0106.f7bd49.547269616c73.50696c6f7473"\nsetu stpa "'+wire+'"\ncmd setviewpos -993 -912 200 180\nwait 125\nviewpos')
            position="cmd setviewpos -1227 -912 200 0\nwait 125\nviewpos\n"
            start="ui_openmenu __qa_resume\ngive all\nweapon 5\nset cg_fpls 1\nset cg_thirdPerson 0\nset cl_pitchspeed 60\n"
            if role!="trials":
                # Retail does not transmit optional custom userinfo keys. Supply
                # the verified same-server presence binding at the relay boundary.
                command(a,"relay",'set st_peerName1 Talon\nset st_peerCard1 "2.US.31.0106.f7bd49.547269616c73.50696c6f7473"\nset st_peerFace1 "'+wire+'"')
                retail_views(qa,a,b,out,role)
            else:
                command(a,"compare",start+position+"set st_plateMode 0\n"+snap("off")+"set st_plateMode 1\n"+snap("always")+
                        'set st_plateShowAvatar 0\nset st_plateShowEmblem 0\n'+snap("name-only")+
                        "set st_plateShowAvatar 1\nset st_plateShowEmblem 1\nset st_plateMode 2\n"+
                        "".join(snap("aim-"+str(i))+"+lookdown\nwait 6\n-lookdown\n" for i in range(10)))
                live=["ui_openmenu ingame","wait 28","ui_openmenu ingame_player","wait 28"]+click(65,135)+click(348,343)+click(365,165)
                command(a,"live","\n".join(live)+"\n"+snap("live-preview")+"\n"+"\n".join(click(309,446))+"\n"+snap("returned-settings")+"\nui_openmenu __qa_resume")
                command(b,"private",'setu stpc ""\nsetu stpa ""\nwait 40')
                hide="sets sv_allowNameplates 0\nwait 65\n"+snap("server-hidden")+"sets sv_allowNameplates 1\n" 
                command(a,"fallback",position+"set st_plateMode 1\n"+snap("fallback")+hide)
                # A solid wall of the stock BSP is at x=-1264 between these points.
                command(b,"behind","cmd setviewpos -1352 -912 200 0\nwait 60")
                command(a,"blocked","cmd setviewpos -1155 -912 200 180\nwait 100\nset st_plateMode 1\n"+snap("blocked")+
                        "set st_plateMode 0\n"+snap("blocked-off"))
                counts={}
                for f in files.glob("*.tga"):
                    with Image.open(f) as im:im.convert("RGB").save(out/(f.stem+".png"))
                    counts[f.stem]=plate_pixels(f)
                (out/"frame-metrics.json").write_text(json.dumps(counts,indent=1))
                off=counts["off"][0];on=counts["always"][0];aim=[counts["aim-"+str(k)][0] for k in range(10)]
                print("Off",off,"Always",on,"Aim",aim,"Wall",counts["blocked"][0],counts["blocked-off"][0],flush=True)
                if on<28 or off>=28:raise AssertionError("Visible-player frame was not detected at the expected head position")
                if max(aim)<28 or min(aim)>=28:raise AssertionError("Aiming sweep did not enter and leave target")
                if max(counts["blocked"][0],counts["blocked-off"][0])>=28:raise AssertionError("Visible nameplate behind wall")
                if counts["server-hidden"][0]>=28:raise AssertionError("Server restriction did not suppress plate")
        finally:
            for j,c in enumerate((a,b)):
                (out/("peer-"+str(j)+".log")).write_text(text(c),encoding="utf8")
                (c[2]/"actions.cfg").write_text("quit\n")
            if host and host.poll() is None:host.terminate();host.wait(timeout=12)
    clean(a[0],qa);clean(b[0],qa)
    if server_run and server_run.resolve().parent==(ROOT/"dist/profile-overhaul-qa").resolve() and (server_run/"dedicated/jampDed.exe").is_file():
        shutil.rmtree(server_run)
if __name__=="__main__":
    ap=argparse.ArgumentParser()
    for arg in ("qa","kit","fixture"):ap.add_argument(arg,type=Path)
    ap.add_argument("role");ap.add_argument("port",type=int);ap.add_argument("--server-module",type=Path);a=ap.parse_args()
    check(a.qa,a.kit,a.role,a.port,a.fixture,a.server_module)
