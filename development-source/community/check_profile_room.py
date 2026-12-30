"""Capture the real isolated title/wardrobe scenes and sample their Ghoul2 and camera state."""
from argparse import ArgumentParser
import json
from pathlib import Path
import re
import shutil
import sys
from zipfile import ZipFile, ZIP_DEFLATED
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0,str(ROOT / "tests/vulkan-native"))
from world_frames import run_private, stage_private_runtime


def click(x,y):
    return ["st_emoteinputqa motion -1000 -1000",f"st_emoteinputqa motion {x} {y}","wait 3",
            "st_emoteinputqa MOUSE1 1","st_emoteinputqa MOUSE1 0","wait 7"]


def check(ui,output,renderer,width,height,host=None,cgame=None,expected_scale=1.35):
    tag=f"{renderer}-{width}x{height}-"
    run,mod,home,cmd,env=stage_private_runtime(ROOT/"client/rd-vulkan_x86_64.dll",0,"off",
        executable=ROOT/"client/SaberTrials.x86_64.exe",qa_ui=ui,prefix=tag,samples=0,output=output)
    if renderer!="rd-vulkan":
        dll=renderer+"_x86_64.dll"
        shutil.copyfile(ROOT/"client"/dll,mod/"client"/dll)
    if host and cgame:
        shutil.copyfile(host,mod/"jampgamex86_64.dll")
        shutil.copyfile(cgame,mod/"cgamex86_64.dll")
    for key,value in (("r_customwidth",width),("r_customheight",height),("cl_renderer",renderer)):
        cmd[cmd.index(key)+1]=str(value)
    files=HERE/"profile-stage-assets"
    with ZipFile(mod/"zzzzzzzzz_profile_room_qa.pk3","w",ZIP_DEFLATED) as pack:
        for f in files.rglob("*"):
            if f.is_file():pack.write(f,f.relative_to(files).as_posix())
    def sample(i,name):
        return [f"set ui_stStageSample {i}","wait 6",f"screenshot_tga {name}","wait 3"]
    outfit="st_outfit_"+("kyle/default".encode().hex())
    commands=["wait 60","set developer 1","set con_notifytime 0","set model kyle/default","ui_openmenu main","wait 22"]
    commands+=sample(1,"title")+["wait 75"]+sample(2,"title-later")
    commands += [f'set {outfit} "crown,royalcape"',"wait 15"]+sample(3,"equipped")
    commands += ["set model jawa/default","wait 12"]+sample(8,"jawa")+["set model kyle/default","wait 14"]
    commands += ["ui_openmenu playerMenu","wait 28"]+click(82,205)+sample(4,"wardrobe")+click(278,455)
    commands += click(530,413)+click(544,382)+click(575,397)+sample(5,"camera")
    commands += ["wait 64"]+sample(6,"camera-held")
    commands += click(358,455)+click(66,164)+sample(7,"outfits")
    commands += click(62,457)+click(179,203)+sample(9,"draft")
    commands += ["set st_profileOrbit 357","set st_profileAutoRotate 1","wait 2"]+sample(10,"before-wrap")
    commands += ["wait 135"]+sample(11,"after-wrap")+["model"]
    commands += click(384,96)+click(73,192)+sample(12,"emote")
    commands += click(58,458)+sample(13,"after-emote")
    commands += ["set st_profileAutoRotate 0","ui_openmenu playerMenu2","wait 22"]+sample(14,"customize")
    commands += click(161,288)+click(145,331)+click(114,181)+sample(15,"customize-torso")
    if host and cgame:
        # The isolated fixture host writes a known scale into the ordinary
        # local playerState at spawn. The client and its UI use production code.
        commands += ["set g_gametype 0","set g_warmup 0","devmap mp/ffa3","wait 100","team free","wait 40",
                     "forcechanged","wait 45","ui_stLocalBodyScale","ui_openmenu ingame_player","wait 25"]
        commands += sample(16,"connected-scaled")+["ui_openmenu ingame_player2","wait 24"]+sample(17,"connected-customize")
    commands += ["st_activeRenderer","echo ST_STAGE_FINISHED","wait 9","quit"]
    (home/"stage-check.cfg").write_text("\n".join(commands)+"\n",encoding="ascii")
    result=run_private(cmd+["+exec","stage-check.cfg"],mod.parent,env,timeout=145)
    logfile=home/"qconsole.log"
    log=re.sub(r"\^[0-9]","",logfile.read_text(errors="replace"))
    if result or "ST_STAGE_FINISHED" not in log or f'st_activeRenderer = "{renderer}"' not in log:
        raise RuntimeError(f"Private renderer session incomplete: {logfile}")
    rows={}
    for line in log.splitlines():
        if "ST_STAGE sample=" in line:
            row=dict(re.findall(r"(\w+)=([\w/.,|-]+)",line.split("ST_STAGE ",1)[1]));rows[int(row["sample"])]=row
    review=run/"review";review.mkdir()
    for f in (mod/"screenshots").glob("*.tga"):
        with Image.open(f) as im:im.convert("RGB").save(review/(f.stem+".png"))
    (review/"samples.json").write_text(json.dumps(rows,indent=2)+"\n")
    assert len(rows)==(17 if host and cgame else 15),(rows,run)
    assert rows[1]["frame"]!=rows[2]["frame"] and rows[1]["loop"]=="1",rows
    assert rows[1]["yaw"]!=rows[2]["yaw"],rows
    assert rows[3]["hat"]=="1" and rows[3]["cape"]=="1",rows
    assert rows[4]["hat"]=="1" and rows[4]["cape"]=="1",rows
    assert rows[5]["yaw"]==rows[6]["yaw"] and rows[5]["frame"]!=rows[6]["frame"],rows
    assert rows[5]["zoom"]!="1.000",rows
    assert rows[7]["hat"]=="1" and rows[7]["cape"]=="1",rows
    assert rows[8]["model"]=="jawa/default",rows
    assert rows[9]["model"]!="kyle/default" and "model is set to kyle/default" in log,rows
    assert float(rows[10]["yaw"])>=350 and float(rows[11]["yaw"])<65,rows
    assert abs(float(rows[12]["frame"])-float(rows[13]["frame"]))>150 and rows[13]["loop"]=="1",rows
    assert rows[14]["model"].count("|")==2 and rows[14]["loop"]=="1",rows
    assert rows[14]["model"]!=rows[15]["model"] and rows[14]["rgb"]!=rows[15]["rgb"],rows
    if host and cgame:
        assert abs(float(rows[16]["scale"])-expected_scale)<.001 and rows[16]["model"]=="kyle/default",rows
        assert rows[17]["model"].count("|")==2 and rows[17]["scale"]=="1.00",rows
    print(review,flush=True)
    return review


if __name__=="__main__":
    ap=ArgumentParser(description=__doc__)
    ap.add_argument("ui",type=Path);ap.add_argument("output",type=Path)
    ap.add_argument("--renderer",default="rd-vulkan",choices=["rd-vulkan","rd-rend2","rd-vanilla"])
    ap.add_argument("--width",type=int,default=1280);ap.add_argument("--height",type=int,default=720)
    ap.add_argument("--scale-host",type=Path,help="Isolated game module with a known playerState scale at spawn")
    ap.add_argument("--cgame",type=Path,help="Production client-game module that publishes the local player scale")
    ap.add_argument("--expected-scale",type=float,default=1.35)
    a=ap.parse_args()
    if bool(a.scale_host)!=bool(a.cgame):ap.error("supply --scale-host and --cgame together")
    check(a.ui.resolve(),a.output.resolve(),a.renderer,a.width,a.height,a.scale_host,a.cgame,a.expected_scale)
