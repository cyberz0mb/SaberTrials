"""Check Vulkan Auto while moving only the test window between monitors on an invisible desktop."""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import traceback

from private_desktop import run_private


ROOT = Path(__file__).resolve().parents[2]
OUTPUT = re.compile(r"Saber Trials display output: ([^\r\n(]+?) \(HDR setting ([^,]+), display HDR ([^)]+)\)")


class MonitorInfo(ct.Structure):
    _fields_ = [("size", wt.DWORD), ("bounds", wt.RECT), ("work", wt.RECT), ("flags", wt.DWORD), ("device", wt.WCHAR * 32)]


class DisplayDevice(ct.Structure):
    _fields_ = [("size", wt.DWORD), ("device", wt.WCHAR * 32), ("description", wt.WCHAR * 128),
                ("flags", wt.DWORD), ("hardware_id", wt.WCHAR * 128), ("key", wt.WCHAR * 128)]


def worker(directory, data):
    user = ct.WinDLL("user32", use_last_error=True)
    kernel = ct.WinDLL("kernel32")
    user.GetThreadDesktop.argtypes = [wt.DWORD]
    user.GetThreadDesktop.restype = wt.HANDLE
    user.GetUserObjectInformationW.argtypes = [wt.HANDLE, ct.c_int, wt.LPVOID, wt.DWORD, ct.POINTER(wt.DWORD)]
    desktop = user.GetThreadDesktop(kernel.GetCurrentThreadId())
    name = ct.create_unicode_buffer(256)
    needed = wt.DWORD()
    if not user.GetUserObjectInformationW(desktop, 2, name, ct.sizeof(name), ct.byref(needed)) or not name.value.startswith("SaberTrialsQA"):
        raise RuntimeError("The monitor test requires its own non-displayed desktop")
    user.SetProcessDpiAwarenessContext.argtypes = [ct.c_void_p]
    user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
    user.GetMonitorInfoW.argtypes = [wt.HANDLE, ct.POINTER(MonitorInfo)]
    user.EnumDisplayDevicesW.argtypes = [wt.LPCWSTR, wt.DWORD, ct.POINTER(DisplayDevice), wt.DWORD]
    enum_monitor = ct.WINFUNCTYPE(wt.BOOL, wt.HANDLE, wt.HDC, ct.POINTER(wt.RECT), wt.LPARAM)
    user.EnumDisplayMonitors.argtypes = [wt.HDC, ct.POINTER(wt.RECT), enum_monitor, wt.LPARAM]
    user.MonitorFromWindow.argtypes = [wt.HWND, wt.DWORD]
    user.MonitorFromWindow.restype = wt.HANDLE
    user.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ct.c_int, ct.c_int, ct.c_int, ct.c_int, wt.UINT]
    user.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
    user.GetWindowThreadProcessId.argtypes = [wt.HWND, ct.POINTER(wt.DWORD)]
    user.GetClassNameW.argtypes = [wt.HWND, wt.LPWSTR, ct.c_int]
    enum_window = ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    user.EnumWindows.argtypes = [enum_window, wt.LPARAM]
    monitors = {}

    @enum_monitor
    def collect_monitor(handle, hdc, rect, param):
        info = MonitorInfo()
        info.size = ct.sizeof(info)
        if not user.GetMonitorInfoW(handle, ct.byref(info)):
            return True
        device = DisplayDevice()
        device.size = ct.sizeof(device)
        user.EnumDisplayDevicesW(info.device, 0, ct.byref(device), 1)
        b = info.bounds
        monitors[handle] = dict(screen=info.device, hardware_id=device.hardware_id, primary=bool(info.flags & 1),
                               bounds=[b.left, b.top, b.right, b.bottom])
        return True

    user.EnumDisplayMonitors(None, None, collect_monitor, 0)
    if len(monitors) < 2:
        raise RuntimeError(f"The private desktop exposes only {len(monitors)} monitor(s)")
    primary = next(k for k, v in monitors.items() if v["primary"])
    other = next(k for k, v in monitors.items() if not v["primary"])
    mod = directory / "profile/SaberTrials"
    mod.mkdir(parents=True)
    log = mod / "qconsole.log"
    binary = directory / "bin"
    settings = dict(fs_basepath=data, fs_homepath=mod.parent, fs_game="SaberTrials", cl_renderer="rd-vulkan",
                    r_stVulkanHDR=1, r_fullscreen=0, r_mode=-1, r_customwidth=640, r_customheight=480,
                    r_ignorehwgamma=1, in_nograb=1, in_mouse=0, s_initsound=0, logfile=2, st_discord=0,
                    com_unpackLibraries=0, com_introplayed=1, net_ip="127.0.0.1", net_port=29936)
    command = [str(binary / "SaberTrials.x86_64.exe")]
    for key, value in settings.items():
        command.extend(["+set", key, str(value)])
    command += ["+set", "com_maxfpsUnfocused", "40", "+set", "com_maxfpsMinimized", "40"]
    proc = subprocess.Popen(command, cwd=data, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        def owned_windows():
            windows = []

            @enum_window
            def collect(hwnd, param):
                pid = wt.DWORD()
                user.GetWindowThreadProcessId(hwnd, ct.byref(pid))
                if pid.value == proc.pid:
                    cls = ct.create_unicode_buffer(128)
                    user.GetClassNameW(hwnd, cls, len(cls))
                    if cls.value.startswith("SDL"):
                        windows.append(hwnd)
                return True

            user.EnumWindows(collect, 0)
            return windows

        def modes():
            return OUTPUT.findall(log.read_text(errors="replace")) if log.exists() else []

        def until(predicate):
            deadline = time.monotonic() + 45
            while time.monotonic() < deadline and proc.poll() is None:
                value = predicate()
                if value:
                    return value
                time.sleep(.15)
            raise RuntimeError(f"Timed out waiting for {predicate.__name__}, output modes: {modes()}")

        hwnd = until(owned_windows)[0]
        until(modes)
        initial = user.MonitorFromWindow(hwnd, 2)
        order = [other, primary] if initial == primary else [primary, other, primary]
        timeline = [dict(monitor=monitors[initial], output=modes()[-1])]
        for dest in order:
            start = len(modes())
            b = monitors[dest]["bounds"]
            x = (b[0] + b[2] - 640) // 2
            y = (b[1] + b[3] - 480) // 2
            # NOACTIVATE | NOZORDER | NOSIZE; the worker accepts only its own SDL window handle.
            if not user.SetWindowPos(hwnd, None, x, y, 0, 0, 0x0015):
                raise ct.WinError(ct.get_last_error())
            until(lambda: user.MonitorFromWindow(hwnd, 2) == dest)
            new = until(lambda: modes()[start:])
            timeline.append(dict(monitor=monitors[dest], output=new[-1]))
        result = dict(renderer_sha256=sha256((binary / "rd-vulkan_x86_64.dll").read_bytes()).hexdigest(), timeline=timeline)
        (directory / "display-move.json").write_text(json.dumps(result, indent=2))
        assert any(row["monitor"] == monitors[other] and row["output"] == ("SDR", "Auto", "inactive") for row in timeline), timeline
        assert timeline[-1]["output"] in (("HDR scRGB", "Auto", "active"), ("HDR10 PQ", "Auto", "active")), timeline
    finally:
        for hwnd in owned_windows():
            user.PostMessageW(hwnd, 0x0010, 0, 0)
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=Path)
    parser.add_argument("game_data", type=Path, help="An isolated game-data fixture containing base and SaberTrials")
    parser.add_argument("output", type=Path)
    parser.add_argument("--worker", action="store_true")
    args = parser.parse_args()
    directory, data = args.output.resolve(), args.game_data.resolve()
    if args.worker:
        try:
            worker(directory, data)
        except Exception:
            (directory / "failure.txt").write_text(traceback.format_exc())
            raise
    else:
        if data == ROOT.parent or not (data / "base/assets0.pk3").is_file():
            raise ValueError("Provide an isolated stock-game fixture")
        directory.mkdir(parents=True, exist_ok=False)
        binary = directory / "bin"
        binary.mkdir()
        for filename in ("SaberTrials.x86_64.exe", "SDL2.dll", "OpenAL32.dll", "SaberTrialsUI.x86_64.dll"):
            shutil.copyfile(ROOT / "dist/graphics-preview" / filename, binary / filename)
        shutil.copyfile(args.renderer, binary / "rd-vulkan_x86_64.dll")
        argv = [sys.executable, Path(__file__).resolve(), args.renderer.resolve(), data, directory, "--worker"]
        code = run_private(argv, directory, {"LOCALAPPDATA": str(directory / "local"), "SDL_AUDIODRIVER": "dummy"}, 135)
        if code:
            raise RuntimeError((directory / "failure.txt").read_text())
        print((directory / "display-move.json").read_text())
