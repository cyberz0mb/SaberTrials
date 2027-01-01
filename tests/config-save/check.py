"""Check that the engine saves the config only after a change, and saves it safely.

Builds a small Linux dedicated engine from OpenJK source with config_save.py staged.

  python3 tests/config-save/check.py --openjk OPENJK_SOURCE --work NEW_DIR [--control]

--control leaves the fix out. The checks marked "needs the fix" must then fail.
"""
import argparse
from pathlib import Path
import re
import runpy
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
STAGE = ROOT / "development-source/config-save/config_save.py"
pure = runpy.run_path(str(ROOT / "tests/pure-base/check.py"))


def build(source, work, control):
    tree = work / "source"
    shutil.copytree(source, tree)
    if not control:
        runpy.run_path(str(STAGE))["stage"](tree)
    # Stops the process part way through writing the config, like a crash.
    pure["edit"](tree / "codemp/qcommon/cvar.cpp", "void Cvar_WriteVariables( fileHandle_t f ) {",
                 '#include <cstdlib>\nvoid Cvar_WriteVariables( fileHandle_t f ) {\n'
                 '\tif ( Cvar_VariableIntegerValue( "ct_crash" ) ) {\n\t\tfflush( NULL );\n\t\t_Exit( 9 );\n\t}')
    with (tree / "codemp/server/sv_client.cpp").open("a", encoding="latin-1") as out:
        out.write((HERE / "harness.inc").read_text())
    pure["edit"](tree / "codemp/server/sv_init.cpp", "void SV_Init (void) {",
                 "extern void SV_InitConfigTest( void );\nvoid SV_Init (void) {\n\tSV_InitConfigTest();")
    (tree / "shared/qcommon/q_version.h").write_text('#define GIT_TAG "config-test"\n#define SOURCE_DATE __DATE__\n')
    return pure["compile_engine"](tree, work / "objects")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--openjk", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--control", action="store_true")
    args = parser.parse_args()
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    exe = build(args.openjk, work, args.control)
    root = work / "game"
    (root / "base").mkdir(parents=True)
    (root / "base/mpdefault.cfg").write_text("// test\n")
    home = root / "home/base"
    config = home / "openjk_server.cfg"
    temporary = home / "openjk_server.cfg.tmp"

    def run(command, **values):
        line = [str(exe), "+set", "fs_basepath", str(root), "+set", "fs_homepath", str(root / "home"), "+set", "net_enabled", "0"]
        for name, value in values.items():
            line += ["+set", name, value]
        return subprocess.run([*line, "+" + command, "+quit"], cwd=root, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, errors="replace", timeout=60)

    failed = False

    def check(label, good, detail=""):
        nonlocal failed
        failed |= not good
        print("PASS" if good else "FAIL", label, detail)

    output = run("ct_flags").stdout
    flags = dict(re.findall(r"\bFLAG (\w+) (\d)", output))
    if len(flags) != 6:
        raise RuntimeError(output[-2000:])
    check("a new setting is saved", flags["created"] == "1")
    check("looking a setting up does not save (needs the fix)", flags["lookup"] == "0")
    check("setting the same value does not save", flags["same"] == "0")
    check("a changed setting is saved", flags["changed"] == "1")
    check("a setting that becomes saved is saved", flags["archived"] == "1")
    check("server information is still sent again", flags["serverinfo"] == "1")

    run("ct_write", ct_input="first")
    saved = config.read_text()
    check("the config is written", '"first"' in saved)
    run("ct_write", ct_input="second")
    saved = config.read_text()
    check("a later save replaces it", '"second"' in saved and '"first"' not in saved)
    check("no temporary file is left", not temporary.exists())
    crashed = run("ct_write", ct_input="third", ct_crash="1")
    check("the simulated crash happened", crashed.returncode == 9)
    check("a crash while saving keeps the last config (needs the fix)", config.read_text() == saved)
    run("ct_write", ct_input="fourth")
    check("the next save works and cleans up", '"fourth"' in config.read_text() and not temporary.exists())
    # A folder in the temporary file's place: saving must fall back to the direct write.
    temporary.mkdir()
    run("ct_write", ct_input="fifth")
    check("saving still works when the temporary file cannot be made", '"fifth"' in config.read_text())

    temporary.rmdir()
    flags = dict(re.findall(r"\bFLAG (\w+) (\d)", run("ct_retry", ct_blocked=str(config)).stdout))
    written = config.is_file() and '"retried"' in config.read_text()
    check("a blocked save is kept, waits, then succeeds (needs the fix)",
          flags == {"pending": "1", "early": "1", "late": "0"} and written, str(flags))
    config.unlink(missing_ok=True)
    run("ct_retry", ct_blocked=str(config), ct_quit="1")
    check("quitting saves a blocked change (needs the fix)", config.is_file() and '"retried"' in config.read_text())
    run("ct_setquit")
    check("a change right before quitting is saved (needs the fix)", config.is_file() and '"at quit"' in config.read_text())
    # Every write to /dev/full fails like a full disk. Without the fix nothing uses the temporary file.
    saved = config.read_text() if config.is_file() else ""
    temporary.symlink_to("/dev/full")
    run("ct_write", ct_input="sixth")
    check("a full disk keeps the last config (needs the fix)", bool(saved) and config.read_text() == saved)
    raise SystemExit(failed)


if __name__ == "__main__":
    main()
