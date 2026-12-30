"""Exercise the packaged client on a hidden Windows desktop with disposable add-ons."""
from pathlib import Path
from zipfile import ZipFile
import ctypes as c
from ctypes import wintypes as wt
import os, shutil, subprocess, sys, tempfile, time

root = Path(__file__).resolve().parents[2]
engine, ui, evidence = map(Path, sys.argv[1:4])
catalog_only = "--installed-catalog" in sys.argv[4:]
match_gate = "--match-gate" in sys.argv[4:]
search_test = "--search" in sys.argv[4:]
wide = "--wide" in sys.argv[4:]
selection_test = "--selection" in sys.argv[4:]
evidence.mkdir(parents=True, exist_ok=True)
api = c.WinDLL("user32", use_last_error=True)
api.CreateDesktopW.argtypes = [wt.LPCWSTR, wt.LPCWSTR, wt.LPVOID, wt.DWORD, wt.DWORD, wt.LPVOID]
api.CreateDesktopW.restype = wt.HANDLE
api.CloseDesktop.argtypes = [wt.HANDLE]
enum = c.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
api.EnumDesktopWindows.argtypes = [wt.HANDLE, enum, wt.LPARAM]
api.GetWindowThreadProcessId.argtypes = [wt.HWND, c.POINTER(wt.DWORD)]
api.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
desk_name = "STDlcQA" + str(os.getpid())
desk = api.CreateDesktopW(desk_name, None, None, 0, 0x1ff, None)
assert desk
with tempfile.TemporaryDirectory(prefix="SaberTrials-DlcQA-") as tmp:
    install = Path(tmp) / "GameData"
    base, mod = install / "base", install / "SaberTrials"
    client = mod / "client"
    for d in (base, client): d.mkdir(parents=True)
    pattern="*.pk3" if catalog_only else "assets[0-3].pk3"
    for p in (root.parent / "base").glob(pattern): os.link(p, base / p.name)
    for p in root.glob("*.pk3"): os.link(p, mod / p.name)
    shutil.copytree(root/"ui",mod/"ui",copy_function=os.link)
    for name in ("SDL2.dll", "OpenAL32.dll", "rd-vanilla_x86_64.dll", "discord_partner_sdk.dll", "SaberTrialsDiscord.dll"):
        os.link(root / "client" / name, client / name)
    shutil.copy2(engine,client/"SaberTrials.x86_64.exe")
    shutil.copy2(ui,client/"SaberTrialsUI.x86_64.dll")
    shutil.copy2(ui,mod/"uix86_64.dll")
    if match_gate:
        for name in ("cgamex86_64.dll","jampgamex86_64.dll"):os.link(root/name,mod/name)
    sample = "textures/st_dlc_test/fixture.tga"
    for name in (() if catalog_only else ("a-library-test.pk3", "z-library-test.pk3")):
        with ZipFile(base / name, "w") as z: z.writestr(sample, name)
    if selection_test:
        assert not catalog_only
        for i in range(15):
            with ZipFile(base / f"m-pack-{i:02}.pk3","w") as z:
                z.writestr(f"sound/fixture-{i:02}.wav", b"test")
        with ZipFile(base / "y-library-test.pk3","w") as z:z.writestr(sample,b"third provider")
    if search_test and not catalog_only:
        with ZipFile(base/"b-optional.pk3.disabled","w") as z:z.writestr("sound/optional.wav","test")
        damaged=base/"c-damaged.pk3"
        with ZipFile(damaged,"w") as z:z.writestr("textures/probe.bin",b"INTACT CONTENT")
        damaged.write_bytes(damaged.read_bytes().replace(b"INTACT CONTENT",b"BROKEN CONTENT"))
        (base/"d-broken-index.pk3").write_bytes(b"not a ZIP")
    home = Path(tmp) / "home"
    profile = home / "SaberTrials"
    profile.mkdir(parents=True)
    args = {"fs_basepath":install,"fs_game":"SaberTrials","fs_homepath":home,"logfile":2,"developer":1,"com_unpackLibraries":0,
            "cl_renderer":"rd-vanilla","com_introplayed":1,"s_initsound":1,"s_volume":0,"s_musicvolume":0,"r_fullscreen":0,"r_mode":-1,
            "r_customheight":720,"r_customwidth":1280 if wide else 960,"com_maxfps":60,"com_maxfpsUnfocused":60,"st_menuTheme":1}
    (profile/"dlc_trigger.cfg").write_text("")
    (profile/"dlc_poll.cfg").write_text("exec dlc_trigger.cfg\nwait 20\nexec dlc_poll.cfg\n")
    (profile/"dlc_qa.cfg").write_text('which '+sample+'\necho DLC_TEST_READY\nexec dlc_poll.cfg\n')
    cmd = [str(client / "SaberTrials.x86_64.exe")]
    for k,v in args.items(): cmd += ["+set", k, str(v)]
    cmd += ["+exec","dlc_qa.cfg"]
    sys.path.insert(0,str(root/"tests/vulkan-native"))
    from private_desktop import StartupInfo, ProcessInfo
    kernel=c.WinDLL("kernel32",use_last_error=True)
    kernel.CreateProcessW.argtypes=[wt.LPCWSTR,wt.LPWSTR,c.c_void_p,c.c_void_p,wt.BOOL,wt.DWORD,c.c_void_p,wt.LPCWSTR,c.POINTER(StartupInfo),c.POINTER(ProcessInfo)]
    kernel.WaitForSingleObject.argtypes=[wt.HANDLE,wt.DWORD]
    kernel.TerminateProcess.argtypes=[wt.HANDLE,wt.UINT]
    kernel.CloseHandle.argtypes=[wt.HANDLE]
    env=dict(os.environ,LOCALAPPDATA=str(Path(tmp)/"appdata"))
    block=c.create_unicode_buffer("\0".join(k+"="+v for k,v in sorted(env.items()))+"\0\0")
    si=StartupInfo();si.cb=c.sizeof(si);si.desktop=desk_name
    p=ProcessInfo()
    if not kernel.CreateProcessW(None,c.create_unicode_buffer(subprocess.list2cmdline(cmd)),None,None,False,0x400,block,str(install),c.byref(si),c.byref(p)):
        raise c.WinError(c.get_last_error())
    log = profile/"qconsole.log"
    def wait(pred,timeout=35):
        deadline=time.monotonic()+timeout
        while time.monotonic()<deadline:
            if pred():return
            if kernel.WaitForSingleObject(p.process,0)==0:raise RuntimeError("Client exited")
            time.sleep(.15)
        raise TimeoutError(str(pred))
    def get_window():
        names=[]
        @enum
        def visit(h,_):
            owner=wt.DWORD();api.GetWindowThreadProcessId(h,c.byref(owner))
            if owner.value==p.pid:
                area=wt.RECT();api.GetClientRect(h,c.byref(area))
                if area.right>=900 and area.bottom>=700:names.append(h)
            return True
        api.EnumDesktopWindows(desk,visit,0)
        return names[0] if names else None
    def press(v,down):
        h=get_window();assert h
        scan=api.MapVirtualKeyW(v,0)<<16
        api.PostMessageW(h,0x100 if down else 0x101,v,scan|(1 if down else 0xc0000001))
    def key(v):
        press(v,True);time.sleep(.09)
        press(v,False);time.sleep(.2)
    def getshot(n):
        trigger=profile/"dlc_trigger.cfg"
        trigger.write_text("screenshot "+n+"\n")
        wait(lambda:any(Path(tmp).rglob(n+".jpg")),10)
        file=next(Path(tmp).rglob(n+".jpg"))
        shutil.copyfile(file,evidence/(n+file.suffix))
        trigger.write_text("")
    try:
        wait(lambda:log.exists() and "DLC_TEST_READY" in log.read_text(errors="replace"),55)
        time.sleep(1)
        if match_gate:
            (profile/"dlc_trigger.cfg").write_text("map mp/ffa3\n")
            wait(lambda:"------ Server Initialization ------" in log.read_text(errors="replace") or "Server: mp/ffa3" in log.read_text(errors="replace"),25)
            (profile/"dlc_trigger.cfg").write_text("")
            wait(lambda:"CL_InitCGame" in log.read_text(errors="replace"),45)
            time.sleep(1);key(0x1b);time.sleep(.6);key(0x44);getshot("match-pause")
            print("In-match pause menu captured after the DLC shortcut.",flush=True)
            sys.exit(0)
        key(0x44);time.sleep(1);getshot("library")
        if selection_test:
            from PIL import Image, ImageChops, ImageStat
            sys.path.insert(0,str(root/"tests/compatibility/weather"))
            from scene_check import at,tap
            def commands(lines):
                # Clear the trigger immediately so it executes once, even across vid_restart.
                token="DLC_STEP_"+str(time.monotonic_ns())
                (profile/"dlc_step.cfg").write_text("\n".join(["echo "+token]+lines)+"\n")
                (profile/"dlc_trigger.cfg").write_text("exec dlc_step.cfg\n")
                wait(lambda:token in log.read_text(errors="replace"))
                (profile/"dlc_trigger.cfg").write_text("")
                time.sleep(.45)
            def click(x,y):return at(x,y)+tap("MOUSE1")+["wait 2"]
            def changed(a,b,box):
                with Image.open(evidence/(a+".jpg")) as lhs,Image.open(evidence/(b+".jpg")) as rhs:
                    w,h=lhs.size
                    rect=tuple(round(v*scale) for v,scale in zip(box,(w/640,h/480,w/640,h/480)))
                    return max(ImageStat.Stat(ImageChops.difference(lhs.crop(rect),rhs.crop(rect))).mean)
            commands(at(548,113));getshot("conflict-hover")
            commands(tap("MWHEELDOWN"));getshot("conflict-next")
            assert changed("conflict-hover","conflict-next",(24,322,570,341))>.25
            commands(at(614,109)+["st_emoteinputqa MOUSE1 1","st_emoteinputqa motion 0 220","wait 4"])
            getshot("drag-held")
            commands(["st_emoteinputqa MOUSE1 0"]+at(250,90));getshot("drag-released")
            assert changed("library","drag-held",(168,104,412,296))>1
            assert changed("drag-held","drag-released",(168,104,412,296))<.5
            commands(click(614,103)+click(200,113)+click(156,135));getshot("two-selected")
            commands(click(210,406));getshot("batch-confirm")
            commands(click(100,315))
            names=("a-library-test.pk3","m-pack-00.pk3")
            assert all((base/n).is_file() for n in names)
            commands(click(210,406)+click(470,315))
            shelf=mod/"Removed DLC"/"base"
            wait(lambda:all((shelf/n).is_file() for n in names),18);time.sleep(3)
            assert set(f.name for f in shelf.iterdir())==set(names)
            getshot("after-remove")
            assert changed("library","after-remove",(22,425,550,444))<.5
            commands(click(200,113)+["st_emoteinputqa SHIFT 1"]+click(200,135)+["st_emoteinputqa SHIFT 0"]+click(70,406))
            wait(lambda:all((base/n).is_file() for n in names),18)
            assert not list(shelf.iterdir())
            time.sleep(3)
            select_all=["st_emoteinputqa CTRL 1"]+tap("a")+["st_emoteinputqa CTRL 0"]
            optional={p.name for p in base.glob("*.pk3") if not p.name.startswith("assets")}
            protected=[*base.glob("assets[0-3].pk3"),*mod.glob("*.pk3")]
            commands(select_all+click(210,406)+click(470,315))
            wait(lambda:{p.name for p in shelf.iterdir()}==optional,18)
            assert all(p.is_file() for p in protected)
            time.sleep(3);commands(select_all+click(70,406))
            wait(lambda:all((base/n).is_file() for n in optional) and not list(shelf.iterdir()),18)
            print("Verified hover paging, held drag, release, checkbox selection, cancellation, batch removal, quiet success, and range restoration.",flush=True)
            sys.exit(0)
        if search_test:
            if not catalog_only:
                key(0x28);key(0x28)
                for _ in range(7):key(0x09)
                key(0x0d);time.sleep(.3);getshot("damaged")
                for _ in range(7):key(0x09)
            else:
                press(0x11,True);key(ord("F"));press(0x11,False)
            if not catalog_only:key(0x0d)
            for ch in ("aizen" if catalog_only else "library"):key(ord(ch.upper()))
            getshot("search")
            key(0x0d);key(0x28);key(0x0d);getshot("search-shared")
            print("Captured live search, filtered selection, and warning details.",flush=True)
            sys.exit(0)
        if catalog_only:
            key(0x22);getshot("scrolled")
            print("Read-only installed catalog and scrolling captured.")
            sys.exit(0)
        key(0x0d);time.sleep(.4);getshot("shared")
        key(0x1b)
        # Tab from the package list through filter and details to Enable/Disable.
        for _ in range(3):key(0x09)
        getshot("focused")
        key(0x0d)
        wait(lambda:(base/"a-library-test.pk3.disabled").exists(),12)
        wait(get_window);time.sleep(3)
        assert not (base/"a-library-test.pk3").exists()
        getshot("disabled")
        key(0x0d)
        wait(lambda:(base/"a-library-test.pk3").exists(),12)
        time.sleep(3);key(0x09);key(0x0d);getshot("remove-confirmation")
        key(0x27);key(0x0d)
        removed=mod/"Removed DLC"/"base"/"a-library-test.pk3"
        wait(removed.exists,12)
        time.sleep(3);getshot("removed")
        # Restored focus is on the Move action. Cycle back to the primary action.
        for _ in range(7):key(0x09)
        key(0x0d);wait(lambda:(base/"a-library-test.pk3").exists(),12)
        print("Verified the native library, conflicts, disabling, enabling, removal, restoration and content reload.",flush=True)
    finally:
        if kernel.WaitForSingleObject(p.process,0)!=0:
            kernel.TerminateProcess(p.process,1);kernel.WaitForSingleObject(p.process,10000)
        kernel.CloseHandle(p.thread);kernel.CloseHandle(p.process)
        if log.exists():shutil.copy2(log,evidence/"client.log")
        api.CloseDesktop(desk)

