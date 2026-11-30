"""A compile by the app's launcher of Zig (libzigcc.so, app_native/builder/toolrun.c) run as two processes one after
the other instead of three nested ones, with the same object, byte for byte.

`zig cc -c unit.c -o unit.o` (Zig 0.13, "clang passthrough mode") is a driver that runs two children: `zig clang`,
which compiles into Zig's cache, then `zig ld.lld -r`, which rewrites the cached object into unit.o (Zig's
Compilation.zig updateCObject, link/Elf.zig linkWithLLD). When a child ends by a signal, the driver calls abort()
and says nothing (Compilation.zig: `else => std.process.abort()`; link.zig spawnLld the same): the system's SIGKILL,
or a crash of ld.lld (which has no signal handler), reach the build as a SIGABRT with an empty stderr, the real
signal lost. With a dep-file flag and one C file to one object, Zig instead execs clang in its own place (Linux and
Android: `can_execv`). So a compile here is:

1. `cc -MD -MF unit.o.d FLAGS unit.c -o unit.o.clang`: one process, which becomes clang;
2. `cc ld.lld -r ... -o unit.o unit.o.clang` with BUILDER_ZIG_INNER=1 (toolrun.c hands such a run's arguments to Zig
   as they are): the `-r` link Zig 0.13 itself runs for one object, with its arguments (`RELOCATABLE`);

each one measured by the build itself (recomp/jobs.py), so a stop shows its own signal (SIGKILL is the low-memory
killer's: jobs.memory_kill) and a compile has one compiler process alive at a time instead of two or three. The
command the build makes and the objects' cache key stay `zig cc`'s (recomp/build.py, recomp/objcache.py): the objects
are the same bytes. Only for the app's launcher (BUILDER_ZIG in the environment, as objcache.compiler_id knows it), a
system with exec, a compile of one C file for aarch64-linux-android; anything else runs as before.

The library's link goes the same way (library_link): Zig's own ld.lld with its driver's arguments and a fixed
thread count (B168, ONE_THREAD's note), the library the same bytes.
"""
from __future__ import annotations

import os
import subprocess
from dataclasses import dataclass, field

# Zig 0.13's ld.lld run for a `-c` object of the target aarch64-linux-android (link/Elf.zig linkWithLLD, as `zig cc -v`
# prints it): `-r` and its fixed arguments, the output, the input, then RELOCATABLE_TAIL
RELOCATABLE = ("-r", "--error-limit=0", "-O3", "--image-base=16777216", "--eh-frame-hdr", "-znow", "-m", "aarch64linux",
               "-static")
RELOCATABLE_TAIL = ("--allow-shlib-undefined",)
TARGET = ("-target", "aarch64-linux-android")   # (recomp/build.py android_target_flags for Zig)
# what makes Zig drop its own dep file (clang_options_data.zig `.dep_file` / `.dep_file_to_stdout`), and the outputs
# that are not an object
DEP_FLAGS = frozenset({"-M", "-MM", "-MD", "-MMD", "-MF", "-MG", "-MP", "-MV", "-MT", "-MQ"})
OTHER_OUTPUTS = frozenset({"-S", "-E", "-emit-llvm", "-###"})
INNER_ENV = "BUILDER_ZIG_INNER"
# ld.lld (Zig 0.13's) without a thread count dies when the CPUs it may use grow in its first tenths of a second: on
# the test phone, a mask widened from 4 CPUs to 8 at 0.05-0.2 s killed it 9 times in 19 (SIGSEGV run alone, Zig's
# SIGABRT through the driver; Heavenfall's docs/bugs.md B168), and never with --threads. Android does widen it: it
# moves an app's processes between cpusets as the app comes and goes (top-app 0-7, foreground 0-2,4-7, background
# 0-2). [i] ld.lld counts the CPUs twice, for its per-thread arrays and for its pool of threads; a count given is
# read once. The output is the same bytes (checked on the phone).
ONE_THREAD = ("--threads=1",)   # (a compile's `-r` link: one object, beside the other compiles)
NO_EXEC = "unable to execv clang"   # (Compilation.zig, when the exec in place fails: then `zig cc` as before)


@dataclass
class Plan:
    steps: list[tuple[list[str], dict]]
    temps: list[str] = field(default_factory=list)
    whole: tuple[list[str], dict] | None = None   # the command as it was, run if Zig can't exec clang

    def clean(self) -> None:
        for path in self.temps:
            try:
                os.remove(path)
            except OSError:
                pass


def plan(cmd: list[str], env: dict | None, environ=None, can_exec: bool | None = None) -> Plan | None:
    """The two steps for `cmd` (`[cc, *flags, src, "-o", obj]`, recomp/build.py's compile) run with `env` (None: this
    process's environment), or None when it is to run as it is."""
    base = dict(os.environ if environ is None else environ) if env is None else dict(env)
    if can_exec is None:
        can_exec = os.name == "posix"
    if not can_exec or not base.get("BUILDER_ZIG") or base.get(INNER_ENV):
        return None
    args = cmd[1:]
    if "-c" not in args or args.count("-o") != 1 or any(a in DEP_FLAGS or a in OTHER_OUTPUTS for a in args):
        return None
    if not any(args[i:i + 2] == list(TARGET) for i in range(len(args) - 1)):
        return None
    at = args.index("-o")
    if at + 1 >= len(args):
        return None
    obj = args[at + 1]
    if sum(a.endswith(".c") for a in args) != 1:
        return None
    clang_obj, dep = obj + ".clang", obj + ".d"
    compile_argv = [cmd[0], "-MD", "-MF", dep, *args[:at], "-o", clang_obj, *args[at + 2:]]
    link_argv = [cmd[0], "ld.lld", *RELOCATABLE, "-o", obj, clang_obj, *RELOCATABLE_TAIL, *ONE_THREAD]
    return Plan([(compile_argv, base), (link_argv, dict(base, **{INNER_ENV: "1"}))], [clang_obj, dep], (cmd, base))


def link_threads(cpus: int | None) -> int:
    """The library link's thread count from the machine's CPUs (os.cpu_count: all of them, whatever the cpuset): at
    most 16, as ld.lld caps its own default."""
    return max(1, min(16, cpus or 1))


def library_link(cmd: list[str], env: dict | None = None, environ=None, can_exec: bool | None = None,
                 sample: str | None = None, scratch: str | None = None, run=None,
                 threads: int | None = None) -> tuple[list[str], dict] | None:
    """The library's link `cmd` (`[cc, *flags, "@objects.rsp", "-o", lib]`, recomp/build.py) as Zig's own ld.lld with
    its threads fixed (ONE_THREAD's note), with the environment to run it in; None when it is to run through Zig's
    driver as it is. Zig's ld.lld arguments are its driver's own, as `-v` prints them, from a dry run of the same link
    with one object of the list (`sample`) into `scratch` (it builds Zig's libc.a and compiler_rt first, as the link
    would); the build's list and output then take their places. Only for the app's launcher, as plan()."""
    base = dict(os.environ if environ is None else environ) if env is None else dict(env)
    if can_exec is None:
        can_exec = os.name == "posix"
    if not can_exec or not base.get("BUILDER_ZIG") or base.get(INNER_ENV) or not sample or not scratch:
        return None
    args = cmd[1:]
    lists = [a for a in args if a.startswith("@")]
    if "-shared" not in args or args.count("-o") != 1 or len(lists) != 1 or args.index("-o") + 1 >= len(args):
        return None
    at = args.index("-o")
    dry = [cmd[0], *[sample if a == lists[0] else a for a in args[:at]], "-o", scratch, *args[at + 2:], "-v"]
    if any(" " in a for a in [*dry, *args]):
        return None   # (the -v line is read word by word)
    run = run or (lambda argv, e: subprocess.run(argv, env=e, capture_output=True, text=True))
    for _ in range(2):   # (a dry run cut short by the same fault is tried once more)
        r = run(dry, base)
        if r.returncode == 0:
            break
    else:
        return None
    line = next((ln for ln in r.stderr.splitlines() if ln.split(" ", 1)[0].endswith("ld.lld")), None)
    words = line.split(" ") if line else []
    if words.count(sample) != 1 or words.count(scratch) != 1 or words[words.index(scratch) - 1] != "-o":
        return None
    words[words.index(scratch)] = args[at + 1]
    words[words.index(sample)] = lists[0]
    return ([cmd[0], "ld.lld", *words[1:], f"--threads={threads or link_threads(os.cpu_count())}"],
            dict(base, **{INNER_ENV: "1"}))


def run(p: Plan, run_one) -> tuple[int, float | None, str]:
    """The plan's steps in turn through `run_one(argv, env)` -> (return code, peak MB, stderr); the first that fails
    ends it with its own code and words (a signal as itself), the temporary files gone either way. The peak is the
    larger of the steps'. If Zig could not exec clang in its place, the command as it was runs instead."""
    peak: float | None = None
    said = []
    try:
        for i, (argv, env) in enumerate(p.steps):
            rc, mb, err = run_one(argv, env)
            if i == 0 and rc != 0 and NO_EXEC in err and p.whole is not None:
                return run_one(*p.whole)
            if mb is not None:
                peak = mb if peak is None else max(peak, mb)
            if rc != 0:
                return rc, peak, err
            said.append(err)
        return 0, peak, "".join(said)
    finally:
        p.clean()
