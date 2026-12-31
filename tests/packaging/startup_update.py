"""Exercise in-game updates with the real updater, installer and launcher on a private Windows desktop.

A small program stands in for the game. It uses the menu's own code to talk to the updater.
"""
import argparse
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
HELPER = "SaberTrials/client/SaberTrialsUpdate.exe"
SOURCE = ROOT / "development-source/windows-launchers"


def csc(output, *sources, target="winexe"):
    compiler = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    subprocess.run([compiler, "/nologo", "/target:" + target, "/platform:x64", "/r:System.Web.Extensions.dll",
                    "/r:System.Net.Http.dll", "/r:System.Windows.Forms.dll", f"/out:{output}", *sources], check=True)


def wait_for(check, what, seconds=60):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if check():
            return
        time.sleep(0.1)
    raise TimeoutError("Timed out waiting for " + what)


def drive(game):
    log, feed, script = game / "log.txt", game / "feed.json", game / "script.txt"
    good = json.loads(feed.read_text())
    scope = hashlib.sha256(str(game).upper().encode()).hexdigest()[:24]
    state = Path(os.environ["LOCALAPPDATA"]) / "SaberTrials/Updates" / scope
    before = {p.relative_to(game): p.read_bytes() for p in (game / "SaberTrials").rglob("*") if p.is_file()}

    def words():
        return [line.split("\t")[0] for line in log.read_text().splitlines()] if log.exists() else []

    def unchanged(label):
        now = {p.relative_to(game): p.read_bytes() for p in (game / "SaberTrials").rglob("*")
               if p.is_file() and ".update" not in p.parts}
        assert now == before, (label, set(now) ^ set(before), [str(k) for k in now if now[k] != before.get(k)])

    def play(answer, releases=good):
        log.unlink(missing_ok=True)
        (state / "releases.json").unlink(missing_ok=True)   # the updater reuses a recent answer
        script.write_text(answer)
        feed.write_text(json.dumps(releases))
        assert subprocess.Popen([game / "SaberTrials.x86_64.exe"], cwd=game).wait(75) == 0, log.read_text()
        print(answer, words(), flush=True)

    try:
        play("update", [])
        assert words() == ["start", "none"]
        unchanged("no update")

        play("later")
        assert words() == ["start", "available"]
        fields = log.read_text().splitlines()[1].split("\t")
        assert fields[1:4] == ["1.20", "1.16", str((game.parent / ASSET).stat().st_size)], fields
        unchanged("later")

        damaged = json.loads(json.dumps(good))
        damaged[0]["assets"][0]["digest"] = "sha256:" + "0" * 64
        play("update", damaged)
        assert words()[-1] == "error" and "quit" not in words()
        unchanged("damaged download")

        # Only the published checksum was wrong, so that file is a good installer the updater would reuse.
        (state / ASSET).unlink()
        (game / "cut").touch()
        play("update")
        assert words()[-1] == "error" and "quit" not in words()
        unchanged("connection lost")
        (game / "cut").unlink()

        (game / "slow").touch()
        play("cancel")
        assert words()[-1] == "cancelled"
        unchanged("cancel")
        play("close")
        assert words()[-1] == "progress"
        time.sleep(3)
        unchanged("closed while downloading")
        (game / "slow").unlink()

        # A program holds one of the files, so the installer has to put everything back.
        with (game / "SaberTrials/data.bin").open("rb"):
            play("update")
            assert words()[-1] == "quit", words()
            wait_for(lambda: words().count("start") == 2 and words()[-1] == "failed", "the old version to return")
            unchanged("blocked file")
        assert not (game / "SaberTrials/.update/journal.json").exists()

        play("update")
        assert "checked" in words() and words()[-1] == "quit", words()
        wait_for(lambda: words().count("start") == 2 and words()[-1] == "installed", "the new version to open")
        assert "Release notes from the verified test release." in log.read_text().splitlines()[-1]
        assert b"beta-1.20\n" in (game / ENGINE).read_bytes()
        assert (game / "SaberTrials/data.bin").read_bytes() == b"new data"
        assert (game / "SaberTrials/added.bin").read_bytes() == b"added"
        assert (game / "SaberTrials/server/settings.cfg").read_bytes() == b"my settings"
        assert (game / "SaberTrials/personal.pk3").read_bytes() == b"personal"
        time.sleep(1)
        play("update", [])
        assert words() == ["start", "none"], words()   # the notice is shown once
    finally:
        if state.is_dir() and len(state.name) == 24:
            shutil.rmtree(state, ignore_errors=True)


def exercise(folder, compiler):
    game = folder / "GameData"
    (game / ENGINE).parent.mkdir(parents=True)
    (game / "base").mkdir()
    for i in range(4):
        (game / f"base/assets{i}.pk3").touch()
    (game / "SaberTrials/server").mkdir()
    (game / "SaberTrials/server/settings.cfg").write_bytes(b"my settings")
    (game / "SaberTrials/personal.pk3").write_bytes(b"personal")
    (game / "SaberTrials/data.bin").write_bytes(b"old data")

    csc(folder / "UpdateFilesTest.exe", SOURCE / "UpdateFiles.cs", ROOT / "tests/update-prompt/UpdateFilesTest.cs", target="exe")
    subprocess.run([folder / "UpdateFilesTest.exe"], cwd=folder, check=True)

    native = folder / "native"
    subprocess.run(["cmake", "-S", ROOT / "tests/update-prompt", "-B", native, "-A", "x64"], check=True)
    subprocess.run(["cmake", "--build", native, "--config", "Release"], check=True)
    subprocess.run([native / "Release/update_prompt_core.exe"], check=True)
    executable = (native / "Release/stand_in_game.exe").read_bytes()
    (game / ENGINE).write_bytes(executable + b"Saber Trials Windows beta-1.16\n")

    # Replace only the HTTP transport. The shipped updater has a fixed GitHub destination.
    helper = (SOURCE / "Update.cs").read_text(encoding="utf-8-sig")
    lookup = "new HttpClientHandler { AllowAutoRedirect = false }"
    assert helper.count(lookup) == 1
    fixture = folder / "Fixture.cs"
    fixture.write_text(helper.replace(lookup, "new FixtureTransport()") + """
class FixtureTransport : HttpMessageHandler {
    static readonly string Game = Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "../.."));
    protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage r, CancellationToken token) {
        string file = r.RequestUri.Host == "api.github.com" ? "feed.json" : "../SaberTrials-Windows-Update.exe";
        file = Path.Combine(Game, file);
        return Task.FromResult(new HttpResponseMessage(HttpStatusCode.OK) { Content = new StreamContent(new Line(file)) });
    }
    class Line : FileStream {
        readonly bool download;
        public Line(string file) : base(file, FileMode.Open, FileAccess.Read, FileShare.Read) { download = file.EndsWith(".exe"); }
        public override Task<int> ReadAsync(byte[] b, int o, int n, CancellationToken token) {
            if (download && File.Exists(Path.Combine(Game, "slow"))) { Thread.Sleep(250); n = Math.Min(n, 4096); }
            if (download && File.Exists(Path.Combine(Game, "cut")) && Position > Length / 2) throw new IOException("The connection was closed.");
            return Task.FromResult(Read(b, o, n));
        }
    }
}
""", encoding="utf-8-sig")
    csc(game / HELPER, fixture, SOURCE / "UpdateFiles.cs")

    with ZipFile(folder / "fixture.zip", "w") as z:
        z.writestr(ENGINE, executable + b"Saber Trials Windows beta-1.20\n")
        z.writestr("SaberTrials/server/settings.cfg", b"new preset")
        z.writestr("SaberTrials/data.bin", b"new data")
        z.writestr("SaberTrials/added.bin", b"added")
    subprocess.run([sys.executable, ROOT / "tools/Package-Windows-Update.py", "--fix", folder / "fixture.zip",
                    "--version", "1.20", "--from-version", "1.16", "--compiler", compiler, "--output", folder], check=True)
    shutil.copy2(ROOT / "dist/windows-launchers/Release/SaberTrials.x86_64.exe", game)

    url = "https://github.com/cyberz0mb/SaberTrials/releases/download/v1.20/" + ASSET
    data = (folder / ASSET).read_bytes()
    release = {"tag_name": "v1.20", "body": "Release notes from the verified test release.",
               "assets": [{"name": ASSET, "label": "Windows update from 1.16", "digest": "sha256:" + hashlib.sha256(data).hexdigest(),
                           "size": len(data), "state": "uploaded", "browser_download_url": url}]}
    (game / "feed.json").write_text(json.dumps([release]))
    code = run_private([sys.executable, __file__, "--drive", game], game, {}, timeout=400)
    failure, steps = folder / "failure.txt", folder / "steps.txt"
    print(steps.read_text() if steps.exists() else "", end="")
    assert code == 0, (code, folder, failure.read_text() if failure.exists() else "")
    print("Passed: no update, later, damaged download, lost connection, cancel, closed game, blocked file, installation and restart.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--drive", type=Path)
    parser.add_argument("--compiler", default="ISCC.exe")
    parser.add_argument("--work", type=Path)
    args = parser.parse_args()
    if args.drive:
        sys.stdout = (args.drive.parent / "steps.txt").open("w")   # the private desktop has no console
        try:
            drive(args.drive)
        except Exception:
            import traceback
            (args.drive.parent / "failure.txt").write_text(traceback.format_exc())
            raise
    else:
        exercise(Path(tempfile.mkdtemp(dir=args.work, prefix="startup-update-")).resolve(), args.compiler)
