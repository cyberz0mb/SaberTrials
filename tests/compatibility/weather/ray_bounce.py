"""Capture the incremental contribution of traced bounce from fixed native camera positions."""
import argparse
import json
from pathlib import Path
import re
import numpy as np
from PIL import Image
from daylight import capture_scene


def commands():
    out = ["set fixedtime 16", "set g_gametype 0", "set g_spawnInvulnerability 0", "set con_notifytime 0",
           "devmap mp/ffa3", "wait 95", "team free", "wait 32", "forcechanged",
           "devmap mp/ffa3", "wait 110", "team spectator", "wait 55", "st_activeRenderer"]
    def pair(name, position):
        out.extend(["set timescale 1", "set fixedtime 16", "setviewpos "+position, "wait 230",
                    "set fixedtime 0", "set timescale .01"])
        for label, value in (("off",0),("on",1),("repeat",0)):
            out.extend([f"r_stRayBounce {value}", "wait 8", f"screenshot_tga {name}-{label}", "wait 3"])
        out.extend(["set timescale 1", "set fixedtime 16"])
    out.extend(["r_stSunMode 0", "r_stLampLights 1"])
    pair("blue-room","2352 160 176 178")
    pair("lamp-room","2676 -210 223 85")
    out.extend(["r_stLampLights 0", "r_stSunMode 1", "r_stSunHour 12"])
    pair("courtyard","-1208 -912 200 0")
    out.append("r_stSunHour 0")
    pair("night","-1208 -912 200 0")
    out.extend(["r_stSunMode 0","r_stLampLights 1","forceteam 0 free","wait 120",
                "model ichigo_hollow_st/default","wait 100","cg_thirdPerson 1","cg_thirdPersonRange 82",
                "cg_thirdPersonVertOffset 12","cg_thirdPersonAngle 22","give weapons","weaponclean 4","wait 120"])
    pair("actor","2676 -210 223 85")
    out.extend(["set timescale 1","set fixedtime 16","devmap mp/ffa2","wait 100",
                "team spectator","wait 60","cg_thirdPerson 0"])
    pair("control-map","-2624 2912 544 270")
    return out + ["wait 10","echo ST_SOLAR_CAPTURE_DONE","quit"]


def measure(folder):
    results = {}
    for name in ("blue-room","lamp-room","courtyard","night","actor","control-map"):
        images=[np.asarray(Image.open(folder/f"{name}-{n}.tga").convert("RGB"),dtype=np.float32)
                for n in ("off","on","repeat")]
        before,after,repeat=images
        delta=after-(before+repeat)*.5
        stable=np.max(np.abs(repeat-before),axis=2)<=1
        if name=="control-map":
            # Upper walls of this fixed view exclude the animated pickup and the player's saber.
            stable[len(stable)//2:,:]=False
        response=delta[stable]
        if name=="actor":
            # This fixed view puts the lit character's hair beneath the white fixture.
            hair=delta[432:506,463:491]
            hair_response=hair[stable[432:506,463:491]].mean(axis=0)
        results[name]={"stable_pixels":int(stable.sum()),
                       "mean_added_rgb":[round(float(v),3) for v in response.mean(axis=0)],
                       "pixels_lifted_3":int((response.max(axis=1)>=3).sum()),
                       "extra_white_area":round(float((after.min(axis=2)>=250).mean()-
                                                      (before.min(axis=2)>=250).mean()),5)}
        if name=="actor":
            results[name]["hair_gain_rgb"]=[round(float(v),3) for v in hair_response]
    return results


def verify(results,log,device):
    for name in ("blue-room","lamp-room","courtyard","actor"):
        scene=results[name]
        assert scene["pixels_lifted_3"]>=200 and scene["extra_white_area"]<.002, (name,scene)
    assert results["actor"]["hair_gain_rgb"][0]>1, results["actor"]
    assert results["lamp-room"]["mean_added_rgb"][2]>results["lamp-room"]["mean_added_rgb"][0]
    for name in ("night","control-map"):
        assert results[name]["pixels_lifted_3"]<50, (name,results[name])
    path="Vulkan hardware queries" if device else "CPU triangles"
    assert "Ray tracing: "+path in log,path
    final_map=log.rsplit("Server Initialization",1)[-1]
    assert "mp/ffa2" in final_map and "Ray tracing:" not in final_map
    if device:
        samples=re.findall(r"Ray parity: (\d+) distinct hit distances of (\d+)",log)
        assert len(samples)>=2 and all(int(n)<=int(total)*.001 for n,total in samples),samples


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--engine",type=Path)
    parser.add_argument("--ui",type=Path)
    parser.add_argument("--device",type=int,choices=(0,1),default=1)
    args=parser.parse_args()
    settings=dict(st_lightingMode=0, r_stRayBounce=1,r_stRayHardware=args.device,r_stRayVerify=args.device,r_stBouncedLight=1,r_stIndirectLight=1,
                  r_dynamiclight=1,r_dlightMode=2,r_stLampReach=4,r_stEmissionLight=1,r_stModelPixelLight=1,
                  r_stLampShadows=1,r_stShadowSoftness=75,r_autoExposure=0,r_forceAutoExposure=0,
                  developer=1,cg_fov=90,cg_draw2D=0,st_weatherSource=2,st_weatherType=0,r_stDust=0,
                  cg_thirdPersonCameraDamp=1,cg_thirdPersonTargetDamp=1,con_notifytime=0)
    run,folder=capture_scene(args.renderer.resolve(),0,commands(),settings=settings,samples=0,size=(960,600),
                             executable=args.engine,ui=args.ui,output=args.output,timeout=480)
    results=measure(folder)
    (run/"bounce.json").write_text(json.dumps(results,indent=2)+"\n")
    verify(results,(run/"profile/SaberTrials/qconsole.log").read_text(errors="replace"),args.device)
    print(json.dumps(results,indent=2))
