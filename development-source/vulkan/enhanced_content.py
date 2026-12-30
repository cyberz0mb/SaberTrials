"""Stage Vulkan geometry, batch ownership and legacy GPU palette support."""
from pathlib import Path
import subprocess


def apply(engine, *, per_model_skinning=False):
    directory = Path(__file__).resolve().parent
    command = ["git", "apply", "--unsafe-paths", "--ignore-space-change",
               "--directory=" + Path(engine).resolve().as_posix()]

    def applied(patch):
        return subprocess.run(command + ["--reverse", "--check", str(patch)],
                              capture_output=True).returncode == 0

    for name in ("enhanced-content.patch", "surface-batches.patch"):
        patch = directory / name
        if not applied(patch):
            subprocess.run(command + [str(patch)], check=True)

    # The standalone renderer has no large-palette skinning fallback. The production
    # client selects CPU skinning per model and must still load those models.
    legacy = directory / "legacy-bone-palette.patch"
    if per_model_skinning:
        if applied(legacy):
            subprocess.run(command + ["--reverse", str(legacy)], check=True)
    elif not applied(legacy):
        subprocess.run(command + [str(legacy)], check=True)
