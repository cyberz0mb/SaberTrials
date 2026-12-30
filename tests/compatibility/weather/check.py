"""Build the offline renderer fixture and exercise it on the installed stock Tatooine map."""
from pathlib import Path
import subprocess
import tempfile
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BUILD = ROOT / "dist/compat/weather-test"
STOCK = ROOT.parent / "base"


def main():
    subprocess.run(["cmake", "-S", str(HERE), "-B", str(BUILD)], check=True)
    subprocess.run(["cmake", "--build", str(BUILD), "--config", "Release", "--parallel", "2"], check=True)
    candidates = [BUILD / "Release/weather_fixture.exe", BUILD / "weather_fixture", BUILD / "weather_fixture.exe"]
    binary = next(p for p in candidates if p.is_file())
    with zipfile.ZipFile(STOCK / "assets1.pk3") as assets:
        names = {i.filename.lower() for i in assets.infolist()}
        assert {"gfx/effects/snowflake1.tga", "gfx/effects/alpha_smoke.tga"} <= names
    with tempfile.TemporaryDirectory(dir=BUILD) as directory, zipfile.ZipFile(STOCK / "assets0.pk3") as assets:
        bsp = Path(directory) / "ffa3.bsp"
        bsp.write_bytes(assets.read("maps/mp/ffa3.bsp"))
        subprocess.run([str(binary), str(bsp)], check=True)


if __name__ == "__main__":
    main()
