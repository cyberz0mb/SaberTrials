"""Check cl_pureBaseBypass against the engine's own pure-server validation.

Builds a small Linux dedicated engine from OpenJK source with the bypass staged,
then runs it once as the client and once as the server against retail assets0-3.
The game folder is only read. Needs gcc and g++, but not CMake.

  python3 tests/pure-base/check.py --openjk OPENJK_SOURCE --game-data GAMEDATA --work NEW_DIR
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import zipfile

HERE = Path(__file__).resolve().parent
STAGE = HERE.parents[1] / "development-source/pure-base/pure_base.py"
FEED = "12345"


def edit(path, old, new):
    text = path.read_text(encoding="latin-1")
    if text.count(old) != 1:
        raise ValueError(f"Expected one {old!r} in {path}")
    path.write_text(text.replace(old, new), encoding="latin-1")


def prepare(tree):
    runpy.run_path(str(STAGE))["stage"](tree)
    client = tree / "codemp/server/sv_client.cpp"
    # The verdict is kept. The fixture has no connected client to send a drop to.
    edit(client, "\t\t\tSV_SendClientSnapshot( cl );\n\t\t\tSV_DropClient( cl, \"Unpure", "\t\t\tCom_Printf( \"DROP %s\\n\", \"Unpure")
    with client.open("a", encoding="latin-1") as out:
        out.write("void FS_TestChecksumFeed( int feed );\n" + (HERE / "harness.inc").read_text())
    with (tree / "codemp/qcommon/files.cpp").open("a", encoding="latin-1") as out:
        out.write("\nvoid FS_TestChecksumFeed( int feed ) { fs_checksumFeed = feed; }\n")
    edit(tree / "codemp/server/sv_init.cpp", "void SV_Init (void) {",
         "extern void SV_InitPureTest( void );\nvoid SV_Init (void) {\n\tSV_InitPureTest();")
    version = tree / "shared/qcommon/q_version.h"
    version.write_text('#define GIT_TAG "pure-test"\n#define SOURCE_DATE __DATE__\n')


def compile_engine(tree, out):
    out.mkdir(exist_ok=True)
    common = ["-w", "-O1", "-fsigned-char", '-DARCH_STRING="x86_64"', "-DFINAL_BUILD", "-Icodemp", "-Ishared",
              "-Ilib/gsl-lite/include", "-Ilib/minizip/include", "-Ilib/zlib"]
    engine = ["-DDEDICATED", "-D_CONSOLE"]
    groups = [
        ("lib/minizip/*.c", ["-w", "-O1", "-Ilib/zlib", "-Ilib/minizip/include/minizip"]),
        ("lib/zlib/*.c", ["-w", "-O1"]),
        ("shared/qcommon/*.c", common + engine),
        ("codemp/botlib/*.cpp", common + ["-DBOTLIB"]),
        ("shared/qcommon/safe/string.cpp", common + ["-DBOTLIB"]),
        *[(pattern, common + engine) for pattern in (
            "codemp/qcommon/*.cpp", "shared/qcommon/safe/files.cpp", "codemp/icarus/*.cpp",
            "codemp/server/*.cpp", "codemp/server/NPCNav/*.cpp", "shared/sys/snapvector.cpp",
            "codemp/ghoul2/G2_gore.cpp", "codemp/rd-dedicated/*.cpp", "codemp/null/*.cpp",
            "shared/sys/sys_main.cpp", "shared/sys/sys_event.cpp", "shared/sys/sys_unix.cpp",
            "shared/sys/con_log.cpp", "shared/sys/con_tty.cpp")],
    ]
    jobs = []
    for pattern, flags in groups:
        for path in sorted(tree.glob(pattern)):
            if path.name in ("Interpreter.cpp", "Tokenizer.cpp"):  # not part of the engine targets
                continue
            name = path.relative_to(tree).as_posix()
            tool = ["g++", "-std=c++11"] if path.suffix == ".cpp" else ["gcc"]
            jobs.append([*tool, *flags, "-c", name, "-o", str(out / (name.replace("/", "_") + ".o"))])
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        list(pool.map(lambda job: subprocess.run(job, cwd=tree, check=True), jobs))
    exe = out / "pure-test"
    subprocess.run(["g++", *[job[-1] for job in jobs], "-ldl", "-lpthread", "-o", str(exe)], check=True)
    return exe


def run(exe, root, command, **values):
    args = [str(exe), "+set", "fs_basepath", str(root), "+set", "fs_homepath", str(root / "home"),
            "+set", "net_enabled", "0"]
    for name, value in values.items():
        args += ["+set", name, value]
    result = subprocess.run([*args, "+" + command, "+quit"], cwd=root, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=60)
    found = dict(re.findall(r"\b(TEXTURE|REPLY|PAKS|VERDICT) (.*?)\s*$", result.stdout, re.M))
    if not found:
        raise RuntimeError(result.stdout[-2000:])
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--openjk", type=Path, required=True)
    parser.add_argument("--game-data", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    work = args.work.resolve()
    exe = work / "objects/pure-test"
    if not exe.exists():
        shutil.copytree(args.openjk, work / "source")
        prepare(work / "source")
        exe = compile_engine(work / "source", work / "objects")

    retail = args.game_data.resolve() / "base"
    roots = {name: work / name for name in ("server", "client", "clientmod", "modserver")}
    for root in roots.values():
        shutil.rmtree(root, ignore_errors=True)
        (root / "base").mkdir(parents=True)
        for index in range(4):
            (root / "base" / f"assets{index}.pk3").symlink_to(retail / f"assets{index}.pk3")
    with zipfile.ZipFile(retail / "assets1.pk3") as pack:
        texture = next(n for n in pack.namelist() if n.startswith("textures/") and n.endswith(".jpg"))
    for name in ("client", "clientmod"):
        with zipfile.ZipFile(roots[name] / "base/zzz_replaced.pk3", "w") as pack:
            pack.writestr(texture, "REPLACED-TEX")
    # The server rejects this pack whenever the client reports it.
    with zipfile.ZipFile(roots["clientmod"] / "base/zzz_plugin.pk3", "w") as pack:
        pack.writestr("cgamex86.dll", "other cgame")
        pack.writestr("uix86.dll", "other ui")
    # Stands in for a server mod that ships its own client modules in a PK3.
    with zipfile.ZipFile(roots["modserver"] / "base/zzz_mod.pk3", "w") as pack:
        pack.writestr("cgamex86.dll", "mod cgame")
        pack.writestr("uix86.dll", "mod ui")

    paks = run(exe, roots["server"], "st_pureServer", pt_feed=FEED, pt_reply="")["PAKS"]
    modpaks = run(exe, roots["modserver"], "st_pureServer", pt_feed=FEED, pt_reply="")["PAKS"]
    print("texture:", texture)
    failed = False
    for label, mount, server, bypass, allowed, want in (
        ("bypass 1, replaced texture", "client", "server", "1", paks, ("replaced", "accepted")),
        ("bypass 0, replaced texture", "client", "server", "0", paks, ("original", "accepted")),
        ("bypass 1, client plugin in base", "clientmod", "server", "1", paks, ("replaced", "accepted")),
        ("control: plugin reported without the bypass", "clientmod", "server", "0", "", ("replaced", "kicked")),
        ("bypass 1, matching mod with its own modules", "modserver", "modserver", "1", modpaks, ("original", "kicked")),
        ("bypass 0, matching mod with its own modules", "modserver", "modserver", "0", modpaks, ("original", "accepted")),
    ):
        client = run(exe, roots[mount], "st_pureClient", pt_feed=FEED, pt_bypass=bypass,
                     pt_paks=allowed, pt_file=texture)
        verdict = run(exe, roots[server], "st_pureServer", pt_feed=FEED, pt_reply=client["REPLY"])["VERDICT"]
        got = (client["TEXTURE"], verdict)
        failed |= got != want
        print("PASS" if got == want else "FAIL", label, "->", *got, "" if got == want else f"(expected {want})")
    raise SystemExit(failed)


if __name__ == "__main__":
    main()
