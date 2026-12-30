"""Apply the Vulkan scene, material, and post-processing corrections to a staged engine."""
from pathlib import Path
import subprocess


def stage_vulkan_vertex_fix(tree):
    source = Path(__file__).resolve().parents[1] / "development-source/vulkan"
    cmd = ["git", "apply", "--unsafe-paths", "--ignore-space-change",
           "--directory=" + Path(tree).resolve().as_posix()]
    for name in ("scene-lighting.patch", "attachment-capacity.patch", "vertex-shadow-fill.patch"):
        changes = str(source / name)
        if subprocess.run(cmd + ["--check", "--reverse", changes], capture_output=True).returncode:
            subprocess.run(cmd + [changes], check=True)
