"""Exercise the release client with an isolated moderator identity and a second local player."""
import os
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import tempfile
import time

from rcon_windows_smoke import ROOT, USER, press_enter, press_tab, window_for


def run(folder):
    mod = folder / "SaberTrials"
    mod.mkdir()
    for name in ("jampgamex86_64.dll", "cgamex86_64.dll"):
        shutil.copyfile(ROOT / name, mod / name)
    candidate = ROOT / "dist/compat"
    ui = candidate / "ui-build/Release/uix86_64.dll"
    shutil.copyfile(ui, mod / ui.name)
    shutil.copyfile(ui, folder / "SaberTrialsUI.x86_64.dll")
    exe = folder / "SaberTrials.x86_64.exe"
    shutil.copyfile(candidate / "build/Release/openjk.x86_64.exe", exe)
    for name in ("SDL2.dll", "OpenAL32.dll", "rd-vanilla_x86_64.dll"):
        shutil.copyfile(ROOT / "client" / name, folder / name)

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    fixture = folder / "private"
    subprocess.run([ROOT / "dist/staff-build-tests/Release/staff_fixture.exe", fixture], check=True)
    private = fixture / "client2"
    shutil.copytree(fixture / "server/SaberTrialsStaff/servers/27977",
                    private / "SaberTrialsStaff/servers" / str(port))
    server_key = dict(line.split() for line in (fixture / "public.txt").read_text().splitlines())["server"]
    secret = secrets.token_hex(12)
    temp_home = folder / "home"
    log = temp_home / "SaberTrials/qconsole.log"
    (mod / "mod-test.cfg").write_text(f"""set rconPassword {secret}
set sv_maxOOBRate 0
set sv_maxOOBRateIP 0
set sv_pure 0
set sv_maxclients 12
set g_gametype 0
devmap mp/ffa3
wait 180
team free
staff trust {server_key}
bind F5 travel
bind F6 summon
bind F7 "staff list"
bind F8 "staff whoami"
bind F9 "staff logout"
bind F10 "staff login"
""")
    settings = dict(fs_basepath=folder, fs_cdpath=ROOT.parent, fs_homepath=temp_home, fs_game="SaberTrials",
                    net_ip="127.0.0.1", net_port=port, r_fullscreen=0, r_mode=3,
                    cl_renderer="rd-vanilla", s_initsound=0, com_maxfps=60,
                    com_maxfpsUnfocused=60, com_maxfpsMinimized=60, logfile=2)
    settings.update({f"sv_master{i}": "" for i in range(1, 6)})
    args = [exe]
    for key, value in settings.items():
        args.extend(["+set", key, str(value)])
    startup = subprocess.STARTUPINFO()
    startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
    proc = subprocess.Popen(args + ["+exec", "mod-test.cfg"], cwd=folder,
                            env={**os.environ, "LOCALAPPDATA": str(private)}, startupinfo=startup,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    guest = None

    def command(text):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.settimeout(.6)
            sock.sendto(b"\xff"*4 + f"rcon {secret} {text}".encode(), ("127.0.0.1", port))
            try:
                return sock.recv(8192)[4:].decode(errors="replace")
            except socket.timeout:
                return ""

    def logged():
        return log.read_text(errors="replace") if log.exists() else ""

    def until(check, message, timeout=10):
        end = time.monotonic() + timeout
        while proc.poll() is None and time.monotonic() < end:
            if check():
                return
            time.sleep(.2)
        raise AssertionError(message)

    def cvar(name, value):
        return f'"^7{value}^9"' in command(name)

    def shortcut(number):
        vk = 0x70 + number - 1
        code = USER.MapVirtualKeyW(vk, 0) << 16
        USER.PostMessageW(window, 0x100, vk, 1 | code)
        USER.PostMessageW(window, 0x101, vk, 0xc0000001 | code)

    def open_picker(verb, title):
        shortcut(5 if verb == "travel" else 6)
        until(lambda: cvar("ui_stStaffTitle", title) and cvar("ui_stStaffRow0", "1"), title)
        assert "PickerGuest" in command("ui_stStaffName0")

    def join():
        nonlocal guest
        home = folder / "guest"
        guest_log = home / "SaberTrials/qconsole.log"
        guest_log.unlink(missing_ok=True)
        client_args = args.copy()
        client_args[client_args.index("fs_homepath")+1] = str(home)
        client_args[client_args.index("net_port")+1] = "0"
        guest = subprocess.Popen(client_args + ["+set", "name", "PickerGuest", "+connect", f"127.0.0.1:{port}"],
                                 cwd=folder, env={**os.environ, "LOCALAPPDATA": str(folder/"guest-private")},
                                 startupinfo=startup, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        until(lambda: guest_log.exists() and "CL_InitCGame:" in guest_log.read_text(errors="replace")
              and "PickerGuest" in command("status"), "Second client did not join", 60)
        command("forceteam 1 free")
        time.sleep(1)

    try:
        until(lambda: "Staff: authenticated." in logged() and "Moderator" in logged(),
              "Fixture moderator failed to authenticate", 75)
        window = window_for(proc.pid)
        assert window
        # A fresh player starts on the profile screen. Dismiss it through the
        # picker before sending bindings that are only active during gameplay.
        command("travel")
        until(lambda: cvar("ui_stStaffPage", "No other players connected"), "Initial picker")
        time.sleep(.3)
        press_enter(window)
        until(lambda: cvar("ui_stStaffPage", "Staff session ended"), "Return to gameplay")
        before = len(logged())
        shortcut(8)
        until(lambda: "Moderator" in logged()[before:], "My staff role")
        shortcut(7)
        until(lambda: "Fixture Admin" in logged()[before:], "Staff roster")
        shortcut(5)
        until(lambda: cvar("ui_stStaffPage", "No other players connected"), "Empty picker")
        time.sleep(.3)
        press_enter(window)  # Cancel
        until(lambda: cvar("ui_stStaffPage", "Staff session ended"), "Close empty picker")
        join()
        for verb,title in (("travel","Go to player"), ("summon","Bring player here")):
            open_picker(verb,title)
            before = len(logged())
            press_tab(window)
            press_enter(window)
            until(lambda: f"| {verb} | allowed" in logged()[before:], title + " from the player picker")
        open_picker("summon","Bring player here")
        command("clientkick 1")
        until(lambda: "PickerGuest" not in command("status"), "Guest did not leave")
        guest.terminate()
        guest.wait()
        join()
        before = len(logged())
        command("staff pick 0")
        until(lambda: "disconnected" in logged()[before:] and "| summon | denied" in logged()[before:],
              "Stale player selection was not rejected")
        press_enter(window)  # Close the picker after the stale selection sent from the console.
        time.sleep(.4)
        shortcut(9)
        until(lambda: "Staff: Logged out" in logged(), "Moderator sign out")
        before = len(logged())
        shortcut(5)
        until(lambda: "sign in on a live" in logged()[before:], "Signed-out action should fail")
        shortcut(10)
        until(lambda: "Staff: authenticated." in logged()[before:], "Moderator sign in")
        print("PASS: moderator login, roster, role, empty picker, travel, summon, recycled slot and logout")
    finally:
        if guest is not None:
            if guest.poll() is None:
                guest.terminate()
            guest.wait()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="st-mod-") as temp:
        run(Path(temp))
