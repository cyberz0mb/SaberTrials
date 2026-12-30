"""Drive shipping Setup sliders on a private Windows desktop and retain the rendered evidence."""
from itertools import groupby
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tests/compatibility/weather"))
from scene_check import at, tap, run_private, stage_private_runtime
from preview import difference, samples, shot, read_settings

SLIDERS={"st_chatSize":"Chat","st_chatWidth":"Chat","st_chatHeight":"Chat","st_chatOpacity":"Chat",
         "st_hudScale":"HUD","st_hudOpacity":"HUD","st_portraitSize":"Portraits","con_opacity":"Console"}


def positions(old,personal=False):
    header=(ROOT/"dist/compat/frontend/codemp/ui/st_setup_catalog.h").read_text()
    entries=re.findall(r'^ \{"([^"]+)","[^"]+","([^"]+)","[^"\n]*","[^"\n]*","[^"\n]*",(\d+),(\d+),',header,re.M)
    assert {name:group for name,group,tab,kind in entries if tab=="2" and kind=="3"}==SLIDERS
    if not old:
        rows={"st_chatSize":1+int(personal),"st_chatWidth":2+int(personal),"st_chatHeight":3+int(personal),
              "st_chatOpacity":4+int(personal),"st_hudScale":1,"st_hudOpacity":2,"st_portraitSize":3,"con_opacity":1}
        rail={"HUD":0,"Chat":1,"Portraits":2,"Console":7}
        return {name:(425,198+27*rows[name],0,162+26*rail[group]) for name,group in SLIDERS.items()}
    if old: entries=[entry for entry in entries[:-1] if entry[0]!="st_pauseHolocron"]
    hidden=("st_hudStyle",) if personal else ("st_personalChat","st_personalHud")
    items=[(name,group) for name,group,tab,_ in entries if tab=="2" and name not in hidden
           and (old or name!="st_menuLanguage")]
    y=183+24+43+9
    points={}
    for group,rows in groupby(items,lambda row:row[1]):
        rows=list(rows)
        columns=1 if old and group=="Chat" else 2
        y+=24
        for i,(name,_) in enumerate(rows):
            points[name]=(200+302*(i%columns),y+43*(i//columns)+11)
        y+=43*((len(rows)+columns-1)//columns)+9
    limit=max(0,y-410-11)
    result={}
    for name in SLIDERS:
        x,yrow=points[name]
        wheel=max(0,(yrow-285)//43)
        result[name]=(x,yrow-min(limit,43*wheel),wheel)
    return result


def enter(classic=False,match=False):
    menu="ingame_setup" if match else "setup_menu"
    if classic:
        return (["ui_openmenu "+menu,"wait 12"]+shot("classic-setup")+at(205,341)+tap("MOUSE1")+["wait 12"]+
                shot("classic-interface")+at(320,365)+tap("MOUSE1")+["wait 24"]+shot("classic-all-settings"))
    return ["ui_openmenu "+menu,"wait 18"]


def row(points,name):
    x,y,wheel,*section=points[name]
    if section:
        return at(207,123)+tap("MOUSE1")+["wait 6"]+at(80,section[0])+tap("MOUSE1")+["wait 6"]+at(x+1,y)
    return at(201,129)+tap("MOUSE1")+["wait 5"]+(tap("MWHEELDOWN")+["wait 1"])*wheel+at(x+1,y)


def exercise(points,name,phase,extra=False):
    prefix=phase+"-"+name.lower()
    cmds=row(points,name)+shot(prefix+"-menu")+["st_emoteinputqa MOUSE1 1"]
    cmds+=["wait 3"]+shot(prefix+"-fading")+["wait 23"]+shot(prefix+"-low")
    cmds+=["st_emoteinputqa motion 108 0","wait 23"]+shot(prefix+"-high")
    cmds+=read_settings(prefix+"held",name,"st_chatColor")
    if extra:
        cmds+=["wait 460"]+shot(prefix+"-feed")+["wait 165"]+shot(prefix+"-feed-fading")+["wait 190"]+shot(prefix+"-team")
    cmds+=["st_emoteinputqa MOUSE1 0","wait 3"]+shot(prefix+"-returning")+["wait 25"]+shot(prefix+"-returned")
    if extra:
        for key in ("LEFTARROW","JOY14"):
            cmds+=["st_emoteinputqa "+key+" 1","wait 26"]+shot(prefix+"-"+key.lower())+["st_emoteinputqa "+key+" 0","wait 26"]
    cmds+=at(445,453)+tap("MOUSE1")+["wait 8"]+read_settings(prefix+"cancel",name)
    return cmds


def check(exe,ui,mode):
    renderer=ROOT/"client/rd-vulkan_x86_64.dll"
    run,mod,home,game,env=stage_private_runtime(renderer,0,"auto",executable=exe,qa_ui=ui,prefix="interface-"+mode+"-")
    game[game.index("net_port")+1]=29893
    old=mode=="before"
    foreign=mode in ("base","japlus")
    points=positions(old,foreign)
    steps=["set developer 1","set con_notifytime 0","set fixedtime 16","set r_stFogDensity 0","set st_chatColor 3",
           "set st_hudStyle 1","set st_portraitTarget 1","set st_portraitMode 1","set cg_drawStatus 1","set cg_drawScores 1",
           "set cg_draw2D 1","set st_menuTheme 1","wait 95"]
    if foreign:
        original=mod
        mod=original.parent/mode
        mod.mkdir(exist_ok=True)
        if mode!="base":
            for pack in (ROOT.parent/mode).glob("*.pk3"): os.link(pack,mod/pack.name)
        for folder in ("stock","ja-compat"):
            shutil.copytree(ROOT/"client"/folder,original/"client"/folder)
        shutil.copyfile(ROOT/"jampgamex86_64.dll",mod/"jampgamex86_64.dll")
        home=home.parent/mode
        home.mkdir(exist_ok=True)
        shutil.copyfile(home.parent/"SaberTrials/openjk.cfg",home/"openjk.cfg")
        game[game.index("fs_game")+1]=mode
        steps+=['set sv_master1 ""',"set net_enabled 0","set sv_pure 1","set st_personalChat 1","set st_personalHud 1",
                "set g_hybridStyles 0","set g_directionalFeints 0","set g_manualBlocking 0","set g_saberHandedness 0",
                "set g_stanceLibrary 0","map mp/duel1","wait 140","st_emoteuiqa resume","team free","wait 65",
                "togglemenu","wait 15","ui_openmenu ingame_setup","wait 18","st_personalStatus"]
        steps+=exercise(points,"st_chatWidth",mode)
        steps+=exercise(points,"st_hudScale",mode)
        if mode=="japlus":
            steps+=["st_emoteuiqa resume","wait 14","set st_personalChat 0","togglemenu","wait 16",
                    "ui_openmenu ingame_setup","wait 16"]+row(points,"st_chatWidth")
            steps+=["st_emoteinputqa MOUSE1 1","wait 30"]+shot("server-chat-focus")+["wait 480"]+shot("server-chat-feed-interval")
            steps+=["st_emoteinputqa MOUSE1 0","wait 24"]+read_settings("serverchat","st_personalChat")
    elif mode=="classic":
        # This is the ordinary Setup theme selector and Apply, including the persisted theme handoff.
        steps+=enter()+at(207,123)+tap("MOUSE1")+["wait 8"]+at(80,292)+tap("MOUSE1")+["wait 5"]+at(470,198)+tap("MOUSE1")+["wait 5"]+at(560,454)+tap("MOUSE1")+["wait 28"]
        steps+=enter(classic=True)+exercise(points,"st_chatWidth","classic",True)
    else:
        steps+=enter()
        if old:
            steps+=row(points,"st_chatSize")+shot("before-menu")+["st_emoteinputqa MOUSE1 1","wait 25"]+shot("before-held")
            steps+=["st_emoteinputqa MOUSE1 0","wait 24"]
        else:
            for name in SLIDERS:
                steps+=exercise(points,name,"offline",name=="st_chatWidth")
            steps+=row(points,"st_chatWidth")+["st_emoteinputqa MOUSE1 1","st_emoteinputqa motion 109 0","wait 18","st_emoteinputqa MOUSE1 0","wait 24"]
            steps+=at(555,454)+tap("MOUSE1")+["wait 7"]+read_settings("applied","st_chatWidth")
            steps+=["set g_gametype 0","set g_warmup 0","devmap mp/ffa3","wait 125","team free","wait 38","forcechanged",
                    "devmap mp/ffa3","wait 110","team free","wait 32","weapon 3","wait 12","+attack","wait 9","-attack",
                    "setviewpos 728 1424 -32 225","wait 120","togglemenu","wait 15"]
            steps+=enter(match=True)
            for name in ("st_chatSize","st_hudScale","st_portraitSize","con_opacity"):
                steps+=exercise(points,name,"match")
    steps+=["echo ST_INTERFACE_FINISHED","wait 2","quit"]
    (home/"interface-test.cfg").write_text("\n".join(steps)+"\n")
    code=run_private(game+["+exec","interface-test.cfg"],mod.parent,env,timeout=265)
    log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
    assert code==0 and "ST_INTERFACE_FINISHED" in log,(run,code)
    evidence=ROOT/"dist/verification/interface-1.21"
    evidence.mkdir(parents=True,exist_ok=True)
    sys.path.insert(0,str(ROOT/"dist/compat/weather-tools"))
    from PIL import Image
    screenshots=mod/"screenshots"
    for file in screenshots.glob("*.tga"):
        Image.open(file).save(evidence/(file.stem+".png"))
    report={"exe":hashlib.sha256(exe.read_bytes()).hexdigest(),"ui":hashlib.sha256(ui.read_bytes()).hexdigest(),"run":str(run)}
    if not old:
        def cv(tag,key):
            block=log.split("ST_BEGIN_"+tag)[-1].split("ST_END_"+tag)[0]
            return float(re.search(r'Cvar '+key+r' = "([^"]+)"',block)[1])
        def measure(prefix,first,last,box):
            a=samples(screenshots/(prefix+"-"+first+".tga"),box)
            b=samples(screenshots/(prefix+"-"+last+".tga"),box)
            return round(difference(a,b),3)
        for file in screenshots.glob("*-low.tga"):
            name=next(name for name in SLIDERS if name.lower() in file.stem)
            prefix=file.stem.removesuffix("-low")
            region={"Chat":(5,185,400,387),"HUD":(2,393,638,470),"Portraits":(466,3,636,175),"Console":(1,2,630,237)}[SLIDERS[name]]
            values={"open":measure(prefix,"menu","low",(10,8,629,465)),
                    "adjust":measure(prefix,"low","high",region),
                    "release":measure(prefix,"menu","returned",(10,8,629,465)),
                    "fading":measure(prefix,"menu","fading",(10,8,629,465)),
                    "returning":measure(prefix,"menu","returning",(10,8,629,465)),
                    "saved_held":cv(prefix+"held",name),"saved_cancel":cv(prefix+"cancel",name)}
            report[prefix]=values
            for key in ("leftarrow","joy14"):
                if (screenshots/(prefix+"-"+key+".tga")).exists():
                    values[key]=measure(prefix,"menu",key,(10,8,629,465))
            if (screenshots/(prefix+"-feed.tga")).exists():
                values["compact_feed"]=measure(prefix,"high","feed",(8,275,420,386))
                values["feed_fade"]=measure(prefix,"feed","feed-fading",(8,337,395,387))
        if mode=="after":report["applied_chat_width"]=cv("applied","st_chatWidth")
        if mode=="japlus":
            report["mod_chat"]=cv("serverchat","st_personalChat")
            report["mod_chat_panel_difference"]=measure("server-chat","focus","feed-interval",(12,289,178,382))
    (evidence/(mode+"-report.json")).write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report),flush=True)
    if not old:
        for key,v in report.items():
            if not isinstance(v,dict):continue
            assert v["open"]>12 and v["adjust"]>.5 and v["release"]<v["open"]*.25,(key,v)
            assert v["fading"]<v["open"]*.85 and v["returning"]>v["release"]+.2,(key,v)
            assert v["saved_held"]==v["saved_cancel"],(key,v)
            if "compact_feed" in v:assert v["compact_feed"]>3 and v["feed_fade"]>.5,(key,v)
            for device in ("leftarrow","joy14"):
                if device in v:assert v[device]>12,(key,device,v)
        if mode=="after":assert 60<report["applied_chat_width"]<=68
        if mode=="japlus":assert report["mod_chat"]==0 and report["mod_chat_panel_difference"]<2


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("exe",type=Path);p.add_argument("ui",type=Path)
    p.add_argument("mode",choices=("before","after","classic","base","japlus"))
    a=p.parse_args()
    check(a.exe.resolve(),a.ui.resolve(),a.mode)
