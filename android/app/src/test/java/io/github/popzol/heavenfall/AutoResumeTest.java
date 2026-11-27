package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.AutoResume.Stop;
import static io.github.popzol.heavenfall.HomeModel.Action;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.TimeZone;

import org.junit.Test;

/** Whether Home goes on by itself with a build the phone cut. */
public class AutoResumeTest {
    private static final long SINCE = 1_000_000L;
    private final List<String> words = Support.tuning().keepAlive.cleanerWords;
    private final HomeModel model = Support.model();

    private static ProcessExit exit(int reason, String description, long at) {
        return new ProcessExit(reason, description, 400, at, "io.github.popzol.heavenfall");
    }

    private Stop classify(String state, boolean marker, ProcessExit... exits) {
        List<ProcessExit> list = new ArrayList<>();
        Collections.addAll(list, exits);
        return AutoResume.classify(state, marker, list, SINCE, words);
    }

    /**
     * Catches (A20) the player's log: a build ended by "[Swipe-up clean]" (an "other" exit with the cleaner's words) taken
     * for the player's stop, so that the player had to find out and tap Resume themselves.
     */
    @Test
    public void aRunTheCleanerEndedIsTheSystemsStop() {
        ProcessExit swipe = exit(ProcessExit.REASON_OTHER, "[Swipe-up clean] [Swipe-up clean] manual_swipUpClean", SINCE + 5);
        assertEquals(Stop.SYSTEM, classify("running\n/game\n/update\n\n/dest", false, swipe));
        assertEquals("no exit known (before Android 11)", Stop.SYSTEM, classify("running", false));
        assertEquals("the memory killer", Stop.SYSTEM, classify("running", false, exit(3, "", SINCE + 1)));
        // the cleaner words win over a "user requested" reason: a swipe the phone reports as the user's
        assertEquals(Stop.SYSTEM, classify("running", false, exit(ProcessExit.REASON_USER_REQUESTED, "Swipe-up clean", SINCE + 1)));
    }

    /** Catches the player's own stops being resumed against their will: Cancel, and Force stop in the phone's settings. */
    @Test
    public void thePlayersOwnStopsAreNeverResumedByThemselves() {
        assertEquals("Cancel", Stop.PLAYER, classify("cancelled", false));
        assertEquals("Force stop", Stop.PLAYER, classify("running", false, exit(ProcessExit.REASON_USER_REQUESTED, "stop com.example", SINCE + 1)));
        assertEquals("another user's stop", Stop.PLAYER, classify("running", false, exit(ProcessExit.REASON_USER_STOPPED, "", SINCE + 1)));
        // an exit from before the run is not the run's (the app was force-stopped long ago, the cleaner ended this run)
        assertEquals(Stop.SYSTEM, classify("running", false, exit(ProcessExit.REASON_USER_REQUESTED, "", SINCE - 1)));
    }

    /** Catches the system's time limit looking like a Cancel, and a build's own failure looking like the phone's. */
    @Test
    public void theBuildersRecordsTellWhoEndedIt() {
        assertEquals("cancelled by the system's time limit", Stop.SYSTEM, classify("cancelled", true));
        assertEquals("a process Android closed (exit 137)", Stop.SYSTEM, classify("failed", true));
        assertEquals("the tool's own error", Stop.ERROR, classify("failed", false));
        assertEquals(Stop.NONE, classify("done", false));
        assertEquals(Stop.NONE, classify("", false));
        assertEquals(Stop.NONE, classify(null, false));
    }

    private static HomeModel.Block block(String key) {
        return new HomeModel.Block(new Text(key), new Text("hf_advice_space"));
    }

    private static final List<HomeModel.Block> NO_STOPS = Collections.emptyList();

    /** Catches the resume that does not happen when everything is right, or happens when it must not. */
    @Test
    public void goesOnOnlyWhenAResumeWasCutByTheSystemAndNothingStopsIt() {
        assertTrue(AutoResume.decide(Action.RESUME, false, Stop.SYSTEM, 0, 3, NO_STOPS).go);
        assertFalse("the player's stop", AutoResume.decide(Action.RESUME, false, Stop.PLAYER, 0, 3, NO_STOPS).go);
        assertFalse("the tool's own error", AutoResume.decide(Action.RESUME, false, Stop.ERROR, 0, 3, NO_STOPS).go);
        assertFalse("nothing was cut", AutoResume.decide(Action.RESUME, false, Stop.NONE, 0, 3, NO_STOPS).go);
        assertFalse("not with the game open", AutoResume.decide(Action.RESUME, true, Stop.SYSTEM, 0, 3, NO_STOPS).go);
        for (Action a : Action.values()) {
            if (a != Action.RESUME) assertFalse("only a resume: " + a, AutoResume.decide(a, false, Stop.SYSTEM, 0, 3, NO_STOPS).go);
        }
    }

    /** Catches a build cut again and again resumed for ever (the player then decides), and the limit not being tuning's. */
    @Test
    public void stopsAfterTheTuningsNumberOfResumesInARow() {
        int max = Support.tuning().keepAlive.autoResumeMax;
        assertTrue(max >= 1);
        assertTrue(AutoResume.decide(Action.RESUME, false, Stop.SYSTEM, max - 1, max, NO_STOPS).go);
        assertFalse(AutoResume.decide(Action.RESUME, false, Stop.SYSTEM, max, max, NO_STOPS).go);
    }

    /** Catches a resume into a phone with no room or no battery: it shows today's Resume, with what stops the build. */
    @Test
    public void spaceAndBatteryHoldItBackWithTheirReason() {
        List<HomeModel.Block> stops = Collections.singletonList(block("hf_block_space"));
        AutoResume.Decision held = AutoResume.decide(Action.RESUME, false, Stop.SYSTEM, 0, 3, stops);
        assertFalse(held.go);
        assertEquals(stops, held.held);
        assertTrue(AutoResume.decide(Action.RESUME, false, Stop.PLAYER, 0, 3, stops).held.isEmpty());
    }

    /** The model's own stops are the ones the decision looks at: low battery, little room (the game being open is its own rule). */
    @Test
    public void theModelsBuildStopsAreWhatHoldsItBack() {
        HomeModel.Input in = new HomeModel.Input();
        in.freeBytes = 50L << 30;
        in.memoryInAllMb = 8000;
        in.batteryPercent = 80;
        in.gameOpen = true;
        assertTrue("the game being open is the decision's own rule", model.buildStops(in).isEmpty());
        in.batteryPercent = 1;
        assertEquals("hf_block_battery", model.buildStops(in).get(0).reason.key);
        in.charging = true;
        assertTrue(model.buildStops(in).isEmpty());
        in.freeBytes = 1;
        assertEquals("hf_block_space", model.buildStops(in).get(0).reason.key);
    }

    /** Catches an exit line that says nothing of when, who and why (the builder log after a killed build). */
    @Test
    public void anExitIsWrittenWithItsWhenWhoAndWhy() {
        TimeZone before = TimeZone.getDefault();
        TimeZone.setDefault(TimeZone.getTimeZone("UTC"));
        try {
            String line = exit(ProcessExit.REASON_OTHER, "[Swipe-up clean] manual_swipUpClean", 1_795_000_000_000L).line();
            assertTrue(line, line.contains("2026-11-"));
            assertTrue(line, line.contains("io.github.popzol.heavenfall: other"));
            assertTrue(line, line.contains("importance 400"));
            assertTrue(line, line.contains("\"[Swipe-up clean] manual_swipUpClean\""));
        } finally {
            TimeZone.setDefault(before);
        }
        assertEquals("reason 99", ProcessExit.reasonName(99));
        assertEquals("low memory (the system killed it)", ProcessExit.reasonName(3));
    }
}
