"""Exercise the real local store in separate native process lifetimes."""
from pathlib import Path
from subprocess import run
from sys import argv
from tempfile import TemporaryDirectory

with TemporaryDirectory(prefix="saber-trials-profile-slots-") as directory:
    for action in ("create", "restart", "operations"):
        run([argv[1], action, str(Path(directory).resolve())], check=True)
    menu_home = Path(directory) / "menu fixture"
    menu_home.mkdir()
    run([argv[2], str(menu_home)], check=True)
