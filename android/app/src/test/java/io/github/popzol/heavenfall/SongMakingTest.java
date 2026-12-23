package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.junit.Test;

/** The order of a song's refusals, and the memory each loop choice asks for. The kernel here answers what it is told to. */
public class SongMakingTest {
    private static final int LONG = 5;

    private final List<String> calls = new ArrayList<>();
    private final List<Long> asked = new ArrayList<>();
    private int planStatus, makeStatus;
    private boolean fellBack;
    private long loopEnd = 1000;

    private final SongMaking.Kernel kernel = new SongMaking.Kernel() {
        @Override
        public int plan(int mode, long[] result) {
            calls.add("plan " + mode);
            result[SongMaking.SIZE] = 77;
            result[SongMaking.LOOP_END] = loopEnd;
            result[SongMaking.SOURCE_START] = 11;
            result[SongMaking.SOURCE_END] = 22;
            result[SongMaking.FELL_BACK] = fellBack ? 1 : 0;
            return planStatus;
        }

        @Override
        public int make(int mode, long loopStart, long end, long size, long[] result) {
            calls.add("make " + mode + " " + loopStart + " " + end + " " + size);
            result[SongMaking.SIZE] = size;
            return makeStatus;
        }
    };

    private SongMaking.Outcome run(boolean auto, int channels, boolean free) {
        calls.clear();
        asked.clear();
        return SongMaking.run(kernel, auto, channels, need -> {
            asked.add(need);
            return free;
        }, () -> false);
    }

    /** Catches a song over the limit told as "close other apps": closing them would only lead to "too long". */
    @Test
    public void theLimitComesBeforeTheMemory() {
        planStatus = LONG;
        for (boolean auto : new boolean[] {false, true}) {
            assertEquals(SongProblem.LONG, run(auto, 2, false).problem);
            assertTrue("no memory asked for", asked.isEmpty());
        }
        planStatus = 0;
        assertEquals(SongProblem.MEMORY, run(false, 2, false).problem);
        assertEquals("nothing is made without the memory", Arrays.asList("plan 0"), calls);
    }

    /** Catches the memory asked for the whole file when its loop ends early, and the loop searched twice. */
    @Test
    public void eachChoiceAsksForItsOwnSong() {
        loopEnd = 600L * 32728;
        assertNull(run(false, 2, true).problem);
        assertEquals("ten minutes in stereo", Arrays.asList(157_094_400L), asked);
        assertEquals(Arrays.asList("plan 0", "make 0 11 22 77"), calls);
        loopEnd = 180L * 32728;
        SongMaking.Outcome found = run(true, 2, true);
        assertEquals(Arrays.asList(47_128_320L), asked);
        assertEquals("the loop found is given back", Arrays.asList("plan 1", "make 2 11 22 77"), calls);
        assertFalse(found.fellBack);
        assertEquals(77, found.size);
        run(true, 1, true);
        assertEquals("one channel", Arrays.asList(180L * 32728 * 6), asked);
        fellBack = true;
        assertTrue(run(true, 2, true).fellBack);
        assertEquals("no loop: the whole song", Arrays.asList("plan 1", "make 0 11 22 77"), calls);
    }

    /** Catches a cancelled song kept, or made after the cancel. */
    @Test
    public void aCancelStopsBetweenTheCalls() {
        assertTrue(SongMaking.run(kernel, true, 2, need -> true, () -> true).cancelled);
        assertEquals(Arrays.asList("plan 1"), calls);
        makeStatus = -3;
        assertEquals(SongProblem.FAILED, run(false, 2, true).problem);
    }
}
