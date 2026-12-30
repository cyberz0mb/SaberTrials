"""Run a windowed Windows graphics test on a new desktop that is never displayed."""
import ctypes as ct
from ctypes import wintypes as wt
import os
import subprocess
import time
import uuid


class StartupInfo(ct.Structure):
    _fields_ = [
        ("cb", wt.DWORD), ("reserved", wt.LPWSTR), ("desktop", wt.LPWSTR), ("title", wt.LPWSTR),
        *[(name, wt.DWORD) for name in ("x", "y", "width", "height", "cols", "rows", "fill", "flags")],
        ("show", wt.WORD), ("bytes", wt.WORD), ("reserved2", ct.c_void_p),
        ("stdin", wt.HANDLE), ("stdout", wt.HANDLE), ("stderr", wt.HANDLE),
    ]


class ProcessInfo(ct.Structure):
    _fields_ = [("process", wt.HANDLE), ("thread", wt.HANDLE), ("pid", wt.DWORD), ("tid", wt.DWORD)]


class ProcessMemory(ct.Structure):
    _fields_ = [("size", wt.DWORD), ("faults", wt.DWORD)] + [
        (name, ct.c_size_t) for name in ("peak_working_set", "working_set", "peak_paged", "paged",
                                         "peak_nonpaged", "nonpaged", "pagefile", "peak_pagefile")]


def run_private(command, cwd, environment, timeout, metrics=None):
    user = ct.WinDLL("user32", use_last_error=True)
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    user.CreateDesktopW.argtypes = [wt.LPCWSTR, wt.LPCWSTR, ct.c_void_p, wt.DWORD, wt.DWORD, ct.c_void_p]
    user.CreateDesktopW.restype = wt.HANDLE
    user.CloseDesktop.argtypes = [wt.HANDLE]
    kernel.CreateProcessW.argtypes = [wt.LPCWSTR, wt.LPWSTR, ct.c_void_p, ct.c_void_p, wt.BOOL,
                                     wt.DWORD, ct.c_void_p, wt.LPCWSTR, ct.POINTER(StartupInfo),
                                     ct.POINTER(ProcessInfo)]
    kernel.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
    kernel.GetExitCodeProcess.argtypes = [wt.HANDLE, ct.POINTER(wt.DWORD)]
    kernel.TerminateProcess.argtypes = [wt.HANDLE, wt.UINT]
    kernel.CloseHandle.argtypes = [wt.HANDLE]
    name = "SaberTrialsQA" + uuid.uuid4().hex
    # Read, enumerate, and create window/menu objects. No desktop-switch access.
    desktop = user.CreateDesktopW(name, None, None, 0, 0xC7, None)
    if not desktop:
        raise ct.WinError(ct.get_last_error())
    process = ProcessInfo()
    try:
        startup = StartupInfo()
        startup.cb = ct.sizeof(startup)
        startup.desktop = name
        startup.flags = 1  # STARTF_USESHOWWINDOW
        startup.show = 0
        env = {**os.environ, **environment}
        env_block = ct.create_unicode_buffer("\x00".join(f"{k}={v}" for k, v in
                                            sorted(env.items(), key=lambda e: e[0].upper())) + "\x00")
        args = ct.create_unicode_buffer(subprocess.list2cmdline([str(a) for a in command]))
        if not kernel.CreateProcessW(str(command[0]), args, None, None, False,
                                     0x08000400, env_block, str(cwd), ct.byref(startup), ct.byref(process)):
            raise ct.WinError(ct.get_last_error())
        if metrics is None:
            status = kernel.WaitForSingleObject(process.process, round(timeout * 1000))
        else:
            query_memory = ct.WinDLL("psapi").GetProcessMemoryInfo
            query_memory.argtypes = [wt.HANDLE, ct.POINTER(ProcessMemory), wt.DWORD]
            memory = ProcessMemory()
            memory.size = ct.sizeof(memory)
            end = time.monotonic() + timeout
            while True:
                if query_memory(process.process, ct.byref(memory), memory.size):
                    metrics["peak_working_set_bytes"] = max(metrics.get("peak_working_set_bytes", 0),
                                                             memory.peak_working_set)
                status = kernel.WaitForSingleObject(process.process, 250)
                if status != 258 or time.monotonic() >= end:
                    break
        if status != 0:
            kernel.TerminateProcess(process.process, 1)
            kernel.WaitForSingleObject(process.process, 10000)
            if status == 258:
                raise TimeoutError("Private graphics check timed out")
            raise ct.WinError(ct.get_last_error())
        code = wt.DWORD()
        if not kernel.GetExitCodeProcess(process.process, ct.byref(code)):
            raise ct.WinError(ct.get_last_error())
        return code.value
    finally:
        if process.thread:
            kernel.CloseHandle(process.thread)
        if process.process:
            kernel.CloseHandle(process.process)
        user.CloseDesktop(desktop)
