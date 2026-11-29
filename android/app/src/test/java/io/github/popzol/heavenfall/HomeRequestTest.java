package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import org.junit.Test;

/** What the options leave for Home (System's Build the game code and Game folder lead to Home's own entries). */
public class HomeRequestTest {
    private static final long NOW = 1_800_000_000_000L, FRESH = Support.tuning().homeRequestFreshSeconds * 1000;

    @Test
    public void aRequestIsReadBack() {
        assertEquals(HomeRequest.Kind.REBUILD, HomeRequest.read(HomeRequest.write(HomeRequest.Kind.REBUILD, NOW), NOW + 5_000, FRESH));
        assertEquals(HomeRequest.Kind.FOLDER, HomeRequest.read(HomeRequest.write(HomeRequest.Kind.FOLDER, NOW), NOW, FRESH));
    }

    /** Catches an old request (the options closed without going home, the app ended) acted on much later. */
    @Test
    public void anOldRequestIsLetGo() {
        String text = HomeRequest.write(HomeRequest.Kind.REBUILD, NOW);
        assertNull(HomeRequest.read(text, NOW + FRESH + 1, FRESH));
        assertNull("written in the future: a clock moved", HomeRequest.read(text, NOW - 60_000, FRESH));
    }

    @Test
    public void garbageIsNoRequest() {
        assertNull(HomeRequest.read("", NOW, FRESH));
        assertNull(HomeRequest.read(null, NOW, FRESH));
        assertNull(HomeRequest.read("rebuild", NOW, FRESH));
        assertNull(HomeRequest.read("delete " + NOW, NOW, FRESH));
        assertNull(HomeRequest.read("rebuild x", NOW, FRESH));
    }
}
