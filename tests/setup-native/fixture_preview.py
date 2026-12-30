"""Hold the actual enhanced lighting sliders in a stock Tatooine match."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/compatibility/weather"))
from scene_check import at, run_private, stage_private_runtime
from preview import difference, read_settings, samples, shot


def run(renderer, engine, ui, output, lamp_position):
    backend = renderer.name.split("_")[0]
    vulkan = renderer if backend == "rd-vulkan" else ROOT / "client/rd-vulkan_x86_64.dll"
    _, mod, home, game, env = stage_private_runtime(vulkan, 0, "off", executable=engine,
        qa_ui=ui, prefix="lighting-slider-", link_binaries=False, samples=0)
    if backend != "rd-vulkan":
        shutil.copyfile(renderer, mod / "client" / renderer.name)
    game[game.index("cl_renderer")+1] = backend
    fields = [
        # name, preview transport, page and group buttons, bounds and saved value
        ("r_stLampReach","st_setupLampReachPreview",4001,4120,0,8,4),
        ("r_stEmissionLight","st_setupEmissionLightPreview",4001,4120,0,2,1),
        ("r_stIndirectLight","st_setupIndirectLightPreview",4001,4120,0,2,1),
        ("r_stSunBrightness","st_setupSunBrightnessPreview",4001,4121,0,2,1),
        ("r_stShadowSoftness","st_setupShadowSoftnessPreview",4002,4120,0,100,75),
    ]
    vulkan_family = backend in ("rd-vulkan", "rd-solar")
    if vulkan_family:
        fields.append(("r_stShadowDistance","st_setupShadowDistancePreview",4002,4120,768,3072,1536))
    fields.append(("r_stAmbientFill","st_setupAmbientFillPreview",4001,4121,0,.2,.025))
    settings = dict(cl_renderer=backend, st_lightingMode=0, st_menuTheme=1, r_stSunMode=1,
                    r_stSunHour=16, r_stLampLights=1, r_stBouncedLight=1, r_stLampShadows=1,
                    r_dynamiclight=1, r_dlightMode=2 if vulkan_family else 1,
                    r_shadowFilter=2, r_stWeather=1, r_stDust=0, r_stFogDensity=0,
                    r_autoexposure=0, r_ext_multisample=0, r_ext_supersample=0)
    settings.update({name:default for name, _, _, _, _, _, default in fields})
    for cfg in (home/"openjk.cfg", home.parent/"base/openjk.cfg"):
        with cfg.open("a") as file:
            for name,value in settings.items():
                file.write(f'seta {name} "{value}"\n')
    header = (ROOT/"dist/compat/frontend/codemp/ui/st_setup_catalog.h").read_text()
    names = re.findall(r'^ \{"([^"]+)"', header, re.M)
    commands = ["set developer 1", "set con_notifytime 0", "set fixedtime 16", "set cg_draw2D 0",
                "wait 65","ui_openmenu setup_menu","wait 20","st_setupqa click 4001","wait 5",
                "st_setupqa click 4112","wait 5","st_setupqa click 4113","wait 5"]
    pages=(("lighting",4001,4120),("sun-and-glow",4001,4121),("materials",4001,4122),
           ("shadows",4002,4120),("shadow-advanced",4002,4121))
    for label,page,group in pages:
        commands += [f"st_setupqa click {page}","wait 4",f"st_setupqa click {group}","wait 5"]
        commands += at(9,140)+shot("page-"+label)
    commands += ["st_setupqa click 2901","wait 4","st_setupqa click 2900","wait 4",
                "set developer 0", "set g_gametype 0", "devmap mp/ffa3", "wait 90", "team free", "wait 25",
                "forcechanged", "devmap mp/ffa3", "wait 90", "team free", "wait 30",
                "team spectator", "wait 20", "setviewpos "+" ".join(map(str,lamp_position)),
                "wait 120", "set developer 1", "togglemenu", "wait 16", "ui_openmenu ingame_setup", "wait 20"]
    for name,transport,page,group,_,_,_ in fields:
        if name=="r_stSunBrightness":
            commands+=["st_emoteuiqa resume","wait 15","setviewpos 728 1424 -32 225","wait 120",
                       "togglemenu","wait 15","ui_openmenu ingame_setup","wait 20"]
        if backend=="rd-solar" and name=="r_stShadowSoftness":
            # The afternoon ship shadow fills this view. At noon the same view
            # includes its boundary on the courtyard floor.
            commands+=["st_emoteuiqa resume","wait 15","r_stSunHour 12","r_stShadowStrength 100",
                       "wait 30","togglemenu","wait 15","ui_openmenu ingame_setup","wait 20"]
        if name=="r_stAmbientFill":
            # Zero the baked contribution in this additional actor-only scene
            # to make the minimum in the character's lighting grid observable.
            commands+=["st_emoteuiqa resume","wait 15","team free","wait 35","model kyle/default",
                       "set r_stIndirectLight 0","set cg_thirdPerson 1","set cg_thirdPersonRange 65",
                       "set cg_thirdPersonVertOffset 12","setviewpos 122 1724 260 180","wait 140",
                       "togglemenu","wait 15","ui_openmenu ingame_setup","wait 20"]
        slider=2400+names.index(name)
        commands += [f"st_setupqa click {page}", "wait 4", f"st_setupqa click {group}", "wait 4",
                     f"st_setupqa asserthit {slider} 1", f"st_setupqa dragstart {slider} 0.015","wait 25"]
        commands += shot(name+"-low") + read_settings(name+"-low",name,transport)
        commands += ["st_setupqa dragmove 0.98","wait 25"] + shot(name+"-high")
        commands += read_settings(name+"-high",name,transport)
        commands += ["st_setupqa dragmove 0.015","wait 25"] + shot(name+"-repeat")
        commands += ["st_setupqa dragend","wait 25",f"st_setupqa assertvar {transport} -1",
                     "st_setupqa click 2901","wait 6"]
    commands += ["st_activeRenderer","echo ST_FIXTURE_PREVIEWS_DONE","quit"]
    (home/"fixture-preview.cfg").write_text("\n".join(commands)+"\n")
    code=run_private(game+["+exec","fixture-preview.cfg"],mod.parent,env,timeout=300)
    log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
    assert not code and "ST_SETUP_FAIL" not in log and "ST_FIXTURE_PREVIEWS_DONE" in log,home
    assert f'Cvar st_activeRenderer = "{backend}"' in log,home
    report={"renderer":backend,"sha256":hashlib.sha256(renderer.read_bytes()).hexdigest(),
            "engine":hashlib.sha256(engine.read_bytes()).hexdigest(),"ui":hashlib.sha256(ui.read_bytes()).hexdigest(),
            "position":lamp_position,"sliders":{}}
    dest=output/backend
    dest.mkdir(exist_ok=True,parents=True)
    sys.path.insert(0,str(ROOT/"dist/compat/weather-tools"))
    from PIL import Image
    for label,_,_ in pages:
        path=mod/"screenshots"/("page-"+label+".tga")
        with Image.open(path) as frame:
            frame.save(dest/(path.stem+".png"))
    for name,transport,_,_,minimum,maximum,default in fields:
        def response(tag):
            part=log.split("ST_BEGIN_"+name+"-"+tag)[1].split("ST_END_"+name+"-"+tag)[0]
            values={n:float(v) for n,v in re.findall(r'Cvar (\w+) = "([^"]*)"',part)}
            assert values[name]==default,(home,name,tag,values)
            return values[transport]
        low,high=response("low"),response("high")
        assert low<minimum+.05*(maximum-minimum) and high>maximum-.05*(maximum-minimum),(home,name,low,high)
        pictures=[]
        for tag in ("low","high","repeat"):
            path=mod/"screenshots"/(name+"-"+tag+".tga")
            with Image.open(path) as image:
                image.save(dest/(path.stem+".png"))
            pictures.append(samples(path,(30,40,610,422)))
        first,second,repeat=pictures
        delta=min(difference(first,second),difference(repeat,second))
        noise=difference(first,repeat)
        report["sliders"][name]={"stored":default,"preview":[low,high],"released":-1,
                                 "low_high_rgb_difference":round(delta,3),"low_repeat_rgb_difference":round(noise,3)}
    (dest/"sliders.json").write_text(json.dumps(report,indent=2)+"\n")
    # The first two controls affect fixtures in this room. Other sliders only
    # affect the appropriate scene content (e.g. outdoor sun shadows).
    for name in ("r_stLampReach","r_stEmissionLight"):
        record=report["sliders"][name]
        assert record["low_high_rgb_difference"]>record["low_repeat_rgb_difference"]+.12,(home,name,record)
    if backend=="rd-solar":
        record=report["sliders"]["r_stShadowSoftness"]
        assert record["low_high_rgb_difference"]>record["low_repeat_rgb_difference"]+.01,(home,record)
    print(dest/"sliders.json",flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("renderer","engine","ui","output"):
        parser.add_argument(arg,type=Path)
    parser.add_argument("--position",nargs=4,type=int,default=(2352,160,176,178),metavar=("X","Y","Z","YAW"))
    args=parser.parse_args()
    run(args.renderer.resolve(),args.engine.resolve(),args.ui.resolve(),args.output,args.position)
