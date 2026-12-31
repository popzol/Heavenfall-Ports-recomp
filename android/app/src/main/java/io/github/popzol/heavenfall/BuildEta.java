package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * The library build's time left, learnt from the build as it runs. The builder's log counts the units with their
 * object against all the units ({@code @@progress compile DONE TOTAL}, every 3 s: the objects the objects' cache gave
 * count as done), and says once, after it looked every unit up in the cache, how many it took from there and how many
 * it compiles ({@code objects' cache DIR: N objects from it, M to compile}, {@link #cache}). A rebuild for a new mod
 * version takes nearly all from the cache and compiles a few; a first build compiles them all.
 *
 * <ul>
 *   <li>Before the compile (the tools, the extraction, the translation to C): the time those take, less the time they
 *       have run, plus the units to compile at the expected time each, plus the link. The units to compile are the
 *       expected total less the objects the builder keeps ({@link #start}: its cache and its work folder), and no
 *       fewer than a new mod version usually changes, so a rebuild is told minutes and a first build the whole; a
 *       cache of other tools' objects is told as a rebuild until the cache's line says otherwise.</li>
 *   <li>Compiling, before the cache's line (the units being looked up): the units without their object, no more
 *       than the ones expected before the compile, at the expected time each, plus the link.</li>
 *   <li>After it, before {@link #MIN_UNITS} units compiled: the units left to compile at the expected time each, plus
 *       the link; from then on the pace of the latest half of the units compiled times the units left.</li>
 *   <li>Every unit done (the link and the install): the link's expected time less the time since.</li>
 * </ul>
 * A builder that also says the bytes of C ({@code @@bytes compile DONE TOTAL}, {@link #bytes}) makes the last two
 * count bytes: the pace is the latest half of the bytes compiled, times the bytes left (a unit's C goes from a few
 * KiB to over 500 KiB, so ten small units done say nothing about twenty big ones left); before enough units are
 * compiled, the units to compile are scaled by the share of the bytes left. An older builder says no bytes: units.
 * The expected times are {@code tuning.json}'s ({@code build_before_compile_s}, {@code build_unit_ms},
 * {@code build_after_compile_s}, {@code build_units}, {@code build_changed_units}).
 */
public final class BuildEta {
    /** Units this run must have compiled before its own pace is used. */
    public static final int MIN_UNITS = 4;
    private static final Pattern CACHE_LINE = Pattern.compile("^objects' cache .*: (\\d+) objects from it, (\\d+) to compile");

    private final long beforeMs;
    private final long unitMs;
    private final long afterMs;
    private final long expectedUnits;
    private final long changedUnits;   // the units a new mod version usually changes
    private final List<long[]> samples = new ArrayList<>();   // (time in ms, units done), since the pace's start
    private long startedMs = -1;
    private long kept;
    private long baseline = -1;    // the units done when the pace's count starts
    private long done = -1;
    private long total;
    private long toCompile = -1;   // the cache's line: the units this run compiles (-1: not said yet)
    private boolean compiling;
    private long allDoneMs = -1;
    private final List<long[]> byteSamples = new ArrayList<>();   // (time in ms, bytes of C done), since the cache's line
    private long bytesTotal;

    public BuildEta(long beforeCompileMs, long unitMs, long afterCompileMs, long expectedUnits, long changedUnits) {
        this.beforeMs = Math.max(0, beforeCompileMs);
        this.unitMs = Math.max(0, unitMs);
        this.afterMs = Math.max(0, afterCompileMs);
        this.expectedUnits = Math.max(0, expectedUnits);
        this.changedUnits = Math.max(0, changedUnits);
    }

    public static BuildEta of(Tuning t) {
        return new BuildEta(t.buildBeforeCompileSeconds * 1000L, t.buildUnitMs, t.buildAfterCompileSeconds * 1000L,
                t.buildUnits, t.buildChangedUnits);
    }

    /** The build starts; the builder keeps {@code objectsKept} objects of earlier runs (0 for none). */
    public void start(long nowMs, long objectsKept) {
        startedMs = nowMs;
        kept = Math.max(0, objectsKept);
    }

    /** The units to compile, before the cache's line says how many. */
    private long unitsGuess() {
        return Math.min(expectedUnits, Math.max(changedUnits, expectedUnits - kept));
    }

    /** One reading of the build: its stage and, in "compile", the units done of the total. */
    public void sample(long nowMs, String stage, long done, long total) {
        if (startedMs < 0) startedMs = nowMs;
        if ("install".equals(stage)) {
            if (allDoneMs < 0) allDoneMs = nowMs;
            return;
        }
        if (!"compile".equals(stage) || total <= 0 || done < 0) return;
        compiling = true;
        this.total = total;
        this.done = done;
        if (done >= total && allDoneMs < 0) allDoneMs = nowMs;
        // (the pace starts at the cache's line: before it, the units done are the cache's, not compiled ones)
        if (baseline >= 0 && done > samples.get(samples.size() - 1)[1]) samples.add(new long[] {nowMs, done});
    }

    /**
     * The cache's line: {@code hits} units came from the objects' cache and {@code toCompile} are compiled. Every unit
     * done from here on is a compiled one.
     */
    public void cache(long nowMs, long hits, long toCompile) {
        if (startedMs < 0) startedMs = nowMs;
        if (hits < 0 || toCompile < 0) return;
        this.toCompile = toCompile;
        compiling = true;
        samples.clear();
        byteSamples.clear();   // (the bytes before the line are the cache's too)
        long at = Math.max(hits, done);
        baseline = at;
        samples.add(new long[] {nowMs, at});
        if (toCompile == 0 && allDoneMs < 0) allDoneMs = nowMs;
    }

    /**
     * One reading of the bytes of C: {@code done} of {@code total} bytes are in units with their object. Read after
     * {@link #cache} in the same turn; before the cache's line the bytes are the cache's and make no pace.
     */
    public void bytes(long nowMs, long done, long total) {
        if (total <= 0 || done < 0) return;
        bytesTotal = total;
        if (baseline < 0) return;
        if (byteSamples.isEmpty() || done > byteSamples.get(byteSamples.size() - 1)[1]) byteSamples.add(new long[] {nowMs, done});
    }

    /** The time left at {@code nowMs}, in milliseconds; -1 before {@link #start} and every sample. */
    public long msLeft(long nowMs) {
        if (startedMs < 0) return -1;
        if (allDoneMs >= 0) return Math.max(0, afterMs - (nowMs - allDoneMs));
        if (!compiling) {
            return Math.max(0, beforeMs - (nowMs - startedMs)) + unitsGuess() * unitMs + afterMs;
        }
        if (baseline < 0) {
            // looking the units up in the cache: those without their object yet, no more than the guess, at the
            // expected time each
            long units = Math.min(Math.max(0, total - done), unitsGuess());
            return units * unitMs + afterMs;
        }
        long[] last = samples.get(samples.size() - 1);
        long compiled = last[1] - baseline;
        long left = Math.max(0, toCompile - compiled);
        long[] byteFirst = byteSamples.isEmpty() ? null : byteSamples.get(0);
        long[] byteLast = byteSamples.isEmpty() ? null : byteSamples.get(byteSamples.size() - 1);
        boolean bytes = byteFirst != null && bytesTotal > byteFirst[1];
        if (compiled < MIN_UNITS) {
            if (bytes) {   // (the units to compile, scaled by the share of their bytes still to compile)
                double share = (bytesTotal - byteLast[1]) / (double) (bytesTotal - byteFirst[1]);
                return Math.round(toCompile * Math.min(1.0, share) * unitMs) + afterMs;
            }
            return left * unitMs + afterMs;
        }
        if (bytes && byteLast[1] > byteFirst[1]) {
            long compiledBytes = byteLast[1] - byteFirst[1];
            long fromBytes = byteFirst[1] + compiledBytes / 2;
            long[] begin = byteFirst;
            for (long[] s : byteSamples) {
                if (s[1] >= fromBytes) {
                    begin = s;
                    break;
                }
            }
            long doneBytes = byteLast[1] - begin[1];
            long bytesMs = nowMs - begin[0];
            if (doneBytes > 0 && bytesMs > 0) {
                return Math.round(bytesMs / (double) doneBytes * Math.max(0, bytesTotal - byteLast[1])) + afterMs;
            }
        }
        long from = baseline + compiled / 2;
        long[] start = samples.get(0);
        for (long[] s : samples) {
            if (s[1] >= from) {
                start = s;
                break;
            }
        }
        long units = last[1] - start[1];
        long ms = nowMs - start[0];
        if (units <= 0 || ms <= 0) return left * unitMs + afterMs;
        return Math.round(ms / (double) units * left) + afterMs;
    }

    private static final Pattern BYTES_LINE = Pattern.compile("^(?:@@)?bytes compile (\\d+) (\\d+)\\s*$");

    /** The builder's bytes line ({@code @@bytes compile DONE TOTAL}) as {done, total}, or null for any other line. */
    public static long[] bytesLine(String line) {
        if (line == null) return null;
        Matcher m = BYTES_LINE.matcher(line.trim());
        if (!m.find()) return null;
        try {
            return new long[] {Long.parseLong(m.group(1)), Long.parseLong(m.group(2))};
        } catch (NumberFormatException e) {
            return null;
        }
    }

    /** The cache's line of the builder's log as {hits, to compile}, or null for any other line. */
    public static long[] cacheLine(String line) {
        if (line == null) return null;
        Matcher m = CACHE_LINE.matcher(line.trim());
        if (!m.find()) return null;
        try {
            return new long[] {Long.parseLong(m.group(1)), Long.parseLong(m.group(2))};
        } catch (NumberFormatException e) {
            return null;
        }
    }
}
