"""Exercise the actual time, shadow and dust sliders in the main menu and a running match."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tests/compatibility/weather"))
from scene_check import at, tap, run_private, stage_private_runtime
from preview import read_settings, shot, samples, difference


def click(x,y):
    return at(x,y)+tap("MOUSE1")+["wait 7"]


FIELDS=(("hour",240,225,"r_stSunHour","st_setupSunHourPreview",12),
        ("strength",214,274,"r_stShadowStrength","st_setupShadowStrengthPreview",60),
        ("dust",240,333,"r_stDust","st_setupDustPreview",0))


def gestures(phase):
    menu="setup_menu" if phase=="offline" else "ingame_setup"
    commands=["ui_openmenu "+menu,"wait 22"]+click(62,124)+click(80,240)+click(473,198)
    for label,rail,y,saved,preview,default in FIELDS:
        prefix=phase+"-"+label
        commands+=click(80,rail)
        if label=="strength":
            commands+=click(545,224)  # Shadows > Advanced.
        commands+=at(453 if label=="hour" else 426,y)+shot(prefix+"-menu")
        commands+=["st_emoteinputqa MOUSE1 1","wait 28"]+shot(prefix+"-low")
        commands+=["st_emoteinputqa motion "+("58" if label=="hour" else "115")+" 0","wait 28"]+shot(prefix+"-high")
        commands+=read_settings(prefix+"held",saved,preview,"r_stSunMode","st_setupSunModePreview")
        commands+=["st_emoteinputqa MOUSE1 0","wait 26"]+shot(prefix+"-released")
        commands+=read_settings(prefix+"released",preview)
    return commands+click(452,454)+read_settings(phase+"cancel",*(f[3] for f in FIELDS),"r_stSunMode")


def check(render,engine,ui,evidence_root=None):
    backend=render.name.split("_")[0]
    vk=render if backend=="rd-vulkan" else ROOT/"client/rd-vulkan_x86_64.dll"
    same_drive=all(path.drive==ROOT.drive for path in (vk,engine,ui))
    run,mod,home,game,env=stage_private_runtime(vk,0,"off",executable=engine,qa_ui=ui,prefix="sun-sliders-",
                                                link_binaries=same_drive)
    if backend!="rd-vulkan":
        shutil.copyfile(render,mod/"client"/render.name)
    game[game.index("cl_renderer")+1]=backend
    for cfg in (home/"openjk.cfg",home.parent/"base/openjk.cfg"):
        cfg.write_text(cfg.read_text().replace('cl_renderer "rd-vulkan"',f'cl_renderer "{backend}"')
                       +'seta st_lightingMode "0"\n')
    commands=["set fixedtime 16","set developer 1","set con_notifytime 0","set st_menuTheme 1",
              "set r_stSunMode 0","set r_stSunHour 12","set r_stShadowStrength 60","set r_stDust 0",
              "set cg_draw2D 0","set r_stWeather 1","set r_stFogDensity 0","wait 80"]+gestures("offline")
    commands+=["set g_gametype 0","set g_warmup 0","devmap mp/ffa3","wait 100","team free","wait 35",
               "forcechanged","devmap mp/ffa3","wait 110","team free","wait 25",
               "setviewpos 728 1424 -32 225","wait 220","togglemenu","wait 18"]+gestures("match")
    commands+=["st_activeRenderer","echo ST_SUN_SLIDERS_DONE","quit"]
    (home/"sliders.cfg").write_text("\n".join(commands)+"\n")
    result=run_private(game+["+exec","sliders.cfg"],mod.parent,env,timeout=160)
    log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
    assert result==0 and "ST_SUN_SLIDERS_DONE" in log and f'Cvar st_activeRenderer = "{backend}"' in log,run
    def values(tag):
        block=log.split("ST_BEGIN_"+tag)[1].split("ST_END_"+tag)[0]
        return {n:float(v) for n,v in re.findall(r'Cvar (\w+) = "([^"]*)"',block)}
    digest=lambda path:hashlib.sha256(path.read_bytes()).hexdigest()
    evidence=(evidence_root or ROOT/"dist/verification/setup-navigation-1.21")/("preview-"+backend)
    evidence.mkdir(parents=True,exist_ok=True)
    report={"engine":digest(engine),"renderer":digest(render),"ui":digest(ui)}
    sys.path.insert(0,str(ROOT/"dist/compat/weather-tools"))
    from PIL import Image
    for phase in ("offline","match"):
        assert values(phase+"cancel")=={**{f[3]:f[5] for f in FIELDS},"r_stSunMode":0}
        for label,_,_,saved,preview,default in FIELDS:
            prefix=phase+"-"+label
            def picture(which):
                path=mod/"screenshots"/(prefix+"-"+which+".tga")
                with Image.open(path) as frame: frame.save(evidence/(path.stem+".png"))
                return samples(path,(16,58,622,410))
            held=values(prefix+"held")
            assert held["st_setupSunModePreview"]==1 and held["r_stSunMode"]==0 and held[saved]==default,(run,prefix,held)
            assert (16<held[preview]<19 if label=="hour" else 95<held[preview]<=100),(run,prefix,held)
            assert values(prefix+"released")[preview]==-1,(run,prefix)
            menu,low,high,returned=map(picture,("menu","low","high","released"))
            delta=difference(low,high)
            report[prefix]={"saved_while_held":held[saved],"preview_while_held":held[preview],
                            "menu_to_preview":round(difference(menu,low),3),"low_to_high":round(delta,3),
                            "returned_menu":round(difference(menu,returned),3)}
            assert difference(menu,low)>9 and difference(menu,returned)<difference(menu,low)*.28,(run,prefix,report[prefix])
            assert delta>.015,(run,prefix,report[prefix])
    (evidence/"interaction.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report),flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("renderer","engine","ui"):parser.add_argument(arg,type=Path)
    parser.add_argument("--output",type=Path,help="Directory for preview captures and measurements.")
    args=parser.parse_args()
    check(args.renderer.resolve(),args.engine.resolve(),args.ui.resolve(),args.output)
