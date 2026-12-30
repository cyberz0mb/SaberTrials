"""Check the Windows weather renderer and sound mixer on an outdoor/indoor Tatooine route."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private
from world_frames import stage_private_runtime, summarize


def fog_slider():
    # Graphics > World & weather. Time, precipitation and density precede fog.
    return 425,198+4*27


def tap(key):
    return [f"st_emoteinputqa {key} 1",f"st_emoteinputqa {key} 0"]


def at(x,y):
    return ["st_emoteinputqa motion -1000 -1000",f"st_emoteinputqa motion {x} {y}","wait 2"]


def fog_menu_commands():
    x,y=fog_slider()
    return (["set cg_draw2d 1","togglemenu","wait 15","ui_openmenu ingame_setup","wait 20"]+
            at(48,123)+tap("MOUSE1")+["wait 5"]+at(80,240)+tap("MOUSE1")+["wait 5"]+
            at(x+10,y)+["st_emoteinputqa MOUSE1 1","st_emoteinputqa motion 62 0","wait 5","st_emoteinputqa MOUSE1 0","wait 22",
                            "screenshot_tga fog-slider","wait 3"]+
            at(560,453)+tap("MOUSE1")+["wait 16","echo ST_FOG_MENU_VALUE","r_stFogDensity","echo ST_FOG_MENU_END","wait 2"])


def check(render, executable, baseline=False, ui=None):
    backend = render.name.split("_")[0]
    run, mod, home, game, env = stage_private_runtime(
        render if backend == "rd-vulkan" else ROOT/"client/rd-vulkan_x86_64.dll",
        0, "auto", executable=executable, qa_ui=ui, prefix="weather-"+backend+"-", samples=4)
    if backend != "rd-vulkan":
        shutil.copyfile(render, mod/"client"/render.name)
        game[game.index("rd-vulkan")] = backend
    # The original NPC loader lists at most 2048 bytes of filenames. Give this private
    # test's stock stormtrooper first priority even with an extensive installed model library.
    with ZipFile(ROOT.parent/"base/assets1.pk3") as stock, ZipFile(mod/"zzzz_weather_scene.pk3","w") as qa:
        npc=stock.read("ext_data/npcs/stormtrooper.npc").replace(b"StormTrooper",b"WeatherTrooper",1)
        qa.writestr("ext_data/npcs/0.npc",npc)
    for config in [home/"openjk.cfg", home.parent/"base/openjk.cfg"]:
        config.write_text(config.read_text().replace('cl_renderer "rd-vulkan"', f'cl_renderer "{backend}"')
                          .replace('s_initsound "0"', 's_initsound "1"'))
    game[game.index("s_initsound")+1] = 1
    env["ALSOFT_DRIVERS"] = "null"
    commands = ["set g_gametype 0", "set g_warmup 0", "set g_spawnInvulnerability 0", "set bot_minplayers 0",
                "set developer 1", "set s_show 1", "set con_notifytime 0", "set fixedtime 16",
                "set r_stWeatherDetail 2", "set r_stWeather 1", "devmap mp/ffa3", "wait 100", "team free",
                "wait 30", "forcechanged", "devmap mp/ffa3", "wait 100", "team free", "wait 30",
                "set cg_thirdPerson 1", "set cg_thirdPersonRange 85", "weapon 3", "wait 15",
                "setviewpos 728 1424 -32 225", "wait 200", "+attack", "wait 10", "-attack", "wait 90",
                "set cl_pitchspeed 90", "+lookdown", "wait 15", "-lookdown", "wait 10"]
    groups = [("clear",1,3),("rain",3,12),("snow",4,22),("covered",4,8),("off",1,3)]
    for group, mode, count in groups:
        if group == "covered":
            commands.extend(["setviewpos 2840 -400 -16 180", "wait 230"])
        commands.extend([f"set r_stWeather {mode}", "wait 2", f"echo ST_WEATHER_BEGIN_{group}", "wait 180"])
        for i in range(count):
            commands.extend([f"screenshot_tga {group}-{i:02d}", "wait 6"])
        commands.append(f"echo ST_WEATHER_END_{group}")
    densities = (0,25,55,75,100)
    if not baseline:
        commands.extend(["set r_stWeather 1", "set cg_draw2d 0", "set color1 3",
                         "setviewpos 469 1165 -32 45", "wait 200", "notarget", "set d_npcfreeze 1",
                         "npc spawn WeatherTrooper fog_target", "wait 85",
                         "setviewpos 728 1424 -32 225", "wait 230"])
        for density in densities:
            commands.extend([f"set r_stFogDensity {density}", "wait 12", "r_stFogDensity",
                             f"screenshot_tga fog-{density:03}", "wait 2"])
        commands.extend(["set r_stFogDensity 0", "wait 12", "screenshot_tga fog-restored", "wait 3"])
        commands.extend(fog_menu_commands())
    commands.extend(["st_activeRenderer", "r_stHDROutput", "echo ST_WEATHER_DONE", "wait 3", "quit"])
    (home/"weather-frames.cfg").write_text("\n".join(commands)+"\n")
    result = run_private(game+["+exec","weather-frames.cfg"],mod.parent,env,timeout=200)
    log = re.sub(r"\^[0-9]", "", (home/"qconsole.log").read_text(errors="replace"))
    assert result == 0 and "ST_WEATHER_DONE" in log and f'Cvar st_activeRenderer = "{backend}"' in log, run
    errors = [s for s in log.splitlines() if ("couldn't find image" in s.lower() or "couldn't load" in s.lower())
              and ("stweather" in s.lower() or "rainfizz" in s.lower())]
    assert not errors, errors
    digest=lambda name:hashlib.sha256((mod/"client"/name).read_bytes()).hexdigest()
    report = {"renderer":backend,"renderer_sha256":digest(render.name),
              "client_sha256":digest("SaberTrials.x86_64.exe"),"ui_sha256":digest("SaberTrialsUI.x86_64.dll"),"groups":{}}
    for group, _, count in groups:
        part = log.split("ST_WEATHER_BEGIN_"+group)[-1].split("ST_WEATHER_END_"+group)[0]
        sounds = len(re.findall(r"rainfizz[123][^\n]*Ambient",part,re.I))
        frames = [summarize(mod/"screenshots"/f"{group}-{i:02d}.tga") for i in range(count)]
        assert all(0 < f["mean_luma"] < 253 and f["most_common_luma_fraction"] < .95 for f in frames), (run,group)
        if not baseline:
            assert (sounds > 0) == (group in ("rain","snow")), (run,group,sounds)
        report["groups"][group] = {"frames":count,"sizzle_calls":sounds,
                                    "mean_luma_range":[min(f["mean_luma"] for f in frames),max(f["mean_luma"] for f in frames)]}
    if not baseline:
        report["fog"]={}
        for density in densities:
            assert f'Cvar r_stFogDensity = "{density}"' in log,(run,density)
            report["fog"][density]=summarize(mod/"screenshots"/f"fog-{density:03}.tga")
        restored=summarize(mod/"screenshots"/"fog-restored.tga")
        assert abs(restored["mean_luma"]-report["fog"][0]["mean_luma"])<2,(run,restored)
        report["restored_luma"]=restored["mean_luma"]
        assert "couldn't spawn npc" not in log.lower(), run
        section=log.split("ST_FOG_MENU_VALUE")[-1].split("ST_FOG_MENU_END")[0]
        value=re.search(r'Cvar r_stFogDensity = "([\d.]+)"',section)
        assert value and 55<=float(value[1])<=70,(run,section)
        report["saved_menu_density"]=float(value[1])
    (run/"weather-report.json").write_text(json.dumps(report,indent=2)+"\n")
    print(report,flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--ui", type=Path)
    args = parser.parse_args()
    check(args.renderer.resolve(),args.executable.resolve(),args.baseline,args.ui)
