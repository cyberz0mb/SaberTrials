"""Run disk-action regression checks exclusively in a new temporary game folder."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import subprocess
import sys

with TemporaryDirectory(prefix="SaberTrials-DlcUnit-") as temp:
    game = Path(temp)
    (game / "base").mkdir()
    (game / "SaberTrials").mkdir()
    profile = game / "profile"
    (profile / "base").mkdir(parents=True)
    (profile / "SaberTrials").mkdir()
    with ZipFile(profile / "base" / "profile-only.pk3", "w") as pack:
        pack.writestr("music/probe.mp3", "fixture")
    for name in ("fixture.pk3", "assets0.pk3"):
        with ZipFile(game / "base" / name, "w") as pack:
            pack.writestr("ext_data/sabers/sample.sab", "fixture")
    corrupt = game / "base" / "damaged.pk3"
    with ZipFile(corrupt, "w") as pack:
        pack.writestr("textures/probe.bin", b"INTACT CONTENT")
    corrupt.write_bytes(corrupt.read_bytes().replace(b"INTACT CONTENT",b"BROKEN CONTENT"))
    subprocess.run([sys.argv[1], str(game), str(profile)], check=True)

