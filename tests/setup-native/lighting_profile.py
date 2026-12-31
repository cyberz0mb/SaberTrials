"""Verify lighting ownership on fresh, upgraded and returning Windows profiles."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import sys

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tests/vulkan-native"))
from world_frames import run_private, stage_private_runtime


def check(engine,renderer,ui,expected=None,output=None):
    same_volume=all(path.drive==ROOT.drive for path in (engine,renderer,ui))
    run,mod,home,game,env=stage_private_runtime(renderer,0,"off",executable=engine,qa_ui=ui,
                                                prefix="lighting-owner-",link_binaries=same_volume,output=output)
    profiles=(home/"openjk.cfg",home.parent/"base/openjk.cfg")
    fixture=profiles[0].read_text()
    fields=("st_lightingMode","st_activeRenderer","cg_shadows","r_stShadowStrength","r_bloom_threshold",
            "r_bloom_intensity","r_stSunHour","r_stFogDensity","r_stVulkanHDR","r_stRayBounce")
    script=home/"lighting-owner.cfg"
    result={}

    def launch(label):
        script.write_text("\n".join(["wait 170","echo ST_LIGHT_VALUES",*fields,
                                      "echo ST_LIGHT_END","wait 3","quit"])+"\n")
        args=["+set","com_maxfpsMinimized","120","+set","com_maxfpsUnfocused","120",
              "+set","com_introplayed","1","+exec",script.name]
        assert run_private(game+args,mod.parent,env,timeout=80)==0, run
        log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
        assert "ST_LIGHT_END" in log and "ST_LIGHT_VALUES" in log,run
        section=log.rsplit("ST_LIGHT_VALUES",1)[-1].split("ST_LIGHT_END")[0]
        values={}
        for field in fields:
            match=re.search(r'Cvar '+field+r' = "([^"]*)"',section,re.I)
            assert match,(label,field,section)
            values[field]=match[1]
        assert values["st_activeRenderer"]=="rd-vulkan"
        result[label]=values
        return values

    for path in profiles:
        path.unlink()  # The helper creates these two files in this test's new, isolated directory.
    fresh=launch("fresh")
    assert fresh["st_lightingMode"]=="1" and float(fresh["r_bloom_threshold"])==0.82,fresh
    if expected:
        assert int(fresh["r_stShadowStrength"])=={"performance":38,"balanced":48,"quality":55}[expected],fresh
        assert fresh["r_stRayBounce"]=="0",fresh
    assert launch("returning_auto")==fresh
    personal='seta cg_shadows "1"\nseta r_stShadowStrength "29"\nseta r_bloom_threshold "0.37"\n'
    personal+='seta r_bloom_intensity "0.18"\nseta r_stSunHour "7.25"\nseta r_stFogDensity "13"\n'
    personal+='seta r_stRayBounce "1"\n'  # saved by an older version, where it was the default
    for path in profiles:
        path.write_text(fixture+personal)
    before=launch("upgrade")
    assert before["st_lightingMode"]=="0" and before["r_stShadowStrength"]=="29",before
    assert before["r_stRayBounce"]=="0",before
    assert float(before["r_bloom_threshold"])==0.37 and float(before["r_bloom_intensity"])==0.18,before
    assert before==launch("returning_manual")
    profiles[0].unlink()
    profiles[1].write_text(fixture+personal)
    assert before==launch("upgrade_from_base")
    for path in profiles:
        path.write_text(fixture+personal+'seta st_lightingMode "1"\n')
    after=launch("enabled_auto")
    assert after["st_lightingMode"]=="1" and float(after["r_bloom_threshold"])==0.82,after
    assert after["r_stRayBounce"]==fresh["r_stRayBounce"],after
    assert all(after[n]==before[n] for n in ("r_stSunHour","r_stFogDensity","r_stVulkanHDR"))
    out=output or ROOT/"dist/verification/lighting-optimizer"
    out.mkdir(parents=True,exist_ok=True)
    evidence={"profiles":result,"engine_sha256":hashlib.sha256(engine.read_bytes()).hexdigest()}
    (out/"profile-ownership.json").write_text(json.dumps(evidence,indent=2)+"\n")
    # Release this fixture's native binary links once all client processes exit.
    for path in (game[0],mod/"cgamex86_64.dll",mod/"jampgamex86_64.dll",mod/"uix86_64.dll",
                 *(mod/"client"/n for n in ("SDL2.dll","OpenAL32.dll","SaberTrialsUI.x86_64.dll","rd-vulkan_x86_64.dll"))):
        path.unlink()
    print("Lighting profile migration, persistence and personal controls passed.",flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--engine",type=Path,default=ROOT/"client/SaberTrials.x86_64.exe")
    p.add_argument("--renderer",type=Path,default=ROOT/"client/rd-vulkan_x86_64.dll")
    p.add_argument("--ui",type=Path,default=ROOT/"client/SaberTrialsUI.x86_64.dll")
    p.add_argument("--expected-tier",choices=("performance","balanced","quality"),
                   help="Also check the known hardware class of the machine running this test.")
    p.add_argument("--output",type=Path,help="Directory for the isolated client and its results.")
    args=p.parse_args()
    check(args.engine.resolve(),args.renderer.resolve(),args.ui.resolve(),args.expected_tier,args.output)
