"""Exercise full-screen Setup dragging with the shipping mouse, menu and renderer."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct

from scene_check import ROOT, at, fog_slider, run_private, stage_private_runtime, tap


def shot(name):
    return [f"screenshot_tga {name}", "wait 2"]


def read_settings(label, *names):
    return ["echo ST_BEGIN_"+label, *names, "echo ST_END_"+label]


def gestures(prefix, offline):
    x,y=fog_slider()
    out=["ui_openmenu "+("setup_menu" if offline else "ingame_setup"),"wait 23"]
    out+=at(50,123)+tap("MOUSE1")+["wait 5"]+at(82,240)+tap("MOUSE1")+["wait 4"]
    out+=at(x+1,y)+shot(prefix+"-fog-menu")
    out+=["st_emoteinputqa MOUSE1 1","wait 3"]+shot(prefix+"-fog-fading")
    out+=["wait 25"]+shot(prefix+"-fog-clear")
    out+=["st_emoteinputqa motion 108 0","wait 28"]+shot(prefix+"-fog-dense")
    out+=read_settings(prefix+"fogheld","st_setupFogPreview","r_stFogDensity")
    out+=["st_emoteinputqa MOUSE1 0","wait 3"]+shot(prefix+"-fog-returning")+["wait 28"]+shot(prefix+"-fog-returned")
    out+=read_settings(prefix+"fogreturned","st_setupFogPreview","r_stFogDensity")
    out+=at(445,453)+tap("MOUSE1")+["wait 15"]+read_settings(prefix+"fogcancel","r_stFogDensity")
    out+=at(565,123)+tap("MOUSE1")+["wait 12"]+at(427,252)+shot(prefix+"-camera-menu")
    out+=["st_emoteinputqa MOUSE1 1","wait 28"]+shot(prefix+"-camera-behind")
    out+=["st_emoteinputqa motion 51 0","wait 30"]+shot(prefix+"-camera-orbit")
    out+=read_settings(prefix+"cameraheld","st_setupCameraPreview","cg_thirdPersonAngle")
    out+=["st_emoteinputqa MOUSE1 0","wait 25"]+shot(prefix+"-camera-returned")
    out+=at(445,453)+tap("MOUSE1")+["wait 15"]+read_settings(prefix+"cameracancel","cg_thirdPersonAngle","st_setupCameraPreview")
    # Test Apply separately. Source-of-truth cvars must change only at this click.
    out+=at(502,252)+tap("MOUSE1")+["wait 22"]+at(558,453)+tap("MOUSE1")+["wait 22"]
    out+=read_settings(prefix+"cameraapply","cg_thirdPersonAngle")
    return out


def samples(path,region):
    data=path.read_bytes()
    w,h,bits=struct.unpack_from("<HHB",data,12)
    assert bits==24 and data[2]==2
    x0,y0,x1,y1=region
    return [data[18+3*((h-1-y)*w+x):21+3*((h-1-y)*w+x)]
            for y in range(y0*h//480,y1*h//480,4) for x in range(x0*w//640,x1*w//640,4)]


def difference(a,b):
    return sum(sum(abs(u-v) for u,v in zip(x,y)) for x,y in zip(a,b))/(3*len(a))


def check(render,exe,ui):
    backend=render.name.split("_")[0]
    run,mod,home,game,env=stage_private_runtime(render if backend=="rd-vulkan" else ROOT/"client/rd-vulkan_x86_64.dll",
        0,"auto",executable=exe,qa_ui=ui,prefix="setup-live-"+backend+"-",samples=4)
    if backend!="rd-vulkan":
        shutil.copyfile(render,mod/"client"/render.name)
        game[game.index("rd-vulkan")]=backend
        for cfg in (home/"openjk.cfg",home.parent/"base/openjk.cfg"):
            cfg.write_text(cfg.read_text().replace('cl_renderer "rd-vulkan"',f'cl_renderer "{backend}"'))
    commands=["set developer 1","set con_notifytime 0","set fixedtime 16","set r_stWeather 1","set r_stFogDensity 0",
              "set cg_thirdPersonAngle 0","set cg_thirdPerson 1","set cg_thirdPersonRange 85","wait 110"]
    commands+=gestures("offline",True)
    commands+=["set cg_thirdPersonAngle 0","set g_gametype 0","set g_warmup 0","devmap mp/ffa3","wait 120","team free",
               "wait 40","forcechanged","devmap mp/ffa3","wait 110","team free","wait 30","weapon 3","wait 10","+attack","wait 8",
               "-attack","setviewpos 728 1424 -32 225","wait 150","togglemenu","wait 18"]
    commands+=gestures("match",False)+["st_activeRenderer","echo ST_LIVE_DONE","wait 2","quit"]
    (home/"preview-input.cfg").write_text("\n".join(commands)+"\n")
    code=run_private(game+["+exec","preview-input.cfg"],mod.parent,env,timeout=145)
    log=re.sub(r"\^[0-9]","",(home/"qconsole.log").read_text(errors="replace"))
    assert code==0 and "ST_LIVE_DONE" in log and f'Cvar st_activeRenderer = "{backend}"' in log,run
    screenshots=mod/"screenshots"
    report={"renderer":backend,"renderer_sha256":hashlib.sha256(render.read_bytes()).hexdigest(),
            "client_sha256":hashlib.sha256(exe.read_bytes()).hexdigest(),"ui_sha256":hashlib.sha256(ui.read_bytes()).hexdigest()}
    for prefix in ("offline","match"):
        def settings(key):
            text=log.split("ST_BEGIN_"+prefix+key)[-1].split("ST_END_"+prefix+key)[0]
            return dict(re.findall(r'Cvar (\w+) = "([^"]*)"',text))
        def picture(key,region=(12,45,621,425)):
            return samples(screenshots/(prefix+"-"+key+".tga"),region)
        fog=settings("fogheld")
        assert 85<float(fog["st_setupFogPreview"])<100 and float(fog["r_stFogDensity"])==0,(run,prefix,fog)
        assert float(settings("fogreturned")["st_setupFogPreview"])==-1 and float(settings("fogcancel")["r_stFogDensity"])==0,(run,prefix)
        cam=settings("cameraheld")
        assert float(cam["cg_thirdPersonAngle"])==0 and (prefix=="offline" or "cg_thirdPersonAngle" in cam["st_setupCameraPreview"]),(run,cam)
        assert float(settings("cameracancel")["cg_thirdPersonAngle"])==0 and not settings("cameracancel")["st_setupCameraPreview"],(run,prefix)
        assert 140<float(settings("cameraapply")["cg_thirdPersonAngle"])<=180,(run,prefix,settings("cameraapply"))
        base=picture("fog-menu")
        metrics={name:round(difference(base,picture("fog-"+name)),2) for name in ("fading","clear","dense","returning","returned")}
        metrics["change_while_dragging"]=round(difference(picture("fog-clear"),picture("fog-dense")),2)
        metrics["orbit_change"]=round(difference(picture("camera-behind"),picture("camera-orbit")),2)
        metrics["camera_menu_restored"]=round(difference(picture("camera-menu"),picture("camera-returned")),2)
        assert metrics["clear"]>10 and metrics["change_while_dragging"]>6 and metrics["orbit_change"]>8,(run,prefix,metrics)
        assert metrics["returned"]<metrics["clear"]*.20 and metrics["camera_menu_restored"]<9,(run,prefix,metrics)
        assert metrics["fading"]+.5<metrics["clear"] and metrics["returning"]+.5<metrics["dense"],(run,prefix,metrics)
        report[prefix]=metrics
    (run/"preview-report.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report),flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("renderer","executable","ui"): parser.add_argument(arg,type=Path)
    args=parser.parse_args()
    check(args.renderer.resolve(),args.executable.resolve(),args.ui.resolve())
