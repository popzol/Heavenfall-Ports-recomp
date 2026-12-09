"""The PC build's objects' cache (tools/pc_build.py): the compiled objects stay between builds (--clean deletes the work
folder, not the cache), a later build compiles only the units whose C or compiler changed, and the compiler is known by
Zig's version and the options zigcc.exe puts in front, never by zigcc.exe's own bytes (no game data; the compiler is a
small Python program, the translation a fake that writes a few units of C).
"""
from __future__ import annotations

import os
import re
import stat
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tools", "android"))

import build_game  # noqa: E402
import build_tuning  # noqa: E402
import pc_build  # noqa: E402
import phone_build as pb  # noqa: E402
from recomp import build as rbuild  # noqa: E402
from recomp import emit, units  # noqa: E402

FAKE_CC = r'''
import os, sys
args = sys.argv[1:]
if args == ["--version"]:
    print("fake cc 1.0")
    sys.exit(0)
out = args[args.index("-o") + 1]
if "-shared" in args:          # the link: the objects' contents, in order
    rsp = next(a for a in args if a.startswith("@"))[1:]
    names = [line.strip().strip('"') for line in open(rsp) if line.strip()]
    open(out, "w").write("".join(open(n).read() + "\n" for n in names))
    sys.exit(0)
src = args[args.index("-o") - 1]
open(os.path.join(os.environ["FAKE_CC_LOG"], os.path.basename(src)), "w").close()   # (a file each: no appends race)
open(out, "w").write(f"object of {os.path.basename(src)} {len(open(src, encoding='latin-1').read())}")
'''


def program(tmp_path, name: str, python_code: str, comment: str = "") -> str:
    """A program that runs `python_code` (a launcher of its own, like zigcc.exe: `comment` changes its bytes only)."""
    code = tmp_path / f"{name}.py"
    code.write_text(python_code)
    if sys.platform == "win32":
        path = tmp_path / f"{name}.cmd"
        path.write_text(f'@echo off\r\nrem {comment}\r\n"{sys.executable}" "{code}" %*\r\nexit /b %errorlevel%\r\n')
    else:
        path = tmp_path / name
        path.write_text(f'#!/bin/sh\n# {comment}\nexec "{sys.executable}" "{code}" "$@"\n')
        path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return str(path)


def unit_c(entries: list[int], mark: str = "") -> str:
    functions = [f"#define RC_FLUSH() rc_flush(ctx)\nvoid f_{a:08x}(RCtx *ctx) {{\n    /* {mark} */\n}}"
                 for a in entries]
    return units.text(functions, emit.LOCALS_PREAMBLE)


class PcBuild:
    """pc_build.main with a fake translation (build_game.main writes three units of C and compiles them with the real
    recomp/build.py and the fake compiler), a fake Zig that says its version, and the program's builder folders."""

    def __init__(self, tmp_path, monkeypatch):
        self.tmp = tmp_path
        self.monkeypatch = monkeypatch
        self.builder = tmp_path / "builder"
        self.builder.mkdir()
        self.work = self.builder / "work"
        self.cache = self.builder / "object-cache"
        self.dest = tmp_path / "game"
        self.dest.mkdir()
        self.update = tmp_path / "update.cia"
        self.update.write_bytes(b"an update")
        self.log = tmp_path / "compiled"
        self.log.mkdir()
        self.mark = {"f00110000": ""}
        self.cc_comment = "build 1"
        monkeypatch.setenv("FAKE_CC_LOG", str(self.log))
        monkeypatch.setattr(sys, "stdout", sys.stdout)   # (pc_build.main puts the real ones back: so do we)
        monkeypatch.setattr(sys, "stderr", sys.stderr)
        monkeypatch.setattr(pb, "tools_digest", lambda: "tools")
        monkeypatch.setattr(pb, "translation_progress", lambda tap: None)
        monkeypatch.setattr(build_game, "main", self.translate_and_compile)
        self.zig = program(tmp_path, "zig", 'print("0.13.0")')
        self.set_zig("0.13.0")
        self.cc = program(tmp_path, "zigcc", FAKE_CC, self.cc_comment)

    def set_zig(self, version: str) -> None:
        self.zig = program(self.tmp, "zig", f'print("{version}")')
        self.monkeypatch.setenv("MH4U_ZIG", self.zig)
        self.monkeypatch.delenv("MH4U_CLANG", raising=False)

    def new_zigcc(self, comment: str) -> None:
        """zigcc.exe of another build of the program: the same behaviour, other bytes."""
        self.cc = program(self.tmp, "zigcc", FAKE_CC, comment)

    def translate_and_compile(self, cmd: list[str]) -> int:
        out = cmd[cmd.index("--out") + 1]
        recomp = os.path.join(out, "recomp")
        src = os.path.join(recomp, "src")
        os.makedirs(src, exist_ok=True)
        files = {"funcs.h": "/* funcs */", "table.c": "/* table */", "f00100000.c": unit_c([0x100000, 0x100400]),
                 "f00110000.c": unit_c([0x110000], self.mark["f00110000"]), "f00120000.c": unit_c([0x120000])}
        for name, text in files.items():
            with open(os.path.join(src, name), "w", encoding="latin-1") as f:
                f.write(text)
        print("compiling with the fake compiler")   # (build_game.py's line that says the compile has begun)
        lib = rbuild.build(recomp, 2, "O1", [], os.path.join("pc", pc_build.LIBRARY), [], cc=cmd[cmd.index("--cc") + 1],
                           tuning=build_tuning.load(None, "pc"), cache_dir=cmd[cmd.index("--object-cache") + 1])
        with open(build_game.id_path(lib), "w", encoding="ascii") as f:
            f.write(build_game.code_library_id(True, False, pc=True) + "\n")
        return 0

    def build(self, *extra: str) -> list[str]:
        """One run of the builder with --clean; returns what the compiler compiled."""
        for name in self.log.iterdir():
            name.unlink()
        code = pc_build.main(["--update", str(self.update), "--work", str(self.work), "--dest", str(self.dest), "--cc",
                              self.cc, "--jobs", "2", "--clean", *extra])
        assert code == 0
        return sorted(p.name for p in self.log.iterdir())

    def library(self) -> str:
        return (self.dest / pc_build.LIBRARY).read_text()

    def cached(self) -> list:
        return sorted((self.cache / "objects").rglob("*.o"))


ALL = ["f00100000.c", "f00110000.c", "f00120000.c", "table.c"]


def test_clean_deletes_the_work_folder_and_keeps_the_objects_for_the_next_build(tmp_path, monkeypatch):
    # the break: --clean taking the compiled objects with it, so every build compiled all 1759 units again
    b = PcBuild(tmp_path, monkeypatch)
    assert b.build() == ALL
    assert not b.work.exists() and len(b.cached()) == len(ALL)
    first = b.library()
    # nothing changed: the work folder was deleted, so it translates again, but compiles nothing
    assert b.build() == [] and b.library() == first
    # a new build of the program (zigcc.exe with other bytes, as every build of the program makes): still nothing
    b.new_zigcc("build 2")
    assert b.build() == [] and b.library() == first


def test_only_the_units_whose_c_changed_are_compiled(tmp_path, monkeypatch):
    # the break: a new version of the mod (another HUD size, Single Screen) compiling the whole game's code again
    b = PcBuild(tmp_path, monkeypatch)
    b.build()
    first = b.library()
    b.mark["f00110000"] = "another HUD size"
    assert b.build() == ["f00110000.c"]
    assert b.library() != first                          # (the library has the changed unit's new object)
    assert b.build() == []


def test_another_zig_compiles_everything_and_the_same_zig_reinstalled_nothing(tmp_path, monkeypatch):
    # the break: objects of one Zig linked into a library made with another, or the tools deleted and downloaded again
    # (the same Zig, new files and dates) losing the cache
    b = PcBuild(tmp_path, monkeypatch)
    b.build()
    b.set_zig("0.13.0")                                 # (the tools downloaded again)
    assert b.build() == []
    b.set_zig("0.14.0")
    assert b.build() == ALL


def test_a_damaged_object_in_the_cache_is_not_linked(tmp_path, monkeypatch):
    # the break: a cache entry cut short or changed on the disk (a full disk, a crash) giving a wrong library
    b = PcBuild(tmp_path, monkeypatch)
    b.build()
    damaged = b.cached()[0]
    damaged.unlink()
    damaged.write_text("damaged")
    (b.cached()[1].with_suffix(".sum")).unlink()        # (one cut short before its sum was written)
    assert len(b.build()) == 2
    assert "damaged" not in b.library()
    assert b.build() == []


def test_without_zig_the_cache_goes_by_zigcc_itself(tmp_path, monkeypatch):
    # the break: a compiler that can't say what it is trusted as the same one as before (wrong objects), instead of
    # compiling again
    b = PcBuild(tmp_path, monkeypatch)
    monkeypatch.delenv("MH4U_ZIG")
    assert pc_build.compiler_identity() is None
    b.build()
    assert b.build() == []
    b.new_zigcc("build 2")
    assert b.build() == ALL


def test_the_cache_is_never_inside_the_folder_clean_deletes(tmp_path, monkeypatch):
    # the break: the cache put in the work folder and deleted with it on every build
    work = str(tmp_path / "work")
    assert pc_build.keep_cache(os.path.join(work, "cache"), work, True)
    assert pc_build.keep_cache(os.path.join(work, "cache"), work, False) is None
    assert pc_build.keep_cache(str(tmp_path / "object-cache"), work, True) is None
    b = PcBuild(tmp_path, monkeypatch)
    assert pc_build.main(["--update", str(b.update), "--work", str(b.work), "--dest", str(b.dest), "--cc", b.cc,
                          "--clean", "--cache", str(b.work / "cache")]) == 1
    assert not b.dest.joinpath(pc_build.LIBRARY).exists()


def test_the_cache_is_bounded_for_the_pc(tmp_path):
    # the break: the phone's 2 GB cache kept on a player's disk
    general, pc = build_tuning.load(), build_tuning.load(variant="pc")
    assert 0 < pc["cache"]["max_mb"] < general["cache"]["max_mb"]
    assert pc["cache"]["max_mb"] >= pc["space"]["cache_floor_mb"] * 2          # (room for a few builds' objects)
    assert {k: v for k, v in pc.items() if k not in ("cache", "variants")} == \
           {k: v for k, v in general.items() if k not in ("cache", "variants")}   # (what keys the objects is the same)


def test_the_options_in_front_are_the_ones_zigcc_c_puts_there():
    # the break: zigcc.exe given another option (another target, no -g0) with the cache still taking its objects for
    # the old ones
    path = os.path.join(os.path.dirname(ROOT), "app_native", "pc", "zigcc.c")
    if not os.path.isfile(path):
        pytest.skip("the program's source is not beside the tools")
    text = open(path, encoding="utf-8").read()

    def array(name: str) -> tuple:
        found = re.search(rf"{name}\[\] = \{{(.*?)\}};", text, re.S)
        assert found, f"{name} is not in zigcc.c"
        return tuple(re.findall(r'L"([^"]*)"', found.group(1)))

    assert array("front") == pc_build.ZIG_FRONT
    assert array("front_clang") == pc_build.CLANG_FRONT
