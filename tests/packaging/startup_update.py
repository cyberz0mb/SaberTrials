"""Exercise startup, consent, verified install, relaunch and notes on a private Windows desktop."""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/vulkan-native"))
from private_desktop import run_private

ASSET = "SaberTrials-Windows-Update.exe"
ENGINE = "SaberTrials/client/SaberTrials.x86_64.exe"
CSC = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"


def wait_for(check):
    end = time.monotonic() + 55
    while time.monotonic() < end:
        value = check()
        if value:
            return value
        time.sleep(0.1)
    raise TimeoutError(f"Timed out at {check}")


def drive(game):
    user = ct.windll.user32
    user.FindWindowW.argtypes = [wt.LPCWSTR, wt.LPCWSTR]
    user.FindWindowW.restype = wt.HWND
    user.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
    user.GetDlgItem.argtypes = [wt.HWND, ct.c_int]
    user.GetDlgItem.restype = wt.HWND
    def dialog(title, message, answer=0):
        def matching():
            window = user.FindWindowW("#32770" if answer else None, title)
            return window if window and (not answer or user.GetDlgItem(window, answer)) else 0
        window = wait_for(matching)
        assert user.PostMessageW(window, message, answer, 0)

    feed = game / "feed.json"
    good = json.loads(feed.read_text())
    launcher = game / "SaberTrials.x86_64.exe"
    def launch():
        return subprocess.Popen([launcher], cwd=game)
    def play_count():
        log = game / "played"
        return len(log.read_text().splitlines()) if log.exists() else 0

    # A current install or a missing connection proceeds directly to the game.
    feed.write_text("[]")
    assert launch().wait(15) == 0 and play_count() == 1
    feed.write_text(json.dumps(good))
    p = launch()
    dialog("Saber Trials", 0x111, 7)  # IDNO
    assert p.wait(15) == 0 and play_count() == 2
    corrupt = json.loads(json.dumps(good))
    corrupt[0]["assets"][0]["digest"] = "sha256:" + "0" * 64
    feed.write_text(json.dumps(corrupt))
    p = launch()
    dialog("Saber Trials", 0x111, 6)  # IDYES
    dialog("Saber Trials", 0x111, 2)  # single dismiss button in a Windows Forms message box
    assert p.wait(15) == 0 and play_count() == 3
    assert b"beta-1.16\n" in (game / ENGINE).read_bytes()
    feed.write_text(json.dumps(good))
    p = launch()
    dialog("Saber Trials", 0x111, 6)
    assert p.wait(25) == 0
    dialog("What's new in Saber Trials 1.20", 0x10)
    wait_for(lambda: play_count() == 4)
    assert b"beta-1.20\n" in (game / ENGINE).read_bytes()
    assert (game / "SaberTrials/server/settings.cfg").read_bytes() == b"my settings"
    assert (game / "SaberTrials/personal.pk3").read_bytes() == b"personal"
    assert not user.FindWindowW(None, "What's new in Saber Trials 1.20")


def exercise(folder, compiler):
    game = folder / "GameData"
    (game / ENGINE).parent.mkdir(parents=True)
    (game / "base").mkdir()
    for i in range(4):
        (game / f"base/assets{i}.pk3").touch()
    (game / "SaberTrials/server").mkdir()
    (game / "SaberTrials/server/settings.cfg").write_bytes(b"my settings")
    (game / "SaberTrials/personal.pk3").write_bytes(b"personal")
    dummy = folder / "Engine.cs"
    dummy.write_text('using System.IO; class Engine { static void Main() { File.AppendAllText("played","1\\n"); } }')
    subprocess.run([CSC, "/nologo", "/target:winexe", "/out:" + str(game / ENGINE), dummy], check=True)
    executable = (game / ENGINE).read_bytes()
    (game / ENGINE).write_bytes(executable + b"Saber Trials Windows beta-1.16\n")
    with ZipFile(folder / "fixture.zip", "w") as z:
        z.writestr(ENGINE, executable + b"Saber Trials Windows beta-1.20\n")
        z.writestr("SaberTrials/server/settings.cfg", b"new preset")
    subprocess.run([sys.executable, ROOT / "tools/Package-Windows-Update.py", "--fix", folder / "fixture.zip",
                    "--version", "1.20", "--from-version", "1.16", "--compiler", compiler, "--output", folder], check=True)
    shutil.copy2(ROOT / "dist/windows-launchers/Release/SaberTrials.x86_64.exe", game)
    helper = (ROOT / "development-source/windows-launchers/Update.cs").read_text(encoding="utf-8")
    # Replace only HTTP transport in the old test launcher. Production has a fixed GitHub destination.
    lookup = "new HttpClientHandler { AllowAutoRedirect = false }"
    assert helper.count(lookup) == 1
    fixture = folder / "Fixture.cs"
    fixture.write_text(helper.replace(lookup, "new FixtureTransport()") + """
class FixtureTransport : HttpMessageHandler {
    protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r, CancellationToken token) {
        string file = r.RequestUri.Host == "api.github.com" ? "feed.json" : "../SaberTrials-Windows-Update.exe";
        return Task.FromResult(new HttpResponseMessage(HttpStatusCode.OK) { Content = new ByteArrayContent(File.ReadAllBytes(file)) });
    }
}
""", encoding="utf-8-sig")
    subprocess.run([CSC, "/nologo", "/target:winexe", "/platform:x64", "/r:System.Web.Extensions.dll",
                    "/r:System.Net.Http.dll", "/r:System.Windows.Forms.dll", "/r:System.Drawing.dll",
                    "/out:" + str(game / ENGINE).replace("SaberTrials.x86_64.exe","SaberTrialsUpdate.exe"), fixture], check=True)
    url = "https://github.com/cyberz0mb/SaberTrials/releases/download/v1.20/" + ASSET
    data = (folder / ASSET).read_bytes()
    release = {"tag_name":"v1.20", "body":"Release notes from the verified test release.",
               "assets":[{"name":ASSET,"label":"Windows update from 1.16","digest":"sha256:" + hashlib.sha256(data).hexdigest(),
                          "size":len(data),"state":"uploaded","browser_download_url":url}]}
    (game / "feed.json").write_text(json.dumps([release]))
    code = run_private([sys.executable, __file__, "--drive", game], game, {}, timeout=160)
    assert code == 0, (code, folder)
    print("Passed no-update, decline, corrupt download, installation, relaunch and release notes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--drive", type=Path)
    parser.add_argument("--compiler", default="ISCC.exe")
    parser.add_argument("--work", type=Path)
    args = parser.parse_args()
    if args.drive:
        try:
            drive(args.drive)
        except Exception:
            import traceback
            (args.drive.parent / "failure.txt").write_text(traceback.format_exc())
            raise
    else:
        exercise(Path(tempfile.mkdtemp(dir=args.work, prefix="startup-update-")), args.compiler)
