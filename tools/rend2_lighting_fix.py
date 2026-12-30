"""Stage Rend2's validated lighting uploads, shadow bindings and steady transitions."""
from pathlib import Path
import subprocess


def stage_rend2_lighting(tree):
    patches = Path(__file__).resolve().parents[1] / "development-source/compatibility"
    command = ["git", "apply", "--unsafe-paths", "--ignore-space-change",
               "--directory=" + Path(tree).resolve().as_posix()]
    for name in ("rend2-lighting.patch", "rend2-vertex-materials.patch"):
        patch = str(patches / name)
        if subprocess.run(command + ["--reverse", "--check", patch], capture_output=True).returncode == 0:
            continue
        subprocess.run(command + ["--check", patch], check=True)
        subprocess.run(command + [patch], check=True)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    stage_rend2_lighting(parser.parse_args().engine)
