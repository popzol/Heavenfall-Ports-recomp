"""A compile by the phone's launcher of Zig runs as two processes in turn (recomp/zigsteps.py): Zig 0.13's `zig cc`
driver turned a child's SIGKILL (the low-memory killer's) or crash into its own SIGABRT with nothing said, so the
build could not tell a memory kill from a crash (B168, B182). The two steps must make `zig cc`'s object byte for byte,
or every player's cached objects would stop matching what a build makes."""
from __future__ import annotations

import os
import queue
import shutil
import signal
import stat
import subprocess
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import build_game  # noqa: E402
from recomp import build as rbuild  # noqa: E402
from recomp import jobs, zigsteps  # noqa: E402

PHONE = {"BUILDER_ZIG": "/data/user/0/app/files/builder/zig/zig", "ZIG_LIB_DIR": "/data/user/0/app/files/zig/lib"}


def a_compile(obj="u.o", src="u.c", launcher="libzigcc.so"):
    """recomp/build.py's compile command for the Android library: [cc, *flags, src, "-o", obj]."""
    return [launcher, "-O1", *rbuild.BASE_FLAGS, *rbuild.android_target_flags("zig"), "-fvisibility=hidden", src,
            "-o", obj]


def test_a_phone_compile_is_clang_with_a_dep_file_then_zigs_own_relocatable_link():
    cmd = a_compile()
    p = zigsteps.plan(cmd, dict(PHONE), can_exec=True)
    assert p is not None
    (first, env1), (second, env2) = p.steps
    # 1: the same command with a dep file (Zig then execs clang in its own place) and the object beside the real one
    assert first[:4] == ["libzigcc.so", "-MD", "-MF", "u.o.d"]
    assert first[4:] == [*cmd[1:-1], "u.o.clang"]
    assert zigsteps.INNER_ENV not in env1 and env1["BUILDER_ZIG"] == PHONE["BUILDER_ZIG"]
    # 2: Zig's own `ld.lld -r` into the object the build asked for, its arguments passed on as they are
    assert second == ["libzigcc.so", "ld.lld", *zigsteps.RELOCATABLE, "-o", "u.o", "u.o.clang",
                      *zigsteps.RELOCATABLE_TAIL, "--threads=1"]
    assert env2[zigsteps.INNER_ENV] == "1"
    assert sorted(p.temps) == ["u.o.clang", "u.o.d"]
    assert list(zigsteps.TARGET) == rbuild.android_target_flags("zig")


@pytest.mark.parametrize("why, cmd, env, can_exec", [
    ("not the phone's launcher", a_compile(), {}, True),
    ("a system without exec (Windows)", a_compile(), PHONE, False),
    ("already a run of Zig's own", a_compile(), dict(PHONE, BUILDER_ZIG_INNER="1"), True),
    ("the library's link", [c for c in a_compile() if c != "-c"], PHONE, True),
    ("a dep file asked for already", [*a_compile()[:-2], "-MD", "-o", "u.o"], PHONE, True),
    ("assembly out", [*a_compile()[:-2], "-S", "-o", "u.s"], PHONE, True),
    ("not the Android target", [c for c in a_compile() if c not in ("-target", "aarch64-linux-android")], PHONE,
     True),
    ("two C files", [*a_compile()[:-2], "v.c", "-o", "u.o"], PHONE, True),
])
def test_anything_else_runs_as_it_is(why, cmd, env, can_exec):
    assert zigsteps.plan(cmd, dict(env), can_exec=can_exec) is None, why


def test_without_an_environment_the_build_s_own_is_read():
    assert zigsteps.plan(a_compile(), None, environ=dict(PHONE), can_exec=True) is not None
    assert zigsteps.plan(a_compile(), None, environ={}, can_exec=True) is None


# The library's link (recomp/build.py) and what Zig 0.13's driver printed for it with -v on the test phone (B168): its
# ld.lld's arguments, the inputs as given, then Zig's own libc.a and compiler_rt from its cache
OBJ = "/w/game/recomp/obj"
LINK = ["libzigcc.so", *rbuild.android_target_flags("zig"), "-shared", "-nostdlib", "-Wl,-soname,libmh4u_code_native.so",
        "-Wl,-z,max-page-size=16384", "-Wl,--build-id=sha1", "-Wl,-z,noexecstack", "/w/stubs/libc.so",
        "/w/stubs/libm.so", "@/w/game/recomp/objects.rsp", "-o", "/w/game/recomp/android/libmh4u_code_native.so"]
ZIG_V = ("ld.lld --error-limit=0 --image-base=0 --eh-frame-hdr -znow -z max-page-size=16384 -m aarch64linux -shared "
         "-o {out} -soname libmh4u_code_native.so --no-undefined-version /w/stubs/libc.so /w/stubs/libm.so {obj} "
         "/w/zig-cache/o/6398/libc.a --as-needed /w/zig-cache/o/4ac9/libcompiler_rt.a --allow-shlib-undefined")


class _Dry:
    """Zig's driver for the link's dry run: what it was asked, and its -v line (or a failure)."""

    def __init__(self, rc=0, line=None):
        self.rc, self.line, self.asked = rc, line, []

    def __call__(self, argv, env):
        self.asked.append((argv, env))
        out = argv[argv.index("-o") + 1]
        line = (self.line or ZIG_V).format(out=out, obj=f"{OBJ}/f0-O1.o")
        return subprocess.CompletedProcess(argv, self.rc, "", f"{line}\n" if self.rc == 0 else "error: x\n")


def test_the_librarys_link_is_zigs_own_ld_lld_with_its_threads_fixed():
    # the break (B168): Zig's driver ran ld.lld with no thread count, and ld.lld dies when the CPUs it may use grow in
    # its first moments, which Android does as it moves the app between cpusets (8, 7 or 3 CPUs on the test phone)
    dry = _Dry()
    argv, env = zigsteps.library_link(LINK, dict(PHONE), can_exec=True, sample=f"{OBJ}/f0-O1.o", scratch="/w/dry.so",
                                      run=dry, threads=8)
    # one dry run: the link's own flags, one object for the list, its own output, -v
    (asked, asked_env), = dry.asked
    assert asked == [*LINK[:-3], f"{OBJ}/f0-O1.o", "-o", "/w/dry.so", "-v"] and zigsteps.INNER_ENV not in asked_env
    # Zig's ld.lld as the driver would run it (the same bytes: checked on the phone), the list and output the build's
    assert argv == ["libzigcc.so", "ld.lld", *ZIG_V.format(out=LINK[-1], obj=LINK[-3]).split(" ")[1:], "--threads=8"]
    assert env[zigsteps.INNER_ENV] == "1" and env["BUILDER_ZIG"] == PHONE["BUILDER_ZIG"]


@pytest.mark.parametrize("why, env, can_exec, dry, link", [
    ("not the phone's launcher", {}, True, _Dry(), LINK),
    ("a system without exec (Windows)", PHONE, False, _Dry(), LINK),
    ("the dry run failed twice", PHONE, True, _Dry(rc=1), LINK),
    ("no ld.lld line (Zig changed)", PHONE, True, _Dry(line="lld-link {out} {obj}"), LINK),
    ("the object not in the line", PHONE, True, _Dry(line="ld.lld -o {out} /w/other.o"), LINK),
    ("a space in a path (the line is read word by word)", PHONE, True, _Dry(),
     [*LINK[:-1], "/w/my game/libmh4u_code_native.so"]),
    ("no response file", PHONE, True, _Dry(), [c for c in LINK if not c.startswith("@")]),
])
def test_the_librarys_link_stays_zig_ccs_when_its_ld_lld_cannot_be_read(why, env, can_exec, dry, link):
    assert zigsteps.library_link(link, dict(env), can_exec=can_exec, sample=f"{OBJ}/f0-O1.o", scratch="/w/dry.so",
                                 run=dry, threads=8) is None, why


def test_the_link_s_threads_are_the_cores_at_most_sixteen():
    # (ld.lld's own default when no count is given: every CPU it may use, at most 16)
    assert zigsteps.link_threads(8) == 8 and zigsteps.link_threads(64) == 16 and zigsteps.link_threads(None) == 1


def _py(code):
    return [sys.executable, "-c", code]


def _run_one(argv, env):
    r = subprocess.run(argv, env=env, capture_output=True, text=True)
    return r.returncode, 10.0 if "big" in " ".join(argv) else 5.0, r.stderr


def test_the_steps_run_in_turn_and_the_first_failure_ends_it_with_its_own_code(tmp_path):
    log = tmp_path / "log"
    temp = tmp_path / "u.o.clang"
    temp.write_bytes(b"x")
    step = "import sys; open(sys.argv[1], 'a').write(sys.argv[2]); sys.stderr.write(sys.argv[2])"
    fail = "import sys; open(sys.argv[1], 'a').write('F'); sys.stderr.write('ld.lld: error'); sys.exit(3)"
    ok = zigsteps.Plan([([*_py(step), str(log), "1"], None), ([*_py(step), str(log), "2 big"], None)], [str(temp)])
    assert zigsteps.run(ok, _run_one) == (0, 10.0, "12 big")
    assert log.read_text() == "12 big" and not temp.exists()

    log.write_text("")
    temp.write_bytes(b"x")
    bad = zigsteps.Plan([([*_py(fail), str(log)], None), ([*_py(step), str(log), "2"], None)], [str(temp)])
    assert zigsteps.run(bad, _run_one) == (3, 5.0, "ld.lld: error")
    assert log.read_text() == "F" and not temp.exists()


def test_a_zig_that_cannot_exec_clang_compiles_as_before(tmp_path):
    log = tmp_path / "log"
    no_exec = "import sys; sys.stderr.write('error: unable to execv clang: AccessDenied'); sys.exit(1)"
    whole = "import sys; open(sys.argv[1], 'a').write('zig cc')"
    p = zigsteps.plan(a_compile(), dict(PHONE), can_exec=True)
    assert p.whole == (a_compile(), PHONE)
    p.steps[0] = (_py(no_exec), None)
    p.whole = ([*_py(whole), str(log)], None)
    assert zigsteps.run(p, _run_one) == (0, 5.0, "")
    assert log.read_text() == "zig cc"


# the phone's launcher as the build sees it: the first step writes the object clang would and the dep file; the second
# (Zig's ld.lld, BUILDER_ZIG_INNER set) copies it into the build's object, or is killed as Android's killer does it
FAKE_LAUNCHER = """\
import os, shutil, signal, sys
args = sys.argv[1:]
if os.environ.get("BUILDER_ZIG_INNER"):
    assert args[0] == "ld.lld" and "-r" in args, args
    if os.environ.get("KILL_LINK"):
        os.kill(os.getpid(), signal.SIGKILL)
    out = args[args.index("-o") + 1]
    shutil.copyfile(args[args.index("-o") + 2], out)
else:
    assert args[:2] == ["-MD", "-MF"] and "-c" in args, args
    open(args[2], "w").write("u.o: u.c\\n")
    open(args[args.index("-o") + 1], "wb").write(b"object")
"""


@pytest.fixture
def launcher(tmp_path):
    path = tmp_path / "libzigcc.so"
    path.write_text(f"#!{sys.executable}\n" + FAKE_LAUNCHER)
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return str(path)


def _compile(cmd, env):
    done = queue.Queue()
    c = jobs.Compile(jobs.Task("u", "u.c", "u.o", 1, 100.0), cmd, env, done)
    c.start()
    return done.get(timeout=60).result


@pytest.mark.skipif(not hasattr(os, "wait4"), reason="the two steps run where Zig can exec: Linux and Android")
def test_a_compile_through_the_phones_launcher_makes_the_object_and_leaves_nothing(tmp_path, launcher):
    obj = str(tmp_path / "u.o")
    r = _compile(a_compile(obj, str(tmp_path / "u.c"), launcher), dict(os.environ, **PHONE))
    assert (r.rc, r.stderr) == (0, "")
    assert open(obj, "rb").read() == b"object"
    assert sorted(os.listdir(tmp_path)) == ["libzigcc.so", "u.o"]


@pytest.mark.skipif(not hasattr(os, "wait4"), reason="a kill by a signal is a POSIX thing")
def test_a_killed_compile_on_the_phone_says_sigkill_and_counts_as_the_memory_killers(tmp_path, launcher):
    obj = str(tmp_path / "u.o")
    r = _compile(a_compile(obj, str(tmp_path / "u.c"), launcher), dict(os.environ, KILL_LINK="1", **PHONE))
    assert r.rc == -signal.SIGKILL and r.stopped
    assert jobs.signal_name(r.rc) == "SIGKILL"
    assert jobs.memory_kill(r.rc, r.stderr, left_mb=4000.0, needed_mb=200.0)
    assert sorted(os.listdir(tmp_path)) == ["libzigcc.so"]


def _zig():
    """The product's Zig (build_game.ZIG_VERSION) on this machine: $ZIG, PyPI's ziglang, or `zig` on the PATH."""
    found = [os.environ.get("ZIG")]
    try:
        import ziglang
        found.append(os.path.join(os.path.dirname(ziglang.__file__), "zig" + (".exe" if os.name == "nt" else "")))
    except ImportError:
        pass
    found.append(shutil.which("zig"))
    for z in filter(None, found):
        if os.path.isfile(z):
            v = subprocess.run([z, "version"], capture_output=True, text=True).stdout.strip()
            if v == build_game.ZIG_VERSION:
                return z
    return None


UNIT = """\
static int table[64] = {1, 2, 3};
int g_count;
__attribute__((visibility("default"))) int f_00100000(int *p, int n) {
    int s = 0;
    for (int i = 0; i < n; i++) s += p[i] * table[i & 63] + (s >> 3);
    g_count += s;
    return s;
}
"""


def test_the_two_steps_make_zig_ccs_object_byte_for_byte(tmp_path):
    """Step 1 as Zig execs it (its `zig clang` child's arguments, read from ZIG_VERBOSE_CC, with the plan's dep file
    in place of Zig's own: Compilation.zig updateCObject builds both from the same parts), step 2 as planned; Zig's
    version moving to one whose `-r` link differs fails here."""
    zig = _zig()
    if zig is None:
        pytest.skip(f"no Zig {build_game.ZIG_VERSION} here ($ZIG, ziglang or zig on the PATH)")
    if " " in zig + str(tmp_path) + rbuild.RUNTIME:
        pytest.skip("Zig's ZIG_VERBOSE_CC line is read word by word: a folder with a space in its name")
    src = tmp_path / "f_00100000.c"
    src.write_text(UNIT)
    wrapper = ["-fno-sanitize=undefined", "-g0"]   # (app_native/builder/toolrun.c's front arguments)
    flags = [f.replace("<runtime>", rbuild.RUNTIME).replace("<src>", str(tmp_path))
             for f in build_game.android_object_flags()]
    cache = tmp_path / "zcache"
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(cache), ZIG_LOCAL_CACHE_DIR=str(cache), ZIG_VERBOSE_CC="1")
    today = tmp_path / "today.o"
    r = subprocess.run([zig, "cc", *wrapper, *flags, str(src), "-o", str(today)], env=env, capture_output=True,
                       text=True)
    assert r.returncode == 0, r.stderr
    child = next(ln for ln in r.stderr.splitlines() if " clang " in ln).split(" ")
    md = child.index("-MD")
    assert child[md + 1:md + 3] == ["-MV", "-MF"]
    child = child[:md] + child[md + 4:]
    child = child[:len(child) - 1 - child[::-1].index("-c")]   # (Zig's own -c -o <cache>)

    obj = tmp_path / "u.o"
    p = zigsteps.plan(["libzigcc.so", *flags, str(src), "-o", str(obj)], dict(PHONE), can_exec=True)
    (first, _), (second, _) = p.steps
    step1 = [zig, *child[1:], *first[1:4], "-c", "-o", first[first.index("-o") + 1]]
    step2 = [zig, *second[1:]]
    for argv in (step1, step2):
        r = subprocess.run(argv, capture_output=True, text=True)
        assert r.returncode == 0, (argv, r.stderr)
    assert obj.read_bytes() == today.read_bytes()
