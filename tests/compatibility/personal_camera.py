"""Verify camera changes in the rendered world while the editor is still open."""
import re
import os
import shutil
import sys
import tempfile
from pathlib import Path

from personal_ui import click
from playback import ROOT, run, wheel_start
sys.path.insert(0,str(ROOT/"tools"))
from profile_png import read


def changed_pixels(first,second,region):
    w,h,a=read(first)
    ww,hh,b=read(second)
    assert (w,h)==(ww,hh)
    x1,y1,x2,y2=region
    points=[(x,y) for y in range(y1*h//480,y2*h//480,3) for x in range(x1*w//640,x2*w//640,3)]
    return sum(max(abs(u-v) for u,v in zip(a(x,y),b(x,y)))>20 for x,y in points)/len(points)


def check(game="japlus",exe=ROOT/"client/SaberTrials.x86_64.exe"):
    home=Path(tempfile.mkdtemp(prefix="camera-",dir=ROOT/"dist/compat/qa"))
    print(game,home,flush=True)
    mod=home/game
    mod.mkdir()
    shutil.copyfile(ROOT/"jampgamex86_64.dll",mod/"jampgamex86_64.dll")
    # Windows saves captures beside the installed mod even when fs_homepath is
    # separate. Link the read-only packages into an isolated game installation.
    fixture=home/"gamedata"
    for folder in {"base",game,"SaberTrials"}:
        dest=fixture/folder
        dest.mkdir(parents=True)
        for pack in (ROOT.parent/folder).glob("*.pk3"):
            os.link(pack,dest/pack.name)
    lines=wheel_start()+["set cg_thirdPerson 1","set cg_thirdPersonAngle 0","wait 90",
        "togglemenu","wait 12","ui_openmenu ingame_setup","wait 15"]
    lines+=click(551,129)+["wait 30","screenshot_png setup-before"]
    # Drag the Orbit slider through two headings with the menu fully hidden.
    lines+=["st_emoteinputqa motion -1000 -1000","st_emoteinputqa motion 186 261","st_emoteinputqa MOUSE1 1",
        "wait 35","screenshot_png setup-held","st_emoteinputqa motion 22 0","wait 35","screenshot_png setup-after",
        "st_setupCameraPreview","cg_thirdPersonAngle","st_emoteinputqa MOUSE1 0","wait 30","screenshot_png setup-returned"]
    lines+=click(445,453)+["wait 10","st_emoteuiqa resume","wait 20","cg_draw2D","quit"]
    log=run(exe,home,game,lines,data=fixture,private=True)
    plain=re.sub(r"\^[0-9]","",log)
    assert re.search(r'Cvar st_setupCameraPreview = "[^"]*cg_thirdPersonAngle',plain),home
    assert 'Cvar cg_thirdPersonAngle = "0"' in plain
    assert 'Cvar cg_draw2D = "1"' in plain
    shots=fixture/game/"screenshots"
    setup=changed_pixels(shots/"setup-held.png",shots/"setup-after.png",(15,65,625,425))
    restored=changed_pixels(shots/"setup-before.png",shots/"setup-returned.png",(20,110,615,400))
    assert setup>.10 and restored<.12,(home,setup,restored)
    print(f"Camera settings preview changed {setup:.0%} of world samples.",flush=True)


if __name__=="__main__":
    check(sys.argv[1] if len(sys.argv)>1 else "japlus")
