package io.github.popzol.heavenfall;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import org.junit.Test;

public class TuningTest {
    private static String with(String from, String to) {
        String json = Support.tuningJson();
        assertTrue("the sample lost " + from, json.contains(from));
        return json.replace(from, to);
    }

    private static void refused(String json) {
        try {
            Tuning.parse(json);
            fail("must be refused: " + json);
        } catch (Tuning.InvalidException expected) {
            // named
        }
    }

    /** The tuning file's fields all reach the model. */
    @Test
    public void sampleReads() {
        Tuning t = Support.tuning();
        assertTrue(t.minFreeDownloadMb > 0);
        assertTrue(t.appLeaveQuietSeconds >= 0 && t.appLeaveWaitMaxSeconds >= 60);
        assertTrue(t.minBatteryPercent > 0 && t.minBatteryPercent < 100);
        assertTrue(t.downloadKibPerSecond > 0 && t.applyKibPerSecond > 0 && t.buildSeconds > 0);
        assertTrue(t.buildUnits > 0 && t.buildUnitMs > 0);
        assertTrue(t.fullBuildMinPercent > 0 && t.fullBuildMinPercent <= 100 && t.bigDownloadMb > 0);
    }

    /**
     * Catches a second source for what a build needs (the space, the memory, the compile jobs): those are the build's
     * own numbers (BuildNeeds) and the build's own rule, never the launcher's guesses.
     */
    @Test
    public void theBuildsNeedsAreNotHere() {
        String json = Support.tuningJson();
        for (String key : new String[] {"min_free_build_mb", "min_available_memory_mb", "compile_jobs_by_memory"}) {
            assertFalse(key, json.contains(key));
        }
    }

    /** A tuning that would hide a mistake (a zero speed, text for a number, a number out of range) is refused. */
    @Test
    public void brokenTuning() {
        refused("{}");
        refused("[]");
        refused(with("\"format\": 2", "\"format\": 3"));
        refused(with("\"min_free_download_mb\": 700", "\"min_free_download_mb\": \"700\""));
        refused(with("\"min_battery_percent\": 25", "\"min_battery_percent\": 250"));
        refused(with("\"download_kib_s\": 3000", "\"download_kib_s\": 0"));
        refused(with("\"build_units\"", "\"other\""));
        refused(with("\"full_build_min_percent\": 80", "\"full_build_min_percent\": 0"));
        refused(with("\"big_download_mb\": 200", "\"big_download_mb\": \"big\""));
        refused(with("\"skip\"", "\"skipped\""));
        refused(with("\"build_unit_ms\"", "\"build_object_s\""));
    }

    /**
     * Catches (A20) the keep-alive numbers going back into code, and a table that would hide a mistake: no table, a brand in
     * capitals (the match is on lower case), an empty list, a wait of zero or of an hour for a stop the system gives
     * seconds for.
     */
    @Test
    public void keepAliveTable() {
        Tuning.KeepAlive k = Support.tuning().keepAlive;
        assertTrue(k.cleanerBrands.contains("infinix") && k.cleanerBrands.contains("samsung"));
        assertTrue(k.cleanerWords.contains("swip"));
        assertTrue(k.systemStopWaitMs >= 1000 && k.systemStopWaitMs <= 10_000);
        assertTrue("the player's Cancel waits longer than the system's seconds", k.cancelStopWaitMs > k.systemStopWaitMs);
        assertTrue(k.autoResumeMax >= 1 && k.logRuns == 3);
        refused(with("\"keep_alive\"", "\"keep_awake\""));
        refused(with("\"infinix\"", "\"Infinix\""));
        refused(with("[\"clean\", \"swip\"]", "[]"));
        refused(with("\"system_stop_wait_s\": 3", "\"system_stop_wait_s\": 0"));
        refused(with("\"system_stop_wait_s\": 3", "\"system_stop_wait_s\": 3600"));
        refused(with("\"log_runs\": 3", "\"log_runs\": 0"));
        refused(with("\"auto_resume_max\": 3", "\"auto_resume_max\": \"3\""));
    }

    /** Catches the numbers of reading a song gone, or a source shorter than the songs it may hold. */
    @Test
    public void songsTable() {
        Tuning.Songs s = Support.tuning().songs;
        assertTrue(s.maxSourceSeconds >= Support.songSettings().maxSeconds && s.decoderStallMs >= 1000 && s.freeMarginBytes > 0);
        refused(with("\"songs\"", "\"song\""));
        refused(with("\"max_source_s\": 1200", "\"max_source_s\": 0"));
    }

    /**
     * Catches a heat table that would hide a mistake: no table, a battery list out of order or of another length than its
     * shares, a share that rises with the heat, a share over 100, text for a number.
     */
    @Test
    public void brokenHeatTable() {
        refused(with("\"heat\"", "\"warmth\""));
        refused(with("[40, 43, 45, 47]", "[43, 40, 45, 47]"));
        refused(with("[40, 43, 45, 47]", "[40, 43, 45]"));
        refused(with("[75, 50, 25, 0]", "[50, 75, 25, 0]"));
        refused(with("[100, 100, 100, 50, 0, 0, 0]", "[100, 100, 100, 50, 120, 0, 0]"));
        refused(with("[100, 100, 100, 50, 0, 0, 0]", "[100, 100, 100, 50, \"0\", 0, 0]"));
        refused(with("\"step_up_hold_s\": 30", "\"step_up_hold_s\": 3000"));
    }

    /**
     * B367: the brands whose phones install the app's own update through Android's installer are data (lower case; the
     * match is on the brand and the manufacturer): the list is there, and a list that would hide a mistake is refused.
     */
    @Test
    public void byHandBrands() {
        java.util.List<String> brands = Support.tuning().selfInstallByHandBrands;
        assertTrue(brands.contains("xiaomi") && brands.contains("redmi") && brands.contains("poco"));
        assertFalse("a stock phone keeps the silent path", brands.contains("samsung") || brands.contains("google"));
        refused(with("\"self_install_by_hand_brands\"", "\"self_install_brands\""));
        refused(with("\"redmi\", \"poco\"]", "\"Redmi\", \"poco\"]"));
        refused(with("\"redmi\", \"poco\"]", "\"redmi\", 7]"));
        refused(with("\"self_install_by_hand_brands\": [\"xiaomi\", \"redmi\", \"poco\"]", "\"self_install_by_hand_brands\": \"xiaomi\""));
    }
}
