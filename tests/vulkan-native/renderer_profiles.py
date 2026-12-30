"""Start the shipping client with clean, migrated and explicitly saved renderer profiles."""
import argparse
from pathlib import Path
import re
import shutil

from private_desktop import run_private
from world_frames import ROOT, stage_private_runtime


def check(args, name, saved, expected, stale=False, missing=False):
    run, mod, home, command, env = stage_private_runtime(
        args.renderer, 0, "off", executable=args.engine, qa_ui=args.ui,
        prefix=name+"-", output=args.output, samples=0)
    client = mod/"client"
    for backend in ("rd-rend2","rd-vanilla"):
        shutil.copyfile(ROOT/"client"/(backend+"_x86_64.dll"),client/(backend+"_x86_64.dll"))
    if stale:
        shutil.copyfile(args.old_solar,client/"rd-solar_x86_64.dll")
    # A harmless incompatible module at the expected path exercises actual loader recovery.
    if missing:
        shutil.copyfile(client/"SDL2.dll",client/"rd-vulkan_x86_64.dll")
    index=command.index("cl_renderer")
    del command[index-1:index+2]
    command[command.index("net_port")+1]=0
    for cfg in (home/"openjk.cfg",home.parent/"base/openjk.cfg"):
        lines=[line for line in cfg.read_text().splitlines() if not re.match(r"seta? cl_renderer\s",line,re.I)]
        if saved:
            lines.append(f'seta cl_renderer "{saved}"')
        lines.extend(['seta st_lastGoodRenderer "rd-vanilla"','seta r_stSunHour "14.25"'])
        cfg.write_text("\n".join(lines)+"\n")
    (home/"loader.cfg").write_text("wait 30\nst_activeRenderer\ncl_renderer\nr_stSunHour\nwriteconfig renderer-result.cfg\nwait 5\necho ST_RENDERER_PROFILE_OK\nquit\n")
    code=run_private(command+["+exec","loader.cfg"],mod.parent,env,timeout=120)
    log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
    prefs=next(run.rglob("renderer-result.cfg")).read_text(errors="replace")
    wanted="rd-vulkan" if missing else expected
    assert code==0 and "ST_RENDERER_PROFILE_OK" in log,run
    assert f'Cvar st_activeRenderer = "{expected}"' in log and f'Cvar cl_renderer = "{wanted}"' in log,run
    assert f'seta cl_renderer "{wanted}"' in prefs and 'seta r_stSunHour "14.25"' in prefs,run
    print("PASS",name,expected,flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("engine","renderer","ui","output"):
        parser.add_argument("--"+key,required=True,type=Path)
    parser.add_argument("--old-solar",type=Path)
    a=parser.parse_args()
    cases=[("clean","","rd-vulkan"),("retired","rd-solar","rd-vulkan"),
           ("saved-rend2","rd-rend2","rd-rend2"),("saved-vanilla","rd-vanilla","rd-vanilla"),
           ("fallback","rd-vulkan","rd-vanilla",False,True)]
    if a.old_solar:
        cases.append(("retired-with-dll","rd-solar","rd-vulkan",True))
    for settings in cases:
        check(a,*settings)
