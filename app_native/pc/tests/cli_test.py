"""Tests of the PC program's command-line modes (no window, no game): --version, --import-save, --undo-import.

Runs the built MH4UHeavenfallPC.exe against synthetic saves (a folder with a 512-byte system file and user files, in an
emulator's layout) with MH4U_HOME pointing at a scratch folder, so nothing of a player's is touched:

    python app_native/pc/tests/cli_test.py <MH4UHeavenfallPC.exe> [scratch folder]

What it checks: the version; an import into a folder with no save, and over a save (the one replaced kept in
save_backups/<date>-import first); a folder that doesn't exist, one with no save and a missing argument (exit codes 1 and
2, the last @@error line); the extra data (extdata) coming with the save; Undo the import giving the newest copy not given
back yet (two imports in the same second included), keeping the save it replaces as <date>-undo, which it never offers; the
protocol's lines (@@stage, @@progress, @@error). Exit code: the number of checks that failed.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ZEROS = "0" * 32
failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAIL:", what)


def run(exe, args, home, timeout=60):
    env = dict(os.environ, MH4U_HOME=str(home))
    env.pop("MH4U_SAVE_FOLDER", None)
    p = subprocess.run([str(exe), *args], capture_output=True, timeout=timeout, env=env)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def data_dir(root, title="00126300"):
    return Path(root) / "sdmc" / "Nintendo 3DS" / ZEROS / ZEROS / "title" / "00040000" / title / "data" / "00000001"


def ext_dir(root, title="00126300"):
    return Path(root) / "sdmc" / "Nintendo 3DS" / ZEROS / ZEROS / "extdata" / "00000000" / ("00001263" if title == "00126300" else "00001261")


def make_source(folder, tag, with_ext=False):
    """An emulator's folder (Nintendo 3DS/<id0>/<id1>/title/00040000/00126300/data/00000001) holding a save of `tag`."""
    base = Path(folder) / "Nintendo 3DS" / ZEROS / ZEROS
    d = base / "title" / "00040000" / "00126300" / "data" / "00000001"
    d.mkdir(parents=True, exist_ok=True)
    (d / "system").write_bytes(bytes([tag]) * 512)
    (d / "user1").write_bytes(bytes([tag + 1]) * 81408)
    (d / "user2").write_bytes(b"")
    if with_ext:
        e = base / "extdata" / "00000000" / "00001263" / "user"
        e.mkdir(parents=True, exist_ok=True)
        (e / "cardbox").write_bytes(bytes([tag + 2]) * 1000)
    return Path(folder)


def current(home):
    d = data_dir(Path(home) / "user")
    return (d / "system").read_bytes()[:1] + (d / "user1").read_bytes()[:1] if (d / "system").exists() else b""


def backups(home, kind):
    root = Path(home) / "save_backups"
    return sorted(p for p in root.glob("*") if p.is_dir() and re.search(r"-" + kind + r"(-\d+)?$", p.name)) if root.exists() else []


def protocol(out):
    lines = out.splitlines()
    return [l for l in lines if l.startswith("@@")]


def main():
    exe = Path(sys.argv[1]).resolve()
    scratch = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(tempfile.mkdtemp(prefix="pc_cli_test_"))
    if scratch.exists():
        shutil.rmtree(scratch)
    scratch.mkdir(parents=True)
    home = scratch / "home"
    home.mkdir()

    # --version: the version alone, no network, exit 0 (the same string the window's title bar and log carry)
    code, out = run(exe, ["--version"], home)
    check(code == 0 and re.fullmatch(r"\d+(\.\d+)+\r?\n", out) is not None, f"--version answered {code} {out!r}")
    check(not (home / "log.txt").exists(), "--version made a log (it must not start the program)")

    # bad arguments: exit 2 and an @@error line
    code, out = run(exe, ["--import-save"], home)
    check(code == 2 and any(l.startswith("@@error ") for l in protocol(out)), f"--import-save without a folder: {code} {out!r}")

    # a folder that is not there, and one with no save: exit 1, the last @@error says why
    code, out = run(exe, ["--import-save", str(scratch / "nowhere")], home)
    check(code == 1 and protocol(out)[-1].startswith("@@error "), f"a missing folder: {code} {out!r}")
    empty = scratch / "empty"
    (empty / "sub").mkdir(parents=True)
    (empty / "sub" / "notes.txt").write_text("nothing")
    code, out = run(exe, ["--import-save", str(empty)], home)
    check(code == 1 and protocol(out)[-1].startswith("@@error "), f"a folder with no save: {code} {out!r}")
    check(not (Path(home) / "user" / "sdmc").exists(), "a refused import wrote a save")

    # the first import: no save before, so no copy; the extdata comes with it
    src1 = make_source(scratch / "src1", 10, with_ext=True)
    code, out = run(exe, ["--import-save", str(src1)], home)
    p = protocol(out)
    check(code == 0, f"import 1 exit {code}: {out!r}")
    check(p and p[-1] == "@@progress 100" and any(l.startswith("@@stage ") for l in p), f"import 1 protocol {p}")
    check(current(home) == bytes([10, 11]), f"import 1 content {current(home)!r}")
    check((ext_dir(Path(home) / "user") / "user" / "cardbox").read_bytes()[:1] == bytes([12]), "import 1 extdata")
    check(not backups(home, "import"), "import 1 made a copy of a save that was not there")
    check(not any((home / "user" / "sdmc").rglob(".mh4u-*")), "import 1 left its scratch folders")
    check(not (home / "save_import").exists(), "import 1 left save_import")

    # the second: over a save, the one replaced kept first
    src2 = make_source(scratch / "src2", 20)
    code, out = run(exe, ["--import-save", str(src2)], home)
    check(code == 0 and current(home) == bytes([20, 21]), f"import 2: {code} {current(home)!r}")
    kept = backups(home, "import")
    check(len(kept) == 1, f"import 2 copies: {[p.name for p in kept]}")
    if kept:
        d = kept[0] / "00126300" / "data"
        check((d / "system").read_bytes()[:1] == bytes([10]) and (d / "user1").read_bytes()[:1] == bytes([11]), "import 2's copy holds the save replaced")

    # the third, in the same second (a copy named -import-2)
    src3 = make_source(scratch / "src3", 30)
    code, out = run(exe, ["--import-save", str(src3)], home)
    check(code == 0 and current(home) == bytes([30, 31]), f"import 3: {code} {current(home)!r}")
    check(len(backups(home, "import")) == 2, f"import 3 copies: {[p.name for p in backups(home, 'import')]}")

    # undo: the newest copy not given back (the save before import 3), then the one before it
    code, out = run(exe, ["--undo-import"], home)
    p = protocol(out)
    check(code == 0 and p and p[-1] == "@@progress 100", f"undo 1: {code} {out!r}")
    check(current(home) == bytes([20, 21]), f"undo 1 content {current(home)!r}")
    check(len(backups(home, "undo")) == 1, f"undo 1 kept the save it replaced: {[p.name for p in backups(home, 'undo')]}")
    undo1 = backups(home, "undo")[0]
    check((undo1 / "00126300" / "data" / "system").read_bytes()[:1] == bytes([30]), "the undo's copy holds the save it replaced")
    check(sum(1 for b in backups(home, "import") if (b / "restored").exists()) == 1, "undo 1 marked one copy")
    code, out = run(exe, ["--undo-import"], home)
    check(code == 0 and current(home) == bytes([10, 11]), f"undo 2: {code} {current(home)!r}")
    check(sum(1 for b in backups(home, "import") if (b / "restored").exists()) == 2, "undo 2 marked the other copy")
    # nothing is left to give back (the undo's own copies are never offered)
    code, out = run(exe, ["--undo-import"], home)
    check(code == 1 and protocol(out)[-1].startswith("@@error "), f"undo 3: {code} {out!r}")
    check(current(home) == bytes([10, 11]), "undo 3 changed the save")

    print("cli_test:", "all passed" if not failures else f"{failures} FAILED")
    return failures


if __name__ == "__main__":
    sys.exit(main())
