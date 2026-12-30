"""Windows smoke test: open the real pause admin page and authenticate on loopback."""
import ctypes
import os
import re
from pathlib import Path
import secrets
import shutil
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
USER = ctypes.windll.user32


def window_for(pid):
    result = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def visit(handle, _):
        owner = ctypes.c_uint()
        USER.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        name = ctypes.create_unicode_buffer(64)
        USER.GetClassNameW(handle, name, len(name))
        if owner.value == pid and "SDL" in name.value:
            result.append(handle)
        return True

    USER.EnumWindows(visit, 0)
    return next(iter(result), None)


def press_enter(window):
    USER.PostMessageW(window, 0x100, 13, 0x1c0001)
    USER.PostMessageW(window, 0x101, 13, 0xc01c0001)


def press_tab(window):
    USER.PostMessageW(window, 0x100, 9, 0x0f0001)
    USER.PostMessageW(window, 0x101, 9, 0xc00f0001)
    time.sleep(.12)


def run(folder):
    mod = folder / "home/SaberTrials"
    mod.mkdir(parents=True)
    exe = folder / "SaberTrials.x86_64.exe"
    shutil.copyfile(ROOT / "dist/compat/build/Release/openjk.x86_64.exe", exe)
    for name in ("SDL2.dll", "OpenAL32.dll", "rd-vanilla_x86_64.dll", "SaberTrialsUI.x86_64.dll"):
        shutil.copyfile(ROOT / "client" / name, folder / name)
    secret = secrets.token_hex(10)
    (mod / "admin-test.cfg").write_text(f"""set rconPassword {secret}
set sv_pure 0
set sv_maxOOBRate 0
set sv_maxOOBRateIP 0
devmap mp/ffa3
wait 180
togglemenu
wait 30
ui_openmenu st_rcon_admin
wait 20
echo ADMIN_MENU_OPEN
""")
    settings = dict(fs_basepath=ROOT.parent, fs_homepath=folder/"home", fs_game="SaberTrials",
                    net_ip="127.0.0.1", net_port=29123, r_fullscreen=0, r_mode=3, cl_renderer="rd-vanilla",
                    s_initsound=0, com_maxfps=60, com_maxfpsUnfocused=60, com_maxfpsMinimized=60, logfile=2, developer=1)
    settings.update({f"sv_master{i}": "" for i in range(1, 6)})
    args = [str(exe)]
    for key, value in settings.items():
        args.extend(["+set", key, str(value)])
    startup = subprocess.STARTUPINFO()
    startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    proc = subprocess.Popen(args+["+exec", "admin-test.cfg"], cwd=folder,
                            env={**os.environ, "LOCALAPPDATA": str(folder/"appdata")}, startupinfo=startup,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    log = mod / "qconsole.log"
    guest = None
    try:
        def command(text):
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.settimeout(1)
                sock.sendto(b"\xff"*4 + f"rcon {secret} {text}".encode(), ("127.0.0.1",29123))
                try:
                    return sock.recv(8192).decode(errors="replace")
                except socket.timeout:
                    return ""

        deadline = time.monotonic()+65
        while time.monotonic() < deadline and proc.poll() is None:
            text = log.read_text(errors="replace") if log.exists() else ""
            if "ADMIN_MENU_OPEN" in text:
                window = window_for(proc.pid)
                if window:
                    break
            time.sleep(.15)
        else:
            raise RuntimeError("Test client did not finish loading")
        press_enter(window)
        time.sleep(.5)
        status = command("ui_stRconStatus")
        if "Type password." not in status:
            raise RuntimeError("Password button did not activate: " + status)
        for ch in secret:
            USER.PostMessageW(window, 0x102, ord(ch), 1)
        time.sleep(.15)
        press_enter(window)
        time.sleep(.7)
        assert '^71^9' in command("ui_stRconReady")
        press_tab(window)  # From the password field to Sign out, then Player list.
        press_tab(window)
        press_enter(window)
        time.sleep(.7)
        heading = command("ui_stRconLine0")
        assert "#0 " in heading, "Player list did not show roster: " + heading
        # Pass the five pairs of command inputs and buttons, then open the first player's Action popup.
        for _ in range(11):
            press_tab(window)
        press_enter(window)
        time.sleep(.7)
        assert "Actions for #0 " in command("ui_stRconTarget")
        press_enter(window)  # Cancel is initially focused.
        time.sleep(.2)
        def run_ui(action):
            command("st_admin " + action)
            time.sleep(.65)

        def target_host():
            run_ui("status")
            run_ui("select 0")
            assert "Actions for #0 " in command("ui_stRconTarget")

        def toggle_silence(caption):
            # Closing the popup returns to the roster's Action button.
            press_enter(window)
            time.sleep(.4)
            assert caption in command("ui_stRconSilence")
            press_tab(window)
            press_enter(window)
            time.sleep(.65)

        toggle_silence("Silence")
        roster = command("status st_actions")
        assert re.search(r"ST_PLAYER 0 [a-f0-9]{16} 1 ", roster)
        assert "changed slots" in command("sv_playeraction 0 invalid kick")
        command("cmd say muted-test")
        time.sleep(.6)
        assert "The server has silenced you." in log.read_text(errors="replace")
        target_host()
        toggle_silence("Unsilence")
        assert re.search(r"ST_PLAYER 0 [a-f0-9]{16} 0 ", command("status st_actions"))
        target_host()
        run_ui("ban")
        assert "local host cannot be IP-banned" in command("ui_stRconLine0")
        guest_home = folder / "guest-home"
        guest_args = args.copy()
        guest_args[guest_args.index("fs_homepath")+1] = str(guest_home)
        guest_args[guest_args.index("net_port")+1] = "29124"
        def join_guest():
            return subprocess.Popen(guest_args+["+set", "name", "RosterGuest", "+connect", "127.0.0.1:29123"],
                                    cwd=folder, env={**os.environ, "LOCALAPPDATA": str(folder/"guest-appdata")},
                                    startupinfo=startup, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        guest = join_guest()
        guest_log = guest_home / "SaberTrials/qconsole.log"
        deadline = time.monotonic()+50
        while time.monotonic() < deadline:
            if guest_log.exists() and "CL_InitCGame:" in guest_log.read_text(errors="replace"):
                break
            time.sleep(.3)
        else:
            raise RuntimeError("Second local client did not join")
        command('set ui_stRcon_sv_announce "Get ready"')
        run_ui("sv_announce")
        feedback = command("ui_stRconLine0")
        assert "Announcement sent." in feedback, (feedback, command("ui_stRconStatus"))
        for client_log in (log, guest_log):
            deadline = time.monotonic()+5
            while time.monotonic() < deadline:
                content = client_log.read_text(errors="replace")
                if re.search(r'serverCommand: \d+ : cp "\^3SERVER ANNOUNCEMENT\^7[^"]*Get ready"', content):
                    break
                time.sleep(.2)
            else:
                raise AssertionError((client_log.parent.parent.name, [line for line in content.splitlines()
                                      if "ANNOUNCEMENT" in line or "Get ready" in line or "serverCommand:" in line][-8:]))
        run_ui("status")
        assert "RosterGuest" in command("ui_stRconLine1")
        original_id = re.search(r'ST_PLAYER 1 ([a-f0-9]{16}) 0 RosterGuest', command("status st_actions"))[1]
        run_ui("select 1")
        run_ui("kick")
        assert "RosterGuest" not in command("status st_actions")
        guest.terminate()
        guest.wait()
        guest_log.unlink(missing_ok=True)
        guest = join_guest()
        deadline = time.monotonic()+50
        while time.monotonic() < deadline:
            if (guest_log.exists() and "CL_InitCGame:" in guest_log.read_text(errors="replace")
                    and "RosterGuest" in command("status st_actions")):
                break
            time.sleep(.7)
        else:
            raise RuntimeError("Test player did not rejoin")
        assert "changed slots" in command("sv_playeraction 1 " + original_id + " kick")
        run_ui("status")
        run_ui("select 1")
        run_ui("ban")
        result = " ".join(command(f"ui_stRconLine{i}") for i in range(4))
        assert "banned RosterGuest" in result, result
        assert "RosterGuest" not in command("status st_actions")
        command('set ui_stRcon_custom "echo panel-command-received"')
        time.sleep(.6)
        command("st_admin custom")
        time.sleep(.6)
        assert "panel-command-received" in command("ui_stRconLine0")
        command("st_admin logout")
        time.sleep(.6)
        assert '^70^9' in command("ui_stRconReady")
        print("PASS: login, roster, silence, unsilence, slot reuse, host protection, two-client center announcement, kick, ban, custom command and logout")
    finally:
        if guest is not None:
            if guest.poll() is None:
                guest.terminate()
            guest.wait()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="st-rcon-ui-") as scratch:
        run(Path(scratch))
