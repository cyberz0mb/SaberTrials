"""Keep the previous verified Saber Trials installation as a single rollback."""
import hashlib
import json
import os
import stat
import sys
import tempfile
from pathlib import Path


def _hash(file):
    digest = hashlib.sha256()
    with file.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _plain(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 1024:
        raise ValueError(f"Linked path in rollback: {path}")


def _inspect(root, folder, *, current):
    base = root / "dist" / "backups"
    if folder.parent != base or folder.name in ("", ".", ".."):
        raise ValueError(f"Expected one folder under {base}")
    for path in (base.parent, base, folder):
        _plain(path)
    if folder.resolve() != folder:
        raise ValueError("Unexpected backup location")

    # Only a complete installer manifest may take over the rollback slot.
    files, dirs = {}, []
    def scan(directory):
        for file in directory.iterdir():
            _plain(file)
            if file.is_dir():
                scan(file)
            elif file.is_file():
                files[file.relative_to(folder).as_posix()] = _hash(file)
            else:
                raise ValueError(f"Unexpected rollback entry: {file}")
        dirs.append(directory)
    scan(folder)
    manifest = json.loads((folder / "manifest.json").read_text(encoding="utf-8-sig"))
    before, after = manifest["before"], manifest["after"]
    if not before or before.keys() != after.keys():
        raise ValueError("Incomplete rollback manifest")
    for name, digest in before.items():
        relative = Path(name)
        if relative.anchor or ".." in relative.parts or ":" in name:
            raise ValueError("Unexpected rollback target")
        if digest is not None and files.get(relative.as_posix()) != digest:
            raise ValueError(f"Rollback hash mismatch: {name}")
        if current:
            target = root / relative
            if target.resolve() != target or _hash(target) != after[name]:
                raise ValueError(f"Installed file differs: {name}")
    return files, dirs


def _remove_verified(folder, files, directories):
    # Remove only explicitly inventoried files. Leave unexpected entries alone.
    for name in files:
        (folder / name).unlink()
    for directory in directories:
        directory.rmdir()


def discard_restored(root, backup):
    """Drop redundant staging after a failed install only if restoration succeeded."""
    root, backup = Path(root).resolve(), Path(backup).absolute()
    if backup.parent != root / "dist" / "backups":
        return
    try:
        files, dirs = _inspect(root, backup, current=False)
        before = json.loads((backup / "manifest.json").read_text(encoding="utf-8"))["before"]
        allowed = {Path(n).as_posix() for n, v in before.items() if v is not None}
        if set(files) != allowed | {"manifest.json"}:
            return
        for name, expected in before.items():
            path = root / name
            if path.resolve() != path or (_hash(path) if path.exists() else None) != expected:
                return
        _remove_verified(backup, files, dirs)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
        print(f"Keeping failed install files for recovery: {exc}", file=sys.stderr)


def retain_latest(root, backup):
    """Call after committing the new install. Never prune an unregistered folder."""
    root = Path(root).resolve()
    backup = Path(backup).absolute()
    index = root / "dist" / "current-rollback.json"
    files, _ = _inspect(root, backup, current=True)
    record = {"folder": backup.name, "files": files}
    previous = None
    if index.exists():
        _plain(index)
        old = json.loads(index.read_text(encoding="utf-8"))
        if old == record:
            return
        previous = index.parent / "backups" / old["folder"]
        if previous == backup:
            raise ValueError("Rollback was changed in place")
        old_files, old_dirs = _inspect(root, previous, current=False)
        if old_files != old["files"]:
            raise ValueError("Previous backup changed. Keeping both for inspection.")

    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=index.parent,
                                     delete=False) as out:
        json.dump(record, out, indent=2)
        out.flush()
        os.fsync(out.fileno())
    try:
        os.replace(out.name, index)
    finally:
        Path(out.name).unlink(missing_ok=True)
    if previous is not None:
        _remove_verified(previous, old_files, old_dirs)


def after_install(root, backup):
    # A retention problem should never roll back a committed game installation.
    if Path(backup).absolute().parent != Path(root).resolve() / "dist" / "backups":
        return
    try:
        retain_latest(root, backup)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
        print(f"Installed. Could not rotate the previous rollback: {exc}", file=sys.stderr)
