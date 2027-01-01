"""Put the menu refresh into an extracted Windows source kit: stage.py SOURCE [ui] [engine]

Every kit file it replaces must still be the one the change was made from (base.json),
so newer work in the kit is never overwritten. Line endings follow the kit's file."""
import hashlib, json, pathlib, sys

here = pathlib.Path(__file__).resolve().parent
source = pathlib.Path(sys.argv[1]).resolve()
roles = sys.argv[2:] or ["ui", "engine"]
known = json.loads((here / "base.json").read_text())
listing = source / "overlays.json"
overlays = json.loads(listing.read_text())
digest = lambda data: hashlib.sha256(data).hexdigest()
plain = lambda data: data.replace(b"\r\n", b"\n")

writes, moved = [], []
for role in roles:
    for name, base in known[role].items():
        new = (here / ("overlay" if role == "ui" else role) / name).read_bytes()
        target = source / "overlays" / role / name
        old = target.read_bytes() if target.exists() else None
        if not name.endswith(".png"):
            new = plain(new)
            if old and b"\r\n" in old:
                new = new.replace(b"\n", b"\r\n")
        if old != new and (digest(plain(old)) if old is not None else None) != base:
            moved.append(f"{role}/{name}")
        writes.append((role, name, target, new))
if moved:
    sys.exit("These kit files are not the ones the change was made from:\n" + "\n".join(moved))
for role, name, target, new in writes:
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(new)
    overlays[role][name] = digest(new)
overlays = {role: dict(sorted(files.items())) for role, files in overlays.items()}
listing.write_text(json.dumps(overlays, indent=2) + "\n")
print(f"Staged {len(writes)} files.")
