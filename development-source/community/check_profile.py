"""Run the local candidate in an isolated private desktop and collect native framebuffer captures."""
import argparse
import json
import os
import re
import shutil
import sys
from pathlib import Path
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tests/compatibility/weather"))
from scene_check import at,tap,run_private,stage_private_runtime
from preview import shot

def stage(qa,kit,backend,w,h,role="trials",label="profile"):
    working=qa/"runs"
    run,mod,home,args,env=stage_private_runtime(ROOT/"client/rd-vulkan_x86_64.dll",0,"off",
        executable=kit/"engine/build/Release/openjk.x86_64.exe",qa_ui=kit/"ui/build/Release/uix86_64.dll",
        prefix=label+"-",samples=0,output=working)
    main="zzzzzzzz_sabertrials_main.pk3"
    sources={mod/main:qa/main,mod/"cgamex86_64.dll":kit/role/"build/Release/cgamex86_64.dll",
             mod/"jampgamex86_64.dll":ROOT/"dist/menu-audit-20261123/game-build/Release/jampgamex86_64.dll"}
    for p in (qa/"artwork").glob("*.pk3"):sources[mod/p.name]=p
    for dst,src in sources.items():
        temp=dst.with_suffix(".candidate");shutil.copyfile(src,temp);os.replace(temp,dst)
    arena=Path("ui/assets/sabertrials/arena.tga");shutil.copyfile(ROOT/arena,mod/arena)
    if backend!="rd-vulkan":
        n=backend+"_x86_64.dll";shutil.copyfile(ROOT/"client"/n,mod/"client"/n)
    args[args.index("cl_renderer")+1]=backend
    for var,val in (("r_customwidth",w),("r_customheight",h)):args[args.index(var)+1]=val
    return run,mod,home,args,env

def clean(run,qa):
    expected=(qa/"runs").resolve()
    path=run.resolve()
    if path.parent!=expected or not (path/"game"/"SaberTrials").is_dir():raise ValueError(path)
    shutil.rmtree(path)

def click(x,y):
    return at(x,y)+tap("MOUSE1")+["wait 14"]

def check(qa,kit,backend,w,h):
    run,mod,home,args,env=stage(qa,kit,backend,w,h)
    cfg=["wait 56","set developer 1","set con_notifytime 0",'set name "^5Talon ^7Voss"',
         'set st_identitySaved "2.TT.31.0106.e8be64.547269616c73.50696c6f7473"','ui_openmenu main',"wait 25"]
    captures=[]
    def frame(label):
        captures.append(label);return shot(label)
    cfg+=frame("home")+click(84,198)+frame("identity")+click(321,166)+frame("emblems")
    cfg+=click(240,113)+frame("gallery-faction")+click(539,417)+click(65,135)+frame("card")
    cfg+=click(348,343)+frame("nameplates")+click(129,165)+frame("on-aim")+click(62,419)
    cfg+=click(321,419)+frame("slots")+click(80,397)+click(70,171)+frame("appearance")
    cfg+=["st_plateMode","st_activeRenderer","echo ST_VERIFIED_OVERHAUL","wait 8","quit"]
    (home/"profile-check.cfg").write_text("\n".join(cfg)+"\n")
    code=run_private(args+["+exec","profile-check.cfg"],mod.parent,env,timeout=148)
    log=(home/"qconsole.log").read_text(errors="replace")
    out=qa/(backend+"-"+str(w)+"x"+str(h));out.mkdir(exist_ok=True)
    (out/"session.log").write_text(log,encoding="utf8")
    flat=re.sub(r'\^[0-9]','',log)
    if code or "ST_VERIFIED_OVERHAUL" not in flat or 'st_activeRenderer = "'+backend+'"' not in flat:raise AssertionError(str(run))
    for name in captures:
        with Image.open(mod/"screenshots"/(name+".tga")) as im:
            if im.size!=(w,h):raise AssertionError((im.size,w,h))
            im.convert("RGB").save(out/(name+".png"))
    if 'st_plateMode = "2"' not in flat:raise AssertionError("Nameplate controls did not receive input in "+str(out))
    clean(run,qa)
    print(json.dumps({"renderer":backend,"width":w,"height":h,"screens":len(captures),"directory":str(out)}))

if __name__=="__main__":
    a=argparse.ArgumentParser();a.add_argument("qa",type=Path);a.add_argument("kit",type=Path);a.add_argument("renderer");a.add_argument("width",type=int);a.add_argument("height",type=int)
    v=a.parse_args();check(v.qa,v.kit,v.renderer,v.width,v.height)
