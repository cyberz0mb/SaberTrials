"""Build both Windows GameData entry points for the release packager."""
from pathlib import Path
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("SaberTrials.x86_64.exe", "SaberTrialsDed.x86_64.exe")


def build():
    output = ROOT / "dist/windows-launchers"
    subprocess.run(["cmake", "-S", ROOT / "development-source/windows-launchers",
                    "-B", output, "-A", "x64"], check=True)
    subprocess.run(["cmake", "--build", output, "--config", "Release"], check=True)
    helper = output / "Release/SaberTrialsUpdate.exe"
    compiler = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    subprocess.run([compiler, "/nologo", "/target:winexe", "/platform:x64", "/optimize+",
                    f"/out:{helper}", f"/win32icon:{ROOT / 'assets/branding/SaberTrials.ico'}",
                    "/r:System.Web.Extensions.dll", "/r:System.Net.Http.dll", "/r:System.Windows.Forms.dll",
                    *(ROOT / "development-source/windows-launchers" / name for name in ("Update.cs", "UpdateFiles.cs"))], check=True)
    return {**{name: output / "Release" / name for name in NAMES},
            "SaberTrials/client/SaberTrialsUpdate.exe": helper}


if __name__ == "__main__":
    build()
