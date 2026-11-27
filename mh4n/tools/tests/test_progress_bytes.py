"""The compile stage's progress by bytes of C (android/phone_build.py, CompileProgress): the app's time left counts the
bytes compiled against the bytes to compile, not the units (a unit's C is from a few KiB to over 500 KiB)."""
from __future__ import annotations

import os
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tools", "android"))

import phone_build  # noqa: E402


def make(tmp_path, sizes: dict[str, int], with_object: set[str]):
    src, obj = tmp_path / "src", tmp_path / "obj"
    src.mkdir()
    obj.mkdir()
    for name, size in sizes.items():
        (src / f"{name}.c").write_bytes(b"x" * size)
    time.sleep(0.02)
    for name in with_object:
        (obj / f"{name}-abc123.o").write_bytes(b"o")
    return phone_build.CompileProgress(str(tmp_path))


def test_the_units_and_the_bytes_come_from_the_same_objects(tmp_path):
    # the break: the bytes counted from other files than the units (the bar and the time left disagreeing)
    progress = make(tmp_path, {"f_a": 500_000, "f_b": 10_000, "f_c": 1_000}, {"f_a", "f_c"})
    done, total, done_bytes, total_bytes = progress.counts()
    assert (done, total) == (2, 4)                      # (+1: the glue)
    assert (done_bytes, total_bytes) == (501_000, 511_000)


def test_a_line_is_emitted_for_the_bytes_beside_the_units(tmp_path):
    # the break: the new line missing (the app falls back to units), or in a form the older app's parser takes for
    # the units' line
    progress = make(tmp_path, {"f_a": 3000, "f_b": 1000}, {"f_a"})
    lines = progress.lines()
    assert lines == ["@@progress compile 1 3", "@@bytes compile 3000 4000"]
    assert progress.lines() == [], "nothing new, nothing said"
    (tmp_path / "obj" / "f_b-def.o").write_bytes(b"o")
    assert progress.lines() == ["@@progress compile 2 3", "@@bytes compile 4000 4000"]


def test_an_old_object_does_not_count(tmp_path):
    # the break: an object older than its C counted as the unit's (a unit changed since)
    progress = make(tmp_path, {"f_a": 3000}, set())
    (tmp_path / "obj" / "f_a-old.o").write_bytes(b"o")
    os.utime(tmp_path / "obj" / "f_a-old.o", (1, 1))
    assert progress.counts()[0] == 0
