"""The translation's memory (recompile.py, recomp/analysis.py): no game data, no compiler needed.

A function's decoded instructions are let go once it is analysed (it keeps their addresses), and they are decoded
again, with their C, only when its C is written. What the analysis changes in a decoded instruction (a branch to a
bad target or a table with no bound made a trap, `ldr pc` through an `adr` base made a table) is kept by the
instruction's address, mode and vector length, so every function that has the instruction gets it, before or after,
as when every function shared one decoded instruction. A synthetic program has each of those cases; its C is the C
the translator wrote when it kept every decoded instruction.
"""
from __future__ import annotations

import gc
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import recompile  # noqa: E402
from recomp.analysis import Analyzer, Image  # noqa: E402
from recomp.arm import ArmTranslator  # noqa: E402
from recomp.insn import Insn  # noqa: E402

BASE = 0x00100000
TEXT = 0x800
DATA = BASE + 0x800         # a data segment with two code pointers
X = BASE + 0x040            # a table jump two functions reach: f resolves it, g cannot
TUNABLE = BASE + 0x390      # `mov r0, #0x55`, which t1 and t2 share
VADD = 0xEE344A08           # vadd.f32 s8, s8, s16


def b(op: int, at: int, target: int) -> int:
    return op << 24 | ((target - at - 8) >> 2) & 0xFFFFFF


def program() -> tuple[bytes, dict[int, str]]:
    words = {
        # g (analysed after f: the analysis takes the highest entry first): `b x` with no compare before it
        0x000: b(0xEA, BASE, X),
        0x03C: 0xE1A00000,                              # mov r0, r0 (the word before x writes the index)
        0x040: 0xE79FF100,                              # x: ldr pc, [pc, r0, lsl #2]
        0x048: BASE + 0x060, 0x04C: BASE + 0x068,       # x's table
        0x060: 0xE3A00001, 0x064: 0xE12FFF1E,           # mov r0, #1; bx lr
        0x068: 0xE3A00002, 0x06C: 0xE12FFF1E,           # mov r0, #2; bx lr
        # f: cmp r0, #1; bxhi lr; b x
        0x100: 0xE3500001, 0x104: 0x812FFF1E, 0x108: b(0xEA, BASE + 0x108, X),
        # h: cmp r1, #1; bxhi lr; adr r2, table; ldr pc, [r2, r1, lsl #2]
        0x200: 0xE3510001, 0x204: 0x812FFF1E, 0x208: 0xE28F2010, 0x20C: 0xE792F101,
        0x220: BASE + 0x240, 0x224: BASE + 0x248,
        0x240: 0xE3A00003, 0x244: 0xE12FFF1E, 0x248: 0xE3A00004, 0x24C: 0xE12FFF1E,
        # k: cmp r0, #0; beq (past the code); bx lr
        0x300: 0xE3500000, 0x304: b(0x0A, BASE + 0x304, BASE + 0x100000), 0x308: 0xE12FFF1E,
        # t1: cmp r0, #0; beq 0x390; bx lr; 0x390: mov r0, #0x55; bx lr. t2: b 0x390
        0x380: 0xE3500000, 0x384: b(0x0A, BASE + 0x384, TUNABLE), 0x388: 0xE12FFF1E,
        0x390: 0xE3A00055, 0x394: 0xE12FFF1E,
        0x3A0: b(0xEA, BASE + 0x3A0, TUNABLE),
        # p: no entry, only a pointer in the data: mov r0, #7; bx lr
        0x400: 0xE3A00007, 0x404: 0xE12FFF1E,
        # v: short-vector VFP: mov r0, #0x10000; vmsr fpscr, r0; vadd; mov r0, #0; vmsr fpscr, r0; bx lr
        0x480: 0xE3A00801, 0x484: 0xEEE10A10, 0x488: VADD, 0x48C: 0xE3A00000, 0x490: 0xEEE10A10, 0x494: 0xE12FFF1E,
        # the data: p, and an address t1 falls into (a number, not code)
        0x800: BASE + 0x400, 0x804: BASE + 0x384,
    }
    code = bytearray(0x1000)
    for off, w in words.items():
        struct.pack_into("<I", code, off, w)
    entries = {BASE: "arm", BASE + 0x100: "arm", BASE + 0x200: "arm", BASE + 0x300: "arm", BASE + 0x380: "arm",
               BASE + 0x3A0: "arm", BASE + 0x480: "arm"}
    return bytes(code), entries


def translate(out, data: bool, keep_functions: bool = True):
    code, entries = program()
    res = recompile.recompile(Image(code, BASE, TEXT), entries, str(out), log=lambda *a: None,
                              data_segments=[(DATA, 8)] if data else None,
                              tunables={TUNABLE: (0x55, "test_value")}, keep_functions=keep_functions)
    c = {}
    for p in (out / "src").iterdir():
        c[p.name] = p.read_text()
    return res, c


def function_c(files: dict[str, str], addr: int) -> str:
    """One function's C (from its RC_FLUSH definition to the next)."""
    text = files[f"f{BASE:08x}.c"]
    start = text.index(f"void f_{addr:08x}(RCtx *ctx) {{")
    start = text.rindex("#define RC_FLUSH()", 0, start)
    end = text.find("#define RC_FLUSH()", start + 1)
    return text[start:end if end != -1 else len(text)]


def test_a_trap_a_later_function_makes_is_in_the_c_of_an_earlier_one(tmp_path):
    # the break: f, analysed first, resolved x's table; g then made x a trap, which f's C must have too
    res, c = translate(tmp_path, data=False)
    f = function_c(c, BASE + 0x100)
    assert f"/* {X:08x} e79ff100 */ {{ RC_FLUSH(); rc_trap(ctx, 0x{X:08x}u, 4); return; }}" in f
    assert f"L_{BASE + 0x060:08x}:;" in f            # (its cases, which it reached before x became a trap)
    assert f"rc_trap(ctx, 0x{X:08x}u, 4)" in function_c(c, BASE)
    assert f"f_{BASE:08x}: unresolved jump table at {X:#x}" in res["problems"]


def test_the_second_analysis_reads_the_traps_of_the_first(tmp_path):
    # the break: the second analysis (after the data pointers) not seeing what the first made a trap
    res, c = translate(tmp_path, data=True)
    f = function_c(c, BASE + 0x100)
    assert f"rc_trap(ctx, 0x{X:08x}u, 4)" in f
    assert f"L_{BASE + 0x060:08x}" not in f        # (x a trap from its first instruction: no cases)
    assert res["report"]["from_data_pointers"] == 1
    assert BASE + 0x400 in res["funcs"] and BASE + 0x384 not in res["funcs"]


def test_ldr_pc_through_an_adr_base_is_written_as_a_table(tmp_path):
    _, c = translate(tmp_path, data=True)
    h = function_c(c, BASE + 0x200)
    assert (f"switch (R(1)) {{ case 0u: goto L_{BASE + 0x240:08x}; case 1u: goto L_{BASE + 0x248:08x}; "
            f"default: RC_FLUSH(); rc_trap(ctx, 0x{BASE + 0x20C:08x}u, RC_TRAP_BAD_JUMP); return; }}") in h
    assert "u32 base = R(2);" not in h            # (the computed jump's C it had before)


def test_a_branch_to_a_bad_target_is_a_trap(tmp_path):
    for data in (False, True):
        res, c = translate(tmp_path / str(data), data)
        assert f"rc_trap(ctx, 0x{BASE + 0x304:08x}u, 4)" in function_c(c, BASE + 0x300)


def test_every_function_with_a_trap_the_analysis_made_names_it(tmp_path):
    # the break (Heavenfall's docs/bugs.md B243): the second analysis met the traps the first made and named none, and a
    # function analysed before another made a trap in its code did not name it either; the report said 0 problems
    for data in (False, True):
        res, _ = translate(tmp_path / str(data), data)
        problems = res["problems"]
        assert f"f_{BASE + 0x300:08x}: branch to bad target {BASE + 0x100000:#x} at {BASE + 0x304:#x}" in problems
        for entry in (BASE, BASE + 0x100):
            assert f"f_{entry:08x}: unresolved jump table at {X:#x}" in problems
        assert len(problems) == len(set(problems)) and res["report"]["problems"] == len(problems)


def test_a_tunable_two_functions_share_reads_its_value_in_both(tmp_path):
    res, c = translate(tmp_path, data=True)
    for entry in (BASE + 0x380, BASE + 0x3A0):
        text = function_c(c, entry)
        assert "u32 b = rc_tunables[0];" in text and "0x00000055u" not in text
    assert res["report"]["tunables"] == 1
    assert f"const u32 rc_tunable_addrs[] = {{0x{TUNABLE:08x}u}};" in c["table.c"]


def test_short_vector_code_is_written_for_its_vector_length(tmp_path):
    res, c = translate(tmp_path, data=True)
    vector = ArmTranslator(lambda a: None).decode(BASE + 0x488, VADD, 0x10000).body
    assert len(vector) == 2                       # (s8 and s9: the length the vmsr before it set)
    assert " ".join(vector) in function_c(c, BASE + 0x480)
    assert res["funcs"][BASE + 0x480].vector_insns == 3


def test_the_same_c_whether_the_functions_are_kept_or_let_go(tmp_path):
    _, kept = translate(tmp_path / "kept", data=True)
    _, gone = translate(tmp_path / "gone", data=True, keep_functions=False)
    assert kept == gone


def live_insns() -> int:
    gc.collect()
    return sum(1 for o in gc.get_objects() if isinstance(o, Insn))


def test_an_analysed_function_keeps_its_addresses_and_no_decoded_instructions():
    # the break: every decoded instruction (with its C) held until the whole program is analysed (1.5 GB for a game)
    code, entries = program()
    before = live_insns()
    an = Analyzer(Image(code, BASE, TEXT))
    funcs = an.analyze_all(entries)
    an.clear_cache()
    assert all(not f.insns for f in funcs.values())
    assert list(funcs[BASE + 0x100].addrs) == [BASE + a for a in (0x040, 0x060, 0x064, 0x068, 0x06C, 0x100, 0x104, 0x108)]
    assert live_insns() == before
    # decoded again, with their C and what the analysis changed, when the function's C is written
    f = an.instructions(funcs[BASE + 0x100])
    assert sorted(f) == list(funcs[BASE + 0x100].addrs)
    assert f[X].kind == "trap" and f[BASE + 0x060].body == ["u32 b = 0x00000001u;", "u32 r = b;", "R(0) = r;"]
