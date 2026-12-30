"""Exercise the installed navigation scripts against an isolated game profile."""
import argparse
from pathlib import Path
import os
import re
import shutil
import sys

root=Path.cwd()
sys.path.insert(0,str(root/"tests/compatibility/weather"))
from scene_check import at,tap,run_private,stage_private_runtime
from preview import shot
from PIL import Image

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("candidate",type=Path);ap.add_argument("native",type=Path);ap.add_argument("backend")
    ap.add_argument("--wide",action="store_true")
    args=ap.parse_args();native=args.native;out=args.candidate
    # On this volume the private harness can hardlink all original art.
    output=root/"dist/community-profile-qa"
    run,mod,home,game,env=stage_private_runtime(root/"client/rd-vulkan_x86_64.dll",0,"off",
        executable=native/"engine/build/Release/openjk.x86_64.exe",qa_ui=native/"ui/build/Release/uix86_64.dll",
        prefix="profile-",samples=0,output=output)
    pack="zzzzzzzz_sabertrials_main.pk3"
    # Replace the directory entry, never write into the baseline hardlink.
    dest=mod/pack;shutil.copyfile(out/pack,mod/(pack+".part"));os.replace(mod/(pack+".part"),dest)
    arena=Path("ui/assets/sabertrials/arena.tga")
    shutil.copyfile(root/arena,mod/arena)
    if args.backend!="rd-vulkan":shutil.copyfile(root/"client"/(args.backend+"_x86_64.dll"),mod/"client"/(args.backend+"_x86_64.dll"))
    game[game.index("cl_renderer")+1]=args.backend
    if args.wide:
        game[game.index("r_customwidth")+1]=1280
        game[game.index("r_customheight")+1]=720
    def click(x,y):return at(x,y)+tap("MOUSE1")+["wait 14"]
    def key(k):return tap(k)+["wait 12"]
    commands=["wait 90","set developer 1","set con_notifytime 0","ui_openmenu main","wait 20"]
    commands+=click(85,149)+shot("play")
    commands+=click(68,401)+click(86,199)+shot("identity")
    commands+=click(82,158)+click(235,258)+click(390,258)+click(471,190)
    commands+=click(254,193)+shot("country")+click(216,160)+click(244,307)+click(533,402)+shot("details")
    commands+=click(86,205)+shot("appearance")+key("ESCAPE")+["wait 20"]+click(80,403)
    commands+=["ui_openmenu main","wait 14"]+click(82,337)+click(75,158)+shot("about")+click(75,206)+shot("credits")
    commands+=["st_activeRenderer","st_identitySaved","stpc","echo ST_PROFILE_MENU_DONE","wait 12","quit"]
    (home/"identity-check.cfg").write_text("\n".join(commands)+"\n")
    if run_private(game+["+exec","identity-check.cfg"],mod.parent,env,timeout=170)!=0:raise RuntimeError(str(run))
    log=(home/"qconsole.log").read_text(errors="replace")
    plain=re.sub(r'\^[0-9]','',log)
    assert "ST_PROFILE_MENU_DONE" in log and ('st_activeRenderer = "'+args.backend+'"') in plain,run
    assert re.search(r'st_identitySaved = "1\.[A-Z]{2}\.310\.\."',plain),run
    assert re.search(r'stpc = "1\.[A-Z]{2}\.310\.\."',plain),run
    result=out/(args.backend+("-wide" if args.wide else ""));result.mkdir(exist_ok=True)
    for n in ("play","identity","details","country","appearance","about","credits"):
        with Image.open(mod/"screenshots"/(n+".tga")) as im:im.convert("RGB").save(result/(n+".png"))
    (result/"session.log").write_text(log,encoding="utf-8")
    print(result)

if __name__=="__main__":main()
