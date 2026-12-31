"""Tests of the PC program's command-line modes (no window, no game): --version, --import-save, --undo-import, --mount's refusals.

Runs the built MH4UHeavenfallPC.exe against synthetic saves (a folder with a 512-byte system file and user files, in an
emulator's layout) with MH4U_HOME pointing at a scratch folder, so nothing of a player's is touched:

    python app_native/pc/tests/cli_test.py <MH4UHeavenfallPC.exe> [scratch folder]

What it checks: the version; an import into a folder with no save, and over a save (the one replaced kept in
save_backups/<date>-import first); a folder that doesn't exist, one with no save and a missing argument (exit codes 1 and
2, the last @@error line); the extra data (extdata) coming with the save; Undo the import giving the newest copy not given
back yet (two imports in the same second included), keeping the save it replaces as <date>-undo, which it never offers; the
protocol's lines (@@stage, @@progress, @@error); one program at a time (a lock file held by the test stands for the window,
a second mode, or the game playing: --import-save, --undo-import and --mount exit 3 and change nothing, in the language MH4UHF_LANG
gives); a European game folder is taken as the American one is; a game folder whose game and update are of two regions, Monster
Hunter 4G and a lone European game are refused by --mount with a clear line. Exit code: the number of checks that failed.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ZEROS = "0" * 32
EN = {"MH4UHF_LANG": "en"}  # (the program's own language is the system's: a test says which it reads)
failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAIL:", what)


def run(exe, args, home, timeout=60, extra_env=None):
    env = dict(os.environ, MH4U_HOME=str(home))
    env.pop("MH4U_SAVE_FOLDER", None)
    env.pop("MH4UHF_LANG", None)
    env.update(extra_env or {})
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


class Held:
    """The run lock held as the window holds it: <home>/heavenfall/.running opened with no sharing, deleted on close."""

    def __init__(self, home):
        import ctypes

        self.k = ctypes.windll.kernel32
        self.k.CreateFileW.restype = ctypes.c_void_p
        self.k.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p]
        self.k.CloseHandle.argtypes = [ctypes.c_void_p]
        folder = Path(home) / "heavenfall"
        folder.mkdir(parents=True, exist_ok=True)
        # GENERIC_WRITE, no sharing, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE
        self.handle = self.k.CreateFileW(str(folder / ".running"), 0x40000000, 0, None, 2, 0x80 | 0x04000000, None)
        if self.handle in (None, 0xFFFFFFFFFFFFFFFF, -1):
            raise RuntimeError("the lock could not be taken by the test")

    def release(self):
        if self.handle:
            self.k.CloseHandle(self.handle)
            self.handle = None


def ncch_file(path, program_id):
    """A 512-byte stand-in for a decrypted NCCH: the magic where it belongs and the title it says it is (what the program reads)."""
    data = bytearray(0x200)
    data[0x100:0x104] = b"NCCH"
    data[0x118:0x120] = program_id.to_bytes(8, "little")
    data[0x18F] = 0x04  # the flag of a copy with no encryption: the program refuses the others
    for title, name in ((0x0004000E00126300, "kUsaUpdateExefs"), (0x0004000E00126100, "kEurUpdateExefs")):
        if program_id == title:  # the 1.1 update is known by its ExeFS hash
            pick = (Path(__file__).resolve().parents[1] / "pc_folder_pick.h").read_text(encoding="utf-8")
            data[0x1C0:0x1E0] = bytes.fromhex(re.search(name + r' = "([0-9a-f]{64})"', pick)[1])
    Path(path).write_bytes(bytes(data))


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

    # one program at a time: the lock held (the window, another mode, the game playing): exit 3, the save untouched, the line in the
    # installer's language when it gives one (MH4UHF_LANG), else the program's own (the system's)
    before = current(home)
    src4 = make_source(scratch / "src4", 40)
    held = Held(home)
    try:
        for args in (["--import-save", str(src4)], ["--undo-import"]):
            code, out = run(exe, args, home, extra_env=EN)
            check(code == 3 and protocol(out) == ["@@error MH4U Heavenfall PC is open (or is making its mod): close it first, then try again."], f"{args[0]} while it runs: {code} {out!r}")
            code, out = run(exe, args, home, extra_env={"MH4UHF_LANG": "es"})
            check(code == 3 and "ciérralo primero" in out, f"{args[0]} while it runs, Spanish: {code} {out!r}")
        usa = scratch / "usa"  # (an American game and update, as far as the program reads them: --mount goes on to the lock)
        usa.mkdir()
        ncch_file(usa / "game.cxi", 0x0004000000126300)
        ncch_file(usa / "update.cxi", 0x0004000E00126300)
        code, out = run(exe, ["--mount", "--game-folder", str(usa)], home, extra_env=EN)
        check(code == 3 and "close it first" in out, f"--mount while it runs: {code} {out!r}")
        # the European game with its update is a game folder too: --mount takes it and goes on to the lock (the network is
        # never reached here)
        eur_ok = scratch / "eur_ok"
        eur_ok.mkdir()
        ncch_file(eur_ok / "game.cxi", 0x0004000000126100)
        ncch_file(eur_ok / "update.cxi", 0x0004000E00126100)
        code, out = run(exe, ["--mount", "--game-folder", str(eur_ok)], home, extra_env=EN)
        check(code == 3 and "close it first" in out, f"--mount of a European folder while it runs: {code} {out!r}")
        check(not (home / "heavenfall" / "installed.json").exists(), "--mount made something while the program ran")
        check(current(home) == before and len(backups(home, "import")) == 2 and len(backups(home, "undo")) == 2, "a mode that found the lock held changed the saves")
    finally:
        held.release()
    code, out = run(exe, ["--import-save", str(src4)], home)
    check(code == 0 and current(home) == bytes([40, 41]), f"import after the lock was freed: {code} {out!r}")
    check(not (home / "heavenfall" / ".running").exists(), "the lock file stayed after the program ended")

    # a game folder whose game and update are of two regions (no pair of one) is refused by --mount with a clear line, and so
    # is Monster Hunter 4G; nothing is made
    mixed = scratch / "mixed"
    mixed.mkdir()
    ncch_file(mixed / "game.cxi", 0x0004000000126300)
    ncch_file(mixed / "update.cxi", 0x0004000E00126100)
    code, out = run(exe, ["--mount", "--game-folder", str(mixed)], home, extra_env=EN)
    check(code == 1 and "of two regions" in out and "the game is the American one" in out, f"--mount of a mixed folder: {code} {out!r}")
    code, out = run(exe, ["--mount", "--game-folder", str(mixed)], home, extra_env={"MH4UHF_LANG": "es"})
    check(code == 1 and "son de dos regiones" in out, f"--mount of a mixed folder, Spanish: {code} {out!r}")
    mixed2 = scratch / "mixed2"
    mixed2.mkdir()
    ncch_file(mixed2 / "game.cxi", 0x0004000000126100)
    ncch_file(mixed2 / "update.cxi", 0x0004000E00126300)
    code, out = run(exe, ["--mount", "--game-folder", str(mixed2)], home, extra_env=EN)
    check(code == 1 and "the game is the European one" in out, f"--mount of the other mixed folder: {code} {out!r}")
    mh4g = scratch / "mh4g"
    mh4g.mkdir()
    ncch_file(mh4g / "game.cxi", 0x000400000011D700)
    ncch_file(mh4g / "update.cxi", 0x0004000E0011D700)
    code, out = run(exe, ["--mount", "--game-folder", str(mh4g)], home, extra_env=EN)
    check(code == 1 and "Monster Hunter 4G" in out, f"--mount of MH4G: {code} {out!r}")
    lone = scratch / "lone_eur"  # (the European game alone: its own update is named)
    lone.mkdir()
    ncch_file(lone / "game.cxi", 0x0004000000126100)
    code, out = run(exe, ["--mount", "--game-folder", str(lone)], home, extra_env=EN)
    check(code == 1 and "European game's 1.1.0 update" in out, f"--mount of a European game alone: {code} {out!r}")
    check(not (home / "heavenfall" / "installed.json").exists(), "a refused mount made something")

    # B508: the installer runs --mount and then --import-save, with no window start between: the import goes into the game
    # the mod was made for (installed.json's region), not the one an old or missing game/exheader.bin names
    for stale in (None, 0x0004000000126300):
        home2 = scratch / ("home_eur_" + ("fresh" if stale is None else "stale"))
        (home2 / "heavenfall").mkdir(parents=True)
        (home2 / "heavenfall" / "installed.json").write_text(json.dumps({
            "format": 2, "edition": "heavenfall_beta", "mod_version": "0.5.2", "set_name": "HeavenfallBeta-android-EUR.hfpatch",
            "set_sha256": "a" * 64, "xx": False, "code_sha256": "b" * 64, "mod_code_sha256": "c" * 64, "region": "eur"}))
        if stale is not None:  # (the American game's files a window start prepared before the port changed region)
            (home2 / "game").mkdir()
            (home2 / "game" / "exheader.bin").write_bytes(bytes(0x200) + stale.to_bytes(8, "little"))
        src = make_source(scratch / ("src_eur_" + home2.name), 50, with_ext=True)
        code, out = run(exe, ["--import-save", str(src)], home2)
        eur = data_dir(home2 / "user", "00126100")
        check(code == 0 and (eur / "user1").exists() and (eur / "user1").read_bytes()[:1] == bytes([51]),
              f"{home2.name}: the import is not in the European game's place: {code} {out!r}")
        check(not data_dir(home2 / "user", "00126300").exists(), f"{home2.name}: the import went into the American game's place")
        check((ext_dir(home2 / "user", "00126100") / "user" / "cardbox").exists(), f"{home2.name}: the extdata is not the European game's")

    # an import's copy made with the American game, undone once the port plays the European one: the save comes back in the
    # game played now, not in the other region's place
    home3 = scratch / "home_undo_eur"
    kept = home3 / "save_backups" / "2026-12-01_10-00-00-import" / "00126300"
    (kept / "data").mkdir(parents=True)
    (kept / "data" / "system").write_bytes(bytes([60]) * 512)
    (kept / "data" / "user1").write_bytes(bytes([61]) * 64)
    (kept / "extdata" / "user").mkdir(parents=True)
    (kept / "extdata" / "user" / "cardbox").write_bytes(bytes([62]) * 16)
    (home3 / "heavenfall").mkdir()
    shutil.copy(scratch / "home_eur_fresh" / "heavenfall" / "installed.json", home3 / "heavenfall" / "installed.json")
    code, out = run(exe, ["--undo-import"], home3)
    eur = data_dir(home3 / "user", "00126100")
    check(code == 0 and (eur / "user1").exists() and (eur / "user1").read_bytes()[:1] == bytes([61]),
          f"undo after a change of region: not in the European game's place: {code} {out!r}")
    check((ext_dir(home3 / "user", "00126100") / "user" / "cardbox").exists(), "undo after a change of region: no extdata")
    check(not data_dir(home3 / "user", "00126300").exists(), "undo after a change of region: in the American game's place")

    print("cli_test:", "all passed" if not failures else f"{failures} FAILED")
    return failures


if __name__ == "__main__":
    sys.exit(main())
