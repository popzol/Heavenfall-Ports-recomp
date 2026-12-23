package io.github.popzol.heavenfall;

import java.util.function.BooleanSupplier;
import java.util.function.LongPredicate;

/**
 * The order a song is made in: first what it will be, which finds every refusal the audio itself has (too long, silent, too
 * short) and the automatic loop, then the memory of that very song, then its making.
 */
public final class SongMaking {
    /** The kernel's modes (hf_song.h). */
    public static final int WHOLE = 0, AUTO = 1, GIVEN = 2;
    /** What the kernel's calls fill: the .mca's size, its loop, the loop in the source, the fallback, the check. */
    public static final int RESULT = 7, SIZE = 0, LOOP_END = 2, SOURCE_START = 3, SOURCE_END = 4, FELL_BACK = 5, FAULTS = 6;

    /** The two native calls; each answers a status ({@link SongProblem#of}) and fills {@code result}. */
    public interface Kernel {
        int plan(int mode, long[] result);

        int make(int mode, long loopStart, long loopEnd, long size, long[] result);
    }

    /** What came of it: a song when {@link #problem} is null and it was not {@link #cancelled}. */
    public static final class Outcome {
        public final SongProblem problem;
        public final boolean cancelled, fellBack;
        public final long size;
        /** For the log. */
        public final String detail;

        private Outcome(SongProblem problem, boolean cancelled, boolean fellBack, long size, String detail) {
            this.problem = problem;
            this.cancelled = cancelled;
            this.fellBack = fellBack;
            this.size = size;
            this.detail = detail;
        }

        private static Outcome refused(SongProblem problem, String detail) {
            return new Outcome(problem, false, false, 0, detail);
        }
    }

    private static final Outcome CANCELLED = new Outcome(null, true, false, 0, "cancelled");

    private SongMaking() {
    }

    /** {@code free}: whether that many bytes can be taken now. */
    public static Outcome run(Kernel kernel, boolean auto, int channels, LongPredicate free, BooleanSupplier cancelled) {
        long[] plan = new long[RESULT], made = new long[RESULT];
        int status = kernel.plan(auto ? AUTO : WHOLE, plan);
        if (cancelled.getAsBoolean()) return CANCELLED;
        SongProblem problem = SongProblem.of(status);
        if (problem != null) return Outcome.refused(problem, "plan: status " + status);
        long need = SongSettings.kernelBytes(plan[LOOP_END], channels);
        if (!free.test(need)) return Outcome.refused(SongProblem.MEMORY, "needs " + need + " bytes");
        boolean found = auto && plan[FELL_BACK] == 0;
        status = kernel.make(found ? GIVEN : WHOLE, plan[SOURCE_START], plan[SOURCE_END], plan[SIZE], made);
        if (cancelled.getAsBoolean()) return CANCELLED;
        problem = SongProblem.of(status);
        if (problem != null) return Outcome.refused(problem, "make: status " + status + ", faults " + made[FAULTS]);
        return new Outcome(null, false, auto && !found, made[SIZE], "made");
    }
}
