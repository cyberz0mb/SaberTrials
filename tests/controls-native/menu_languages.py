"""Check the catalogs embedded in the native Windows executable against the menu and Controls sources."""
import argparse
import csv
import ctypes as ct
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]


def api():
    module = ct.WinDLL("kernel32", use_last_error=True)
    arguments = {
        "LoadLibraryExW": ([ct.c_wchar_p, ct.c_void_p, ct.c_uint32], ct.c_void_p),
        "FindResourceW": ([ct.c_void_p, ct.c_void_p, ct.c_void_p], ct.c_void_p),
        "LoadResource": ([ct.c_void_p, ct.c_void_p], ct.c_void_p),
        "SizeofResource": ([ct.c_void_p, ct.c_void_p], ct.c_uint32),
        "LockResource": ([ct.c_void_p], ct.c_void_p),
        "FreeLibrary": ([ct.c_void_p], ct.c_int),
    }
    for name, (args, result) in arguments.items():
        function = getattr(module, name)
        function.argtypes, function.restype = args, result
    return module


def controls_strings():
    ui = ROOT / "dist/compat/frontend/codemp/ui"
    source = (ui / "st_controls_catalog.h").read_text(encoding="utf8")
    entries = set()
    for label, _, _, help in re.findall(r'\{"([^"]+)","([^"]+)","([^"]+)","([^"]+)",[01]\}', source):
        entries.update((label, help))
    draw = (ui / "ui_st_controls_draw.inc").read_text(encoding="utf8")
    for array in re.findall(r'static const char\* scuSetting(?:Labels|Help)\[\]=\{(.*?)\};', draw, re.S):
        entries.update(re.findall(r'"([^"]+)"', array))
    return entries


def check(exe):
    source = ROOT / "development-source"
    canonical = source / "menu-language/navigation.tsv"
    with canonical.open(encoding="utf8", newline="") as file:
        rows = list(csv.DictReader(file, delimiter="\t"))
    assert rows and len(rows) == len({row["English"] for row in rows})
    registry = controls_strings()
    assert registry
    report = {"verifiedUtc":datetime.now(timezone.utc).isoformat(), "executable":str(exe),
              "sha256":hashlib.sha256(exe.read_bytes()).hexdigest(),
              "canonical_catalog":canonical.relative_to(ROOT).as_posix(), "phrases":len(rows),
              "distinctRegistryLabelsAndHelp":len(registry), "languages":{}}
    kernel = api()
    handle = kernel.LoadLibraryExW(str(exe), None, 2)  # Open as a data file.
    assert handle, ct.WinError()
    try:
        for lang in json.loads((source / "translator/languages.json").read_text(encoding="utf8"))[1:]:
            resource = 4100 + lang["id"]
            entry = kernel.FindResourceW(handle, resource, 10)
            assert entry, (resource, ct.WinError())
            size = kernel.SizeofResource(handle, entry)
            ptr = kernel.LockResource(kernel.LoadResource(handle, entry))
            assert ptr and 0 < size <= 1024 * 1024, resource
            data = ct.string_at(ptr, size)
            catalog = dict(row.split("\t", 1) for row in data.decode("utf8").splitlines())
            code = lang["code"]
            assert all(row[code] and catalog.get(row["English"]) == row[code] for row in rows), code
            assert catalog.keys() >= registry, (code, registry-catalog.keys())
            assembled = ROOT / "dist/compat/engine/codemp/win32/menu-catalogs" / f'{lang["id"]}.tsv'
            assert data == assembled.read_bytes(), code
            report["languages"][code] = {"resource":resource, "size":size, "sha256":hashlib.sha256(data).hexdigest(),
                                          "verifiedEntries":len(rows), "registryEntries":len(registry)}
    finally:
        kernel.FreeLibrary(handle)
    path = ROOT / "dist/verification/controls-navigation-1.21/languages.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, indent=2)+"\n")
    print(f"{len(rows)} curated phrases and {len(registry)} registry labels/help in {len(report['languages'])} catalogs. {report['sha256']}")


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("exe", type=Path)
    check(args.parse_args().exe.resolve())
