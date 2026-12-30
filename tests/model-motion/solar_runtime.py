"""Measure model and shadow bone reads on an instrumented Vulkan renderer in a Tatooine match."""
import argparse
import json
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private
from world_frames import stage_private_runtime

MODELS = {
    "ichigo_hollow_st": {"hair", "cloth"},
    "ichigo_blood_chains": {"cloth"},
    "jedi_alien": {"tail"},
}
SAMPLE = re.compile(r"SOLAR_MOTION path=(\w+) kind=(\w+) changedReads=(\d+) maxMatrixDelta=([\d.]+)")


def capture(engine, renderer, ui, model, gpu, cgame=None, output=None):
    backend=renderer.name.split("_")[0]
    if backend not in ("rd-vulkan","rd-solar"):
        raise ValueError(renderer)
    run, mod, home, command, env = stage_private_runtime(
        renderer if backend=="rd-vulkan" else ROOT / "client/rd-vulkan_x86_64.dll", 1, "off",
        executable=engine, qa_ui=ui, prefix=backend+"-"+model+"-", samples=0, output=output)
    if backend=="rd-solar":
        shutil.copyfile(renderer, mod / "client/rd-solar_x86_64.dll")
    if cgame:
        shutil.copyfile(cgame, mod / "cgamex86_64.dll")
    command[command.index("net_port")+1] = 0
    command[command.index("cl_renderer")+1] = backend
    settings = dict(cl_renderer=backend, model=model+"/default", team_model=model+"/default",
                    r_vbo_models=gpu, r_stHairMotion=1, r_stModelMotion=3, st_lightingMode=0,
                    r_stSunMode=1, r_stSunHour=11.38, r_stWorldSunShadows=1, r_stActorSunShadows=1,
                    r_stSunShadowQuality=2, r_stLampLights=1, r_stLampShadows=1, r_stShadowSoftness=75,
                    cg_shadows=3, r_dynamiclight=1, r_stDust=0, st_weatherSource=2, st_weatherType=0,
                    cg_thirdPerson=1, cg_thirdPersonRange=110, cg_thirdPersonVertOffset=10,
                    g_spawnInvulnerability=0, con_notifytime=0)
    for cfg in (home / "openjk.cfg", home.parent / "base/openjk.cfg"):
        with cfg.open("a") as stream:
            for key, value in settings.items():
                stream.write(f'\nseta {key} "{value}"')
            stream.write("\n")
    commands = ["set fixedtime 16", "devmap mp/ffa3", "wait 90", "team free", "wait 30", "forcechanged",
                "devmap mp/ffa3", "wait 100", "team free", "wait 65", "st_activeRenderer",
                "r_stSolarTraceMotion 1", "setviewpos 728 1424 -32 225", "wait 125", "model",
                "solarMotionStats reset", "+moveright", "wait 18", "-moveright", "+moveup", "wait 4",
                "-moveup", "wait 5", "screenshot_tga solar-model-motion", "wait 45", "+moveleft",
                "wait 24", "-moveleft", "wait 30", "setviewpos 2580 -210 223 85", "wait 80",
                "+moveright", "wait 15", "-moveright", "wait 15", "echo SOLAR_ON", "solarMotionStats",
                "r_stHairMotion 0", "r_stModelMotion 0", "wait 10", "solarMotionStats reset",
                "+moveleft", "wait 16", "-moveleft", "wait 8", "echo SOLAR_OFF", "solarMotionStats",
                "echo SOLAR_MODEL_END", "quit"]
    (home / "motion.cfg").write_text("\n".join(commands)+"\n")
    status = run_private(command+["+exec", "motion.cfg"], mod.parent, env, timeout=195)
    log = re.sub(r"\^[0-9]", "", (home / "qconsole.log").read_text(errors="replace"))
    if (status or "SOLAR_MODEL_END" not in log or f"model is set to {model}/default" not in log
            or not re.search(f'st_activeRenderer = "{backend}"', log, re.I)):
        raise RuntimeError(f"{backend} failed to run in {run}")
    enabled, disabled = log.split("SOLAR_ON",1)[1].split("SOLAR_OFF",1)
    metrics = {}
    for group, output in (("on",enabled),("off",disabled)):
        values = {(p,k):(int(n),float(d)) for p,k,n,d in SAMPLE.findall(output)}
        assert len(values)==12, (run, "missing render diagnostics")
        metrics[group] = {p:{k:values[p,k] for k in ("hair","cloth","tail")} for p in ("gpu","cpu","sun","lamp")}
    path = "gpu" if gpu else "cpu"
    (run / "measured-motion.json").write_text(json.dumps(metrics,indent=2)+"\n")
    for kind in MODELS[model]:
        for draw in (path, "sun", "lamp"):
            assert all(metrics["on"][draw][kind]), (run,draw,kind)
    assert all(n==0 for values in metrics["off"].values() for n,delta in values.values()), run
    print("PASS",model,path,run,flush=True)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for flag in ("engine","renderer","ui"):
        parser.add_argument("--"+flag,type=Path,required=True)
    parser.add_argument("--model",choices=MODELS,required=True)
    parser.add_argument("--cgame",type=Path,help="Match the client module in the candidate tester build")
    parser.add_argument("--gpu",type=int,choices=(0,1),required=True)
    parser.add_argument("--output",type=Path,help="Location for private game captures")
    args=parser.parse_args()
    capture(args.engine,args.renderer,args.ui,args.model,args.gpu,args.cgame,args.output)
