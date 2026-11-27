"""The objects' key of an app release (build_game.objects_key): what the objects' cache keys every unit by apart from its
C, computed without building so a release can publish it (heavenfall/tools/make_build_json.py) and the phone can say,
before an update downloads, whether the objects it keeps would still serve. No game data; the compiler is a small
Python program.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import stat
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import build_game  # noqa: E402
import build_tuning  # noqa: E402
from recomp import build as rbuild  # noqa: E402
from recomp import objcache, units  # noqa: E402
from recomp.emit import LOCALS_PREAMBLE  # noqa: E402

FAKE_CC = r'''
import json, os, sys
args = sys.argv[1:]
if args == ["--version"]:
    print("fake cc 1.0")
    sys.exit(0)
out = args[args.index("-o") + 1]
if "-shared" in args:
    open(out, "w").write("library")
    sys.exit(0)
with open(os.environ["FAKE_CC_LOG"], "a") as f:
    f.write(json.dumps(args) + "\n")
open(out, "w").write("object")
'''


def test_the_key_is_16_hex_digits_and_stable():
    # the break: a key the app's JSON rules refuse, or one that changes between two calls on the same tools
    key = build_game.objects_key()
    assert re.fullmatch(r"[0-9a-f]{16}", key)
    assert key == build_game.objects_key()


def test_what_the_cache_keys_by_changes_the_key(monkeypatch, tmp_path):
    # the break: a release that compiles with other flags, another compiler or other headers announced as keeping the
    # player's objects (the update would say "part" and build everything from zero)
    base = build_game.objects_key()
    assert build_game.objects_key("O2") != base
    assert build_game.objects_key(native=False) != base
    monkeypatch.setattr(rbuild, "BASE_FLAGS", [*rbuild.BASE_FLAGS, "-DNEW_FLAG"])
    assert build_game.objects_key() != base
    monkeypatch.undo()
    monkeypatch.setattr(build_game, "ZIG_VERSION", "0.14.0")
    assert build_game.objects_key() != base
    monkeypatch.undo()
    runtime = tmp_path / "runtime"
    shutil.copytree(rbuild.RUNTIME, runtime)
    monkeypatch.setattr(rbuild, "BASE_FLAGS", [f.replace(rbuild.RUNTIME, str(runtime)) for f in rbuild.BASE_FLAGS])
    monkeypatch.setattr(rbuild, "ANDROID_INCLUDE", os.path.join(str(runtime), "android"))
    monkeypatch.setattr(rbuild, "RUNTIME", str(runtime))
    assert build_game.objects_key() == base, "the folder's own path is not part of the key"
    with open(runtime / "recomp.h", "ab") as f:
        f.write(b"\n/* a changed header */\n")
    assert build_game.objects_key() != base


def test_the_flags_are_the_ones_a_real_android_build_compiles_with(tmp_path, monkeypatch):
    # the break: a flag added to the build (recomp/build.py) and not to android_object_flags: every release would keep
    # announcing the old key while the objects the phone keeps no longer match
    fake = tmp_path / "fake_cc.py"
    fake.write_text(FAKE_CC)
    if sys.platform == "win32":
        cc = tmp_path / "zigcc.cmd"
        cc.write_text(f'@echo off\r\n"{sys.executable}" "{fake}" %*\r\nexit /b %errorlevel%\r\n')
    else:
        cc = tmp_path / "zigcc"
        cc.write_text(f'#!/bin/sh\nexec "{sys.executable}" "{fake}" "$@"\n')
        cc.chmod(cc.stat().st_mode | stat.S_IXUSR)
    log = tmp_path / "compiled.jsonl"
    log.write_text("")
    monkeypatch.setenv("FAKE_CC_LOG", str(log))
    out = tmp_path / "recomp"
    (out / "src").mkdir(parents=True)
    functions = [f"#define RC_FLUSH() rc_flush(ctx)\nvoid f_{a:08x}(RCtx *ctx) {{\n}}" for a in (0x100000, 0x100400)]
    (out / "src" / "f00100000.c").write_text(units.text(functions, LOCALS_PREAMBLE), encoding="latin-1")
    try:   # (the fake's output is no library: the check at the end refuses it, after every compile was made)
        rbuild.build(str(out), 1, "O1", rbuild.native_defines(True, False), "lib.so", [], cc=str(cc),
                     extra_flags=["-fvisibility=hidden"], android=True, tuning=build_tuning.load(),
                     cache_dir=str(tmp_path / "cache"))
    except SystemExit:
        pass
    lines = [json.loads(line) for line in log.read_text().splitlines()]
    assert lines, "nothing was compiled"
    args = lines[0]
    flags = args[:args.index("-o") - 1]   # (the flags, then the source, then -o)
    src_dir = str(out / "src")
    seen = [f.replace(src_dir, "<src>").replace(rbuild.RUNTIME, "<runtime>").replace("\\", "/") for f in flags]
    assert seen == build_game.android_object_flags()


def test_the_key_is_what_objcache_keys_a_unit_by_apart_from_its_c(tmp_path):
    # the break: the key and the cache's own key drifting apart (a field added to objcache.key and not here)
    with open(objcache.__file__, encoding="utf-8") as f:
        source = f.read()
    start = source.index("def key(")
    fields = re.findall(r'h\.update\(b"(\w+)\\0"', source[start:source.index("def _place")])
    assert fields == ["name", "include", "flags", "compiler", "headers"]
