"""Running the compiles (recomp/jobs.py): the cores cap the compilers and memory caps the megabytes, and a stop that is
not a memory kill is compiled again beside the others (no game data, no processes: compiles are threads that answer
what the test scripts)."""
from __future__ import annotations

import os
import sys
import threading

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))

from recomp import jobs  # noqa: E402


class Watch:
    """Starts `Probe` compiles and records, at each start, how many others were running and the unit's level; a unit's
    answers come from `script[name]` (a list of (return code, stderr), the last one repeated)."""

    def __init__(self, seconds=0.05, script=None):
        self.seconds, self.script = seconds, script or {}
        self.lock = threading.Lock()
        self.now = 0
        self.peak = 0
        self.starts: list[tuple[str, int, int]] = []   # (unit, level, others running when it started)
        self.calls: dict[str, int] = {}

    def __call__(self, task, argv, env, done):
        with self.lock:
            others = self.now
            self.now += 1
            self.peak = max(self.peak, self.now)
            n = self.calls[task.name] = self.calls.get(task.name, 0) + 1
            self.starts.append((task.name, task.level, others))
        answers = self.script.get(task.name, [(0, "")])
        rc, err = answers[min(n, len(answers)) - 1]
        return Probe(task, done, self.seconds, rc, err, self)


class Probe(threading.Thread):
    def __init__(self, task, done, seconds, rc, err, watch):
        super().__init__(daemon=True)
        self.task, self.done, self.seconds, self.rc, self.err, self.watch = task, done, seconds, rc, err, watch
        self.result = None

    def run(self):
        threading.Event().wait(self.seconds)
        with self.watch.lock:
            self.watch.now -= 1
        self.result = jobs.Result(self.rc, self.seconds, 108.0, self.err)
        self.done.put(self)

    def held_mb(self):
        return 100.0


def units_of(n, est=153.0):
    return [jobs.Task(f"u{i:02d}", "", "", 337 << 10, est) for i in range(n)]


def run(tasks, rule, watch, lines=None, retries=2):
    log = lines.append if lines is not None else (lambda m: None)
    return jobs.run_all(tasks, lambda t: ([], None), 8, rule, log=log, poll_s=0.5, starter=watch,
                        crash_retries=retries)


def rule_with(available, ceiling=8):
    return jobs.MemoryRule(140, 400, ceiling, available=lambda: available)


def test_eight_cores_run_eight_compiles_whatever_a_units_megabytes():
    # the break (a player's phone: "compile jobs: 8" and four compiles at once): a unit expected to take more than a
    # job's memory counted two of the cores' jobs, so units of 153 MB with 140 MB a job ran four at a time
    watch = Watch()
    report = run(units_of(24), rule_with(5742), watch)
    assert len(report.done) == 24 and watch.peak == 8


def test_memory_caps_the_megabytes_not_the_cores():
    # the break: the compilers' number following the cores while their memory outgrows what the phone holds
    watch = Watch()
    run(units_of(12), rule_with(1000), watch)       # 600 MB for the compiles: three of 153 MB, not four
    assert watch.peak == 3
    watch = Watch()
    run(units_of(2, est=900), rule_with(1000), watch)
    assert watch.peak == 1                          # a unit beyond the budget runs, alone


def test_the_budget_comes_back_up_to_the_start_never_above_it():
    # the break: memory raised above what the start measured, or never raised again once the memory returns
    readings = iter([2000, 1000, 1000, 5000])
    rule = jobs.MemoryRule(140, 400, 8, available=lambda: next(readings))
    rule.jobs()
    start = rule.budget_mb
    assert start == 1600
    rule.jobs()
    assert rule.budget_mb == 600
    rule.jobs(held_mb=400)
    assert rule.budget_mb == 1000
    rule.jobs()
    assert rule.budget_mb == start


def test_what_is_a_memory_kill():
    # the break: every signal taken for the low-memory killer (a SIGABRT at 100 MB with 5.7 GB free drained the build)
    assert jobs.memory_kill(-9, "", None, 0) and jobs.memory_kill(137, "", 5000, 500)
    assert jobs.memory_kill(1, "LLVM ERROR: out of memory", 5000, 500)
    assert jobs.memory_kill(-6, "std::bad_alloc", 5000, 500)
    for sig in (6, 11, 7, 4):
        assert jobs.stopped(-sig, "") and not jobs.memory_kill(-sig, "", 100, 500)
    zig = "clang terminated unexpectedly"
    assert not jobs.memory_kill(1, zig, 5742, 553), "memory was left"
    assert jobs.memory_kill(1, zig, 300, 553), "no memory left"
    assert jobs.memory_kill(1, zig, None, 553), "memory unknown: the old rule"
    assert not jobs.stopped(1, "f.c:1:1: error: expected expression")
    assert jobs.signal_name(-6) == "SIGABRT" and jobs.signal_name(-11) == "SIGSEGV" and jobs.signal_name(1) == ""


def test_a_sigabrt_is_compiled_again_beside_the_others():
    # the break: a compile that aborts with memory to spare stopping every other compile and running alone
    crash = "clang: error: unable to execute\nPLEASE submit a bug report\nStack dump:\n0. x"
    watch = Watch(script={"u03": [(-6, crash), (0, "")]})
    lines: list[str] = []
    report = run(units_of(12), rule_with(5742), watch, lines)
    assert len(report.done) == 12
    again = [s for s in watch.starts if s[0] == "u03"]
    assert [lvl for _, lvl, _ in again] == [0, 0], "never alone"
    assert again[1][2] >= 1, "started with others compiling"
    stop = next(line for line in lines if "SIGABRT" in line)
    for part in ("u03", "signal 6", "peak 108 MB", "memory available 5742 MB", "others running", "Stack dump"):
        assert part in stop, part
    assert any("beside the others" in line for line in lines)
    assert not any("compiled again alone" in line for line in lines)
    assert report.retries[0].startswith("u03: crashed (signal 6")


def test_a_sigkill_is_compiled_again_alone():
    # the break: the old rule lost for the low-memory killer's own kill
    watch = Watch(script={"u03": [(-9, ""), (0, "")]})
    lines: list[str] = []
    run(units_of(12), rule_with(5742), watch, lines)
    again = [s for s in watch.starts if s[0] == "u03"]
    assert again[1][1] == 1 and again[1][2] == 0
    assert any("SIGKILL" in line for line in lines) and any("compiled again alone" in line for line in lines)


def test_a_crash_the_limit_of_times_goes_alone_then_fails_with_its_own_words():
    # the break: an endless retry beside the others, or a crash reported as the phone's memory
    watch = Watch(script={"u01": [(-11, "segfault in clang")]})
    with pytest.raises(jobs.CompileFailed) as e:
        run(units_of(6), rule_with(5742), watch)
    assert [lvl for name, lvl, _ in watch.starts if name == "u01"] == [0, 0, 0, 1], \
        "the first go, two more beside the others, then alone"
    assert not e.value.memory and "segfault in clang" in str(e.value) and "ran out of memory" not in str(e.value)


def test_a_clang_crash_with_memory_left_is_beside_the_others_and_without_it_alone():
    # the break: Zig's "clang terminated unexpectedly" taken for the killer when the phone had memory free
    zig = "clang terminated unexpectedly"
    for available, level in ((5742, 0), (200, 1)):
        watch = Watch(script={"u02": [(1, zig), (0, "")]})
        run(units_of(5), rule_with(available), watch)
        assert [s[1] for s in watch.starts if s[0] == "u02"] == [0, level]


def test_the_limit_comes_from_the_tuning_with_its_reason():
    # the break: the number of tries written into the code
    import build_tuning
    t = build_tuning.load()
    assert t["compile"]["crash_retries"] >= 1 and "compile.crash_retries" in t["why"]
    jobs.configure(t)
    try:
        assert jobs.tuned_crash_retries() == t["compile"]["crash_retries"]
    finally:
        jobs.configure(None)
