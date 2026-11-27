package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.HomeModel.Action;
import static io.github.popzol.heavenfall.HomeModel.Library;
import static io.github.popzol.heavenfall.HomeModel.Source;
import static io.github.popzol.heavenfall.Support.sha;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import io.github.popzol.heavenfall.HomePresenter.Command;
import io.github.popzol.heavenfall.UpdateCost.Build;

/** A21: skipping an update, and the cost of an update said before it starts. */
public class SkipUpdateTest {
    private static final long MB = 1L << 20;
    private static final long GB = 1L << 30;
    private static final String LIB = "1111111122222222";
    private final HomeModel model = Support.model();
    private final Tuning tuning = Support.tuning();

    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    /** 0.2.3 installed, its library built by tools "tools-7" with objects key "aaaaaaaa11111111", full build 30 min. */
    private static Installed installed() {
        return new Installed("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('b'), LIB, sha('b'),
                Support.LIBRARY_FILE, "aaaaaaaa11111111", 1800);
    }

    private static HomeModel.Input good() {
        HomeModel.Input in = new HomeModel.Input();
        in.game = Source.GOOD;
        in.update = Source.GOOD;
        in.installed = installed();
        in.library = Library.GOOD;
        in.appVersion = "1.0.0";
        in.latestApp = "v1.0.0";
        in.latestMod = "v0.2.3";
        in.freeBytes = 50 * GB;
        in.memoryInAllMb = 6000;
        in.batteryPercent = 80;
        in.objectCacheBytes = 300 * MB;
        return in;
    }

    private static BuildInfo info(String id, String key) {
        BuildInfo b = BuildInfo.parse("{\"library_id\": \"" + id + "\", \"objects_key\": \"" + key + "\"}");
        assertNotNull(b);
        return b;
    }

    private HomeModel.Output run(HomeModel.Input in) {
        return model.compute(in);
    }

    // ---- offered, skipped, newer, again

    /** The update is offered with a Skip button, and the cost beside it. */
    @Test
    public void offeredWithASkipButton() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        HomeModel.Output out = run(in);
        assertEquals(Action.UPDATE, out.action);
        assertNotNull(out.skipRecord);
        assertNotNull(out.cost);
        HomePresenter.Screen screen = HomePresenter.present(out, in, JobProgress.IDLE, true, false);
        assertNotNull(screen.skip);
        assertEquals("hf_btn_skip_update", screen.skip.label.key);
        assertEquals(Command.SKIP_UPDATE, screen.skip.press());
        assertFalse(screen.cost.isEmpty());
    }

    /** Skipping: Home goes back to Play, that release is not offered again, and it says so. */
    @Test
    public void skippedGoesBackToPlay() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.latestApp = "v1.0.1";
        HomeModel.Output offered = run(in);
        in.skipped = offered.skipRecord;
        HomeModel.Output out = run(in);
        assertEquals(Action.PLAY, out.action);
        assertNull(out.skipRecord);
        assertNull(HomePresenter.present(out, in, JobProgress.IDLE, true, false).skip);
        boolean said = false;
        for (Text n : out.notes) said |= n.key.equals("hf_note_skipped") && n.args.get(0).equals("0.3");
        assertTrue("a note says which update was skipped", said);
    }

    /** The record holds the app and the mod as offered together. */
    @Test
    public void theRecordHoldsWhatWasOffered() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.latestApp = "v1.0.1";
        Skipped s = run(in).skipRecord;
        assertEquals("v1.0.1", s.app);
        assertEquals("v0.3.0", s.mod);
        assertFalse(s.xx);
        in.latestApp = "v1.0.0";   // only the mod
        s = run(in).skipRecord;
        assertNull(s.app);
        assertEquals("v0.3.0", s.mod);
    }

    /** A newer release after a skip is offered (the whole update, with the skipped part). */
    @Test
    public void aNewerReleaseAfterASkipIsOffered() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.latestApp = "v1.0.1";
        in.skipped = run(in).skipRecord;
        assertEquals(Action.PLAY, run(in).action);
        in.latestMod = "v0.3.1";
        HomeModel.Output newerMod = run(in);
        assertEquals(Action.UPDATE, newerMod.action);
        assertEquals("0.3.1", newerMod.targetVersion);
        in.latestMod = "v0.3.0";
        in.latestApp = "v1.0.2";
        assertEquals("a newer app is a newer update", Action.UPDATE, run(in).action);
        in.latestApp = "v1.0.1";
        in.latestMod = "v0.3.0";
        assertEquals(Action.PLAY, run(in).action);
    }

    /** A skipped mod does not hide an app update that was not part of it, and the other way round. */
    @Test
    public void aPartTheRecordDoesNotHoldIsOffered() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.skipped = run(in).skipRecord;   // the mod only
        in.latestApp = "v1.0.1";
        assertEquals(Action.UPDATE, run(in).action);
    }

    /** More > Check for updates deletes the record: the skipped update is offered again. */
    @Test
    public void checkAgainOffersTheSkippedOne() throws IOException {
        File file = new File(tmp.getRoot(), Skipped.FILE);
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        Skipped.write(file, run(in).skipRecord);
        in.skipped = Skipped.read(file);
        assertEquals(Action.PLAY, run(in).action);
        assertTrue(Skipped.clear(file));
        in.skipped = Skipped.read(file);
        assertNull(in.skipped);
        assertEquals(Action.UPDATE, run(in).action);
        assertTrue("clearing what is not there is fine", Skipped.clear(file));
        assertTrue(run(in).more.contains(HomeModel.More.CHECK_UPDATES));
    }

    /** Check for updates is a More entry that works when no job runs (also with nothing installed), and does what it says. */
    @Test
    public void checkForUpdatesIsAMoreEntry() {
        HomeModel.Input in = good();
        MorePresenter.Row row = null;
        for (MorePresenter.Row r : MorePresenter.rows(run(in))) {
            if (r.entry == HomeModel.More.CHECK_UPDATES) row = r;
        }
        assertNotNull(row);
        assertTrue(row.enabled);
        assertEquals(MorePresenter.Command.CHECK_UPDATES, row.press());
        in.installed = null;
        assertTrue(run(in).more.contains(HomeModel.More.CHECK_UPDATES));
        in.job = HomeModel.Job.RUNNING;
        assertFalse(run(in).more.contains(HomeModel.More.CHECK_UPDATES));
    }

    /** MH XX arriving is skipped as part of the update and comes back with a newer mod release. */
    @Test
    public void xxIsPartOfTheSkippedUpdate() {
        HomeModel.Input in = good();
        in.xx = Source.GOOD;
        in.releaseHasXxSet = true;
        HomeModel.Output offered = run(in);
        assertEquals(Action.UPDATE, offered.action);
        assertTrue(offered.skipRecord.xx);
        in.skipped = offered.skipRecord;
        assertEquals(Action.PLAY, run(in).action);
        in.latestMod = "v0.2.4";
        assertEquals(Action.UPDATE, run(in).action);
    }

    // ---- never into nothing playable

    /** With no good library nothing is skipped: no button, and an old record changes nothing (Build/Install stay). */
    @Test
    public void noSkipIntoNothingPlayable() {
        for (Library bad : new Library[] {Library.NONE, Library.UNKNOWN, Library.OTHER_TOOLS, Library.OTHER_MOD}) {
            HomeModel.Input in = good();
            in.latestMod = "v0.3.0";
            in.skipped = run(in).skipRecord;
            in.library = bad;
            HomeModel.Output out = run(in);
            assertEquals(bad.name(), Action.UPDATE, out.action);
            assertNull(bad.name(), out.skipRecord);
            assertNull(bad.name(), HomePresenter.present(out, in, JobProgress.IDLE, true, false).skip);
            assertFalse(bad.name(), out.canPlay);
        }
        HomeModel.Input in = good();
        in.library = Library.NONE;   // nothing newer: Build, nothing to skip
        in.skipped = new Skipped("v9", "v9", false);
        assertEquals(Action.BUILD, run(in).action);
        in.installed = null;
        assertEquals(Action.INSTALL, run(in).action);
    }

    /** The mod being changed outside the app (Reinstall) is not an update to skip. */
    @Test
    public void reinstallIsNotSkippable() {
        HomeModel.Input in = good();
        in.modCode = HomeModel.ModCode.CHANGED;
        in.latestMod = "v0.3.0";
        HomeModel.Output out = run(in);
        assertEquals(Action.REINSTALL, out.action);
        assertNull(out.skipRecord);
    }

    /** The skip record is a record like the others: whole or not at all, read back as none when damaged. */
    @Test
    public void theRecordIsWrittenLikeTheOthers() throws IOException {
        File file = new File(tmp.getRoot(), "heavenfall/" + Skipped.FILE);
        Skipped.write(file, new Skipped("v1.0.1", "v0.3.0", true));
        assertEquals(1, file.getParentFile().list().length);   // (no temporary file left)
        Skipped back = Skipped.read(file);
        assertEquals("v1.0.1", back.app);
        assertEquals("v0.3.0", back.mod);
        assertTrue(back.xx);
        for (String bad : new String[] {"", "{", "[]", "{\"format\":2,\"mod\":\"v1\"}", "{\"format\":1}",
                "{\"format\":1,\"mod\":\"vv\"}"}) {
            assertNull(bad, Skipped.tryParse(bad));
        }
        assertNull(Skipped.read(new File(tmp.getRoot(), "none.json")));
    }

    // ---- the cost

    private UpdateCost cost(HomeModel.Input in) {
        HomeModel.Output out = run(in);
        assertEquals(Action.UPDATE, out.action);
        return out.cost;
    }

    /** An app release with the same library id as the installed one builds nothing. */
    @Test
    public void sameIdBuildsNothing() {
        HomeModel.Input in = good();
        in.latestApp = "v1.0.1";
        in.appBytes = 20 * MB;
        in.latestAppBuild = info(LIB, "aaaaaaaa11111111");
        UpdateCost c = cost(in);
        assertEquals(Build.NONE, c.build);
        assertTrue(c.replacesApp);
        assertEquals(20 * MB, c.downloadBytes);
        assertFalse(c.heavy());
        assertTrue(c.reasons().isEmpty());
        assertEquals("hf_cost_download", c.lines().get(0).key);
        assertEquals("20", c.lines().get(0).args.get(0));
        assertEquals("hf_cost_build_none", c.lines().get(1).key);
        assertEquals("hf_cost_app", c.lines().get(2).key);
    }

    /** Another id with the same objects' key: a part. */
    @Test
    public void anotherIdWithTheSameKeyIsAPart() {
        HomeModel.Input in = good();
        in.latestApp = "v1.0.1";
        in.latestAppBuild = info("bbbbbbbbbbbbbbbb", "aaaaaaaa11111111");
        UpdateCost c = cost(in);
        assertEquals(Build.PART, c.build);
        assertFalse(c.heavy());
        assertEquals("hf_cost_build_part", c.lines().get(0).key);
    }

    /** Another key: all of the code from zero, with this phone's last full build's minutes, and a reason to skip. */
    @Test
    public void anotherKeyIsFromZeroWithThisPhonesMinutes() {
        HomeModel.Input in = good();
        in.latestApp = "v1.0.1";
        in.latestAppBuild = info("bbbbbbbbbbbbbbbb", "cccccccc22222222");
        UpdateCost c = cost(in);
        assertEquals(Build.ALL, c.build);
        assertEquals(30, c.minutes);   // (1800 s recorded in installed.json)
        assertTrue(c.heavy());
        Text all = c.lines().get(c.lines().size() - 2);
        assertEquals("hf_cost_build_all", all.key);
        assertEquals("30", all.args.get(0));
        assertEquals("hf_skip_reason_all", c.reasons().get(0).key);
        assertEquals("30", c.reasons().get(0).args.get(0));
        HomeModel.Output out = run(in);
        assertEquals("the reason is on the screen", c.reasons(),
                HomePresenter.present(out, in, JobProgress.IDLE, true, false).skipReasons);
    }

    /** With no full build recorded, the tuning's expected seconds say how long. */
    @Test
    public void withoutARecordedBuildTheTuningSays() {
        HomeModel.Input in = good();
        in.installed = new Installed("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('b'), LIB, sha('b'),
                Support.LIBRARY_FILE, "aaaaaaaa11111111", 0);
        in.latestApp = "v1.0.1";
        in.latestAppBuild = info("bbbbbbbbbbbbbbbb", "cccccccc22222222");
        assertEquals((tuning.buildSeconds + 59) / 60, cost(in).minutes);
    }

    /** A release without the build file (1.0.0, 1.0.1) counts as a part; so does an installed library without a key. */
    @Test
    public void aReleaseThatSaysNothingIsAPart() {
        HomeModel.Input in = good();
        in.latestApp = "v1.0.1";
        assertEquals(Build.PART, cost(in).build);
        in.latestAppBuild = info("bbbbbbbbbbbbbbbb", "cccccccc22222222");
        in.installed = Support.installed("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), LIB, sha('b'));
        assertEquals("no key recorded: nothing says from zero", Build.PART, cost(in).build);
    }

    /** A mod release: its code digest against the installed one; unknown until downloaded says "may". */
    @Test
    public void aModReleaseByItsCodeDigest() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.setBytes = 30 * MB;
        in.sharedBytes = 5 * MB;
        UpdateCost unknown = cost(in);
        assertEquals(Build.MAYBE_PART, unknown.build);
        assertEquals(35 * MB, unknown.downloadBytes);
        assertFalse(unknown.replacesApp);
        assertEquals("hf_cost_build_maybe", unknown.lines().get(1).key);
        in.latestModCodeSha256 = sha('b');   // the installed mod's code
        assertEquals(Build.NONE, cost(in).build);
        in.latestModCodeSha256 = sha('c');
        assertEquals(Build.PART, cost(in).build);
        assertFalse(cost(in).heavy());
    }

    /** The set with MH XX is the download when MH XX is in use or just came. */
    @Test
    public void theSetOnOfferIsTheOneThePlayerGets() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.setBytes = 30 * MB;
        in.setXxBytes = 60 * MB;
        assertEquals(30 * MB, cost(in).downloadBytes);
        in.xx = Source.GOOD;
        in.releaseHasXxSet = true;
        assertEquals("MH XX just came", 60 * MB, cost(in).downloadBytes);
    }

    /** A big download is a reason to skip too (the tuning's size). */
    @Test
    public void aBigDownloadIsAReason() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.latestModCodeSha256 = sha('b');
        in.setBytes = (tuning.bigDownloadMb + 1) * MB;
        UpdateCost c = cost(in);
        assertTrue(c.bigDownload && c.heavy());
        assertEquals("hf_skip_reason_big", c.reasons().get(0).key);
        in.setBytes = (tuning.bigDownloadMb - 1) * MB;
        assertFalse(cost(in).heavy());
    }

    /** A library that is not good is built whatever is skipped: from zero when the phone keeps no objects. */
    @Test
    public void aLibraryNotGoodIsBuiltWhateverTheUpdate() {
        HomeModel.Input in = good();
        in.latestMod = "v0.3.0";
        in.library = Library.OTHER_MOD;
        assertEquals(Build.PART, cost(in).build);
        in.objectCacheBytes = 0;
        assertEquals(Build.ALL, cost(in).build);
        in.objectCacheBytes = 300 * MB;
        in.latestApp = "v1.0.1";
        in.latestAppBuild = info("bbbbbbbbbbbbbbbb", "cccccccc22222222");
        assertEquals("the objects kept are of another key", Build.ALL, cost(in).build);
    }

    /** Every text the cost and the skip say exists in both languages with the arguments the code passes. */
    @Test
    public void theTextsTakeTheArgumentsTheyAreGiven() {
        String[][] texts = {{"hf_cost_download", "1"}, {"hf_cost_build_none", "0"}, {"hf_cost_build_part", "0"},
                {"hf_cost_build_maybe", "0"}, {"hf_cost_build_all", "1"}, {"hf_cost_app", "0"},
                {"hf_skip_reason_all", "1"}, {"hf_skip_reason_big", "1"}, {"hf_note_skipped", "1"},
                {"hf_btn_skip_update", "0"}, {"hf_more_check_updates", "0"}};
        for (String file : new String[] {"src/main/res/values/strings_heavenfall.xml",
                "src/main/res/values-es/strings_heavenfall.xml"}) {
            String xml = Support.read(file);
            for (String[] t : texts) {
                java.util.regex.Matcher m = java.util.regex.Pattern.compile("<string name=\"" + t[0] + "\">([^<]*)</string>")
                        .matcher(xml);
                assertTrue(file + " lacks " + t[0], m.find());
                java.util.regex.Matcher p = java.util.regex.Pattern.compile("%\\d+\\$[sd]").matcher(m.group(1));
                int n = 0;
                while (p.find()) n++;
                assertEquals(file + " " + t[0], Integer.parseInt(t[1]), n);
            }
        }
    }

    // ---- the pieces

    /** The time of a build is remembered only when it compiled most of the units. */
    @Test
    public void aFullBuildIsRemembered() {
        assertEquals(1800, FullBuild.seconds(1700, 41, 1_800_000, 80));
        assertEquals("most came from the cache", 0, FullBuild.seconds(100, 1600, 90_000, 80));
        assertEquals("a build that did not say", 0, FullBuild.seconds(-1, -1, 90_000, 80));
        assertEquals(0, FullBuild.seconds(0, 1700, 90_000, 80));
        Installed i = installed().withLibrary("tools-8", sha('c'), Support.LIBRARY_FILE, "dddddddd33333333", 0);
        assertEquals("a build that compiled little keeps the last full build's time", 1800, i.fullBuildSeconds);
        assertEquals("dddddddd33333333", i.libraryKey);
        assertEquals(900, i.withLibrary("tools-8", sha('c'), Support.LIBRARY_FILE, "dddddddd33333333", 900).fullBuildSeconds);
    }

    /** The key and the time survive the record on disk; a broken hint never makes the mod "not installed". */
    @Test
    public void theRecordKeepsTheKeyAndTheTime() {
        Installed back = Installed.parse(installed().toJson());
        assertEquals("aaaaaaaa11111111", back.libraryKey);
        assertEquals(1800, back.fullBuildSeconds);
        assertEquals("a new mod keeps them", "aaaaaaaa11111111",
                back.applied("0.3", "s", sha('a'), false, sha('b'), sha('b')).libraryKey);
        String broken = installed().toJson().replace("aaaaaaaa11111111", "NOT HEX").replace("\"full_build_s\":1800",
                "\"full_build_s\":\"soon\"");
        Installed lenient = Installed.parse(broken);
        assertEquals("", lenient.libraryKey);
        assertEquals(0, lenient.fullBuildSeconds);
        Installed old = Installed.parse(Support.installed("beta", "0.2.3", "s", sha('a'), false, sha('b'), LIB, sha('b')).toJson());
        assertEquals("a record from before the key", "", old.libraryKey);
    }
}
