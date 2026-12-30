"""Compare a real remote player at a fixed distance with fog on and off."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import sys
import time

from scene_check import ROOT, run_private, stage_private_runtime, summarize


def write_cfg(home,name,lines):
    path=home/(name+".cfg")
    tmp=path.with_suffix(".staging")
    tmp.write_text("\n".join(lines)+"\n")
    os.replace(tmp,path)


def wait_log(home,marker,job,seconds=75):
    path=home/"qconsole.log"
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        if path.exists() and marker in path.read_text(errors="replace"):
            return
        if job.done():
            raise RuntimeError((home,marker,job.result()))
        time.sleep(.3)
    raise TimeoutError((home,marker))


def stage(render,executable,ui,host):
    backend=render.name.split("_")[0]
    stage=stage_private_runtime(render if backend=="rd-vulkan" else ROOT/"client/rd-vulkan_x86_64.dll",
                                0,"auto",executable=executable,qa_ui=ui,
                                prefix="fog-duel-"+backend+("-host-" if host else "-partner-"),samples=4 if host else 0)
    run,mod,home,game,env=stage
    if backend!="rd-vulkan":
        shutil.copyfile(render,mod/"client"/render.name)
        game[game.index("rd-vulkan")]=backend
    for config in (home/"openjk.cfg",home.parent/"base/openjk.cfg"):
        text=config.read_text().replace('cl_renderer "rd-vulkan"',f'cl_renderer "{backend}"')
        for name,value in (("r_customwidth",960 if host else 400),("r_customheight",540 if host else 300)):
            text=re.sub(rf'seta {name} "[^"]*"',f'seta {name} "{value}"',text)
            if name in game: game[game.index(name)+1]=value
        config.write_text(text)
    game[game.index("net_port")+1]=29951 if host else 29952
    write_cfg(home,"gate",["wait 14","exec gate.cfg"])
    return stage


def check_silhouette(shots):
    """Measure the distant player's leg outline, excluding the glowing saber."""
    contrast={}
    for value in (0,25,55,75,100):
        pair=[]
        for kind in ("duel","empty"):
            data=(shots/f"{kind}-{value:03}.tga").read_bytes()
            assert struct.unpack_from("<HHB",data,12)==(960,540,24)
            pair.append(data)
        def difference(x,y):
            pos=18+3*((539-y)*960+x)
            # Compare the player with the same patch of empty Taspir at this density.
            b,g,r=(pair[0][pos+k]-pair[1][pos+k] for k in range(3))
            return (29*b+150*g+77*r)/256
        edges=[abs(difference(x,y)-difference(x+1,y))+abs(difference(x,y)-difference(x,y+1))
               for y in range(318,345) for x in range(553,571)]
        contrast[value]=round(sum(edges)/len(edges),3)
    assert contrast[0]>4 and contrast[55]<.8*contrast[0] and contrast[100]<.4*contrast[0],contrast
    return contrast


def check(render,executable,ui):
    host_run,mod,home,game,env=stage(render,executable,ui,True)
    _,guest_mod,guest,other,other_env=stage(render,executable,ui,False)
    common=["set r_stWeather 1","set r_stFogDensity 0","set cg_draw2d 0","set developer 1",
            "set con_notifytime 0","set cg_thirdPerson 1","set cg_thirdPersonRange 78"]
    write_cfg(home,"empty-gate",["wait 14","exec empty-gate.cfg"])
    write_cfg(home,"scene-start",common+["set name Observer","set color1 3","set g_gametype 0",
              "set g_warmup 0","set sv_pure 0","set sv_maxclients 8","set g_spawnInvulnerability 0",
              "set bot_minplayers 0","devmap mp/ffa5","wait 100","team free","wait 30","forcechanged",
              "devmap mp/ffa5","wait 110","team free","wait 40","weapon 3","wait 15","+attack","wait 10",
              "-attack","setviewpos -140 -575 12 90","wait 220","viewpos","echo FOG_HOST_READY","exec gate.cfg"])
    write_cfg(guest,"scene-start",common+["set name FogPartner","set model stormtrooper/default","set color1 0",
              "connect 127.0.0.1:29951","wait 230","team free","wait 40","forcechanged","wait 20","team free",
              "wait 50","weapon 3","wait 20","+attack","wait 8","-attack","setviewpos -60 225 12 270",
              "wait 210","viewpos","echo FOG_PARTNER_READY","exec gate.cfg"])
    densities=(0,25,55,75,100)
    with ThreadPoolExecutor(2) as pool:
        observer=pool.submit(run_private,game+["+exec","scene-start.cfg"],mod.parent,env,160)
        visitor=None
        try:
            wait_log(home,"FOG_HOST_READY",observer)
            visitor=pool.submit(run_private,other+["+exec","scene-start.cfg"],guest_mod.parent,other_env,130)
            wait_log(guest,"FOG_PARTNER_READY",visitor)
            commands=[]
            for value in densities:
                commands.extend([f"set r_stFogDensity {value}","wait 14",f"screenshot_tga duel-{value:03}","wait 4"])
            write_cfg(home,"gate",commands+["echo FOG_DUEL_CAPTURED","exec empty-gate.cfg"])
            wait_log(home,"FOG_DUEL_CAPTURED",observer)
            write_cfg(guest,"gate",["disconnect","wait 8","quit"])
            assert visitor.result(timeout=25)==0
            commands=[]
            for value in densities:
                commands.extend([f"set r_stFogDensity {value}","wait 14",f"screenshot_tga empty-{value:03}","wait 3"])
            write_cfg(home,"empty-gate",["wait 90"]+commands+["echo FOG_DUEL_DONE","wait 3","quit"])
            assert observer.result(timeout=35)==0
        finally:
            if not observer.done():
                for gate in ("gate","empty-gate"): write_cfg(home,gate,["quit"])
            if visitor and not visitor.done(): write_cfg(guest,"gate",["quit"])
    log=(home/"qconsole.log").read_text(errors="replace")
    assert "FOG_DUEL_DONE" in log and "Going from CS_PRIMED to CS_ACTIVE for FogPartner" in log,host_run
    report={"renderer":render.name,"renderer_sha256":hashlib.sha256((mod/"client"/render.name).read_bytes()).hexdigest(),
            "map":"mp/ffa5","samples":{},
            "emissive_surfaces":re.findall(r"fog found (\d+) emissive",log)}
    for value in densities:
        report["samples"][value]={kind:summarize(mod/"screenshots"/f"{kind}-{value:03}.tga") for kind in ("duel","empty")}
    report["silhouette_contrast"]=check_silhouette(mod/"screenshots")
    (host_run/"duel-report.json").write_text(json.dumps(report,indent=2)+"\n")
    print("Two-player fog samples passed:",host_run,flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("renderer","executable","ui"): parser.add_argument(name,type=Path)
    args=parser.parse_args()
    check(args.renderer.resolve(),args.executable.resolve(),args.ui.resolve())
