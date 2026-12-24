package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.Support.sha;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

import org.json.JSONObject;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * The European game beside the American one (E3): the region in the installed record, the editions table's titles, the
 * plan and Home's rules for a game that changed region, and the job's own record. The American path stays as it was:
 * a record, a job or a table without a region is the American one.
 */
public class EuropeanGameTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private final HomeModel model = new HomeModel(Support.tuning(), Support.buildNeeds());

    private static Installed installed(String region) {
        return new Installed("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('b'), "tools-7", sha('b'),
                new LibraryFile(sha('f'), 120, 7), "", 0, "", region);
    }

    // ---- the regions

    @Test
    public void regionsKnowTheirTitles() {
        assertEquals("0004000000126300", Regions.titleOf(Regions.USA));
        assertEquals("0004000E00126300", Regions.updateTitleOf(Regions.USA));
        assertEquals("0004000000126100", Regions.titleOf(Regions.EUR));
        assertEquals("0004000E00126100", Regions.updateTitleOf(Regions.EUR));
        assertEquals("00126300", Regions.saveTitleOf(Regions.USA));
        assertEquals("00126100", Regions.saveTitleOf(Regions.EUR));
        assertEquals("00001263", Regions.extdataOf(Regions.USA));
        assertEquals("00001261", Regions.extdataOf(Regions.EUR));
        assertEquals(Regions.EUR, Regions.ofTitle("0004000e00126100"));
        assertEquals(Regions.USA, Regions.ofTitle("0004000000126300"));
        assertNull(Regions.ofTitle("000400000011D700"));
        assertEquals(Regions.USA, Regions.orUsa(null));
        assertEquals(Regions.USA, Regions.orUsa("jpn"));
        assertEquals(Regions.EUR, Regions.orUsa("eur"));
    }

    /**
     * Catches a save imported before the first Play going into the American game's place (B508 on the phone): the game's
     * small files are made only by Play, so until then they are missing, or the other region's after a change of region.
     */
    @Test
    public void theSavesGameIsTheInstalledOneThenTheFoldersThenTheLastPlayed() {
        assertEquals("00126100", Regions.saveTitleFor(Regions.EUR, null, null, null));
        assertEquals("the last game played is of the region before", "00126100",
                Regions.saveTitleFor(Regions.EUR, null, "00126300", "00126300"));
        assertEquals("nothing installed yet: the game in the folder", "00126100",
                Regions.saveTitleFor(null, Regions.EUR, null, null));
        assertEquals("00126100", Regions.saveTitleFor(null, null, "00126100", "00126300"));
        assertEquals("00126100", Regions.saveTitleFor(null, null, null, "00126100"));
        assertEquals("00126300", Regions.saveTitleFor(null, null, null, null));
    }

    /** Catches a mod with a folder for each region brought in with the other region's files. */
    @Test
    public void aModsFolderOfTheGamesOwnRegionComesFirst() {
        String[] eur = {"0004000000126100", "0004000e00126100", "0004000000126300", "0004000E00126300", "extras", "000400000011D700"};
        String[] usa = {"0004000000126300", "0004000E00126300", "0004000000126100", "0004000E00126100", "extras", "000400000011D700"};
        for (int i = 1; i < eur.length; i++) {
            assertTrue(eur[i], Regions.modFolderRank(eur[i - 1], Regions.EUR) < Regions.modFolderRank(eur[i], Regions.EUR));
            assertTrue(usa[i], Regions.modFolderRank(usa[i - 1], Regions.USA) < Regions.modFolderRank(usa[i], Regions.USA));
        }
    }

    // ---- installed.json

    /** A record written before the European game has no region: it is the American one, and nothing else changes. */
    @Test
    public void aRecordWithoutRegionIsAmerican() throws Exception {
        Installed written = Installed.parse(installed(Regions.USA).toJson());
        JSONObject o = new JSONObject(installed(Regions.USA).toJson());
        assertEquals("the writer always writes it", "usa", o.getString("region"));
        o.remove("region");
        Installed old = Installed.parse(o.toString());
        assertEquals(Regions.USA, old.region);
        assertEquals(written.toJson(), old.toJson());
        assertEquals(Regions.USA, Installed.fresh("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('c')).region);
    }

    @Test
    public void theEuropeanRegionRoundTrips() {
        Installed back = Installed.parse(installed(Regions.EUR).toJson());
        assertEquals(Regions.EUR, back.region);
        assertTrue(back.hasLibrary());
        assertEquals(installed(Regions.EUR).toJson(), back.toJson());
    }

    /** A region the app does not play is refused, never read as the American one (its mod would be mounted for the wrong game). */
    @Test
    public void anUnknownRegionIsNotAnInstalledMod() throws Exception {
        for (String bad : new String[] {"jpn", "", "USA", "europe"}) {
            JSONObject o = new JSONObject(installed(Regions.USA).toJson());
            o.put("region", bad);
            assertNull(bad, Installed.tryParse(o.toString()));
        }
        JSONObject o = new JSONObject(installed(Regions.USA).toJson());
        o.put("region", 7);
        assertNull(Installed.tryParse(o.toString()));
    }

    /** The same region keeps the library's record; another region drops it (the library of the other game's code is no good). */
    @Test
    public void aMadeAgainRecordOfAnotherRegionHasNoLibrary() {
        Installed usa = installed(Regions.USA);
        Installed same = usa.applied("0.3", "s2.hfpatch", sha('d'), false, sha('e'), sha('9'), "", Regions.USA);
        assertTrue(same.hasLibrary());
        assertEquals(Regions.USA, same.region);

        Installed eur = usa.applied("0.3", "e.hfpatch", sha('d'), true, sha('e'), sha('9'), "HUD80", Regions.EUR);
        assertEquals(Regions.EUR, eur.region);
        assertEquals("e.hfpatch", eur.setName);
        assertTrue(eur.withXx);
        assertEquals("HUD80", eur.variant);
        assertFalse("the American game's library is not the European game's", eur.hasLibrary());
        assertEquals(HomeModel.Library.NONE, eur.libraryState(false, null, "tools-7", false));
        assertEquals(HomeModel.Library.UNKNOWN, eur.libraryState(true, "tools-7", "tools-7", true));
        // and the record is still one the app reads back
        assertEquals(Regions.EUR, Installed.parse(eur.toJson()).region);
        // a library built for the European mod keeps its region
        Installed built = eur.withLibrary("tools-7", sha('9'), new LibraryFile(sha('f'), 1, 2));
        assertEquals(Regions.EUR, built.region);
        assertEquals(Regions.EUR, Installed.fresh("beta", "0.3", "e.hfpatch", sha('d'), false, sha('e'), sha('9'), "",
                Regions.EUR).region);
    }

    // ---- editions.json

    private static final String TABLE = "{\"format\": 1, \"app\": {\"repository\": \"popzol/Heavenfall-Ports-recomp\", "
            + "\"apk\": \"Heavenfall-android.apk\", \"release_file\": \"Heavenfall-android-release.json\"}, "
            + "\"editions\": [{\"id\": \"heavenfall_beta\", \"name\": \"Heavenfall Beta\", "
            + "\"repository\": \"popzol/4u-heavenfall-mod-beta\", \"title\": \"0004000000126300\", "
            + "\"update_title\": \"0004000E00126300\", "
            + "TITLES"
            + "\"sets\": {\"usa\": \"HeavenfallBeta-android-USA.hfpatch\", \"usa_xx\": \"HeavenfallBeta-android-USA-XX.hfpatch\", "
            + "\"usa.HUD80\": \"HeavenfallBeta-android-USA-HUD80.hfpatch\", "
            + "\"eur\": \"HeavenfallBeta-android-EUR.hfpatch\", \"eur_xx\": \"HeavenfallBeta-android-EUR-XX.hfpatch\", "
            + "\"eur.HUD80\": \"HeavenfallBeta-android-EUR-HUD80.hfpatch\"}, "
            + "\"shared_file\": \"HeavenfallBeta-3ds-shared.hfpack\", \"release_file\": \"HeavenfallBeta-android-release.json\"}]}";

    private static final String TITLES = "\"titles\": {\"usa\": {\"title\": \"0004000000126300\", "
            + "\"update_title\": \"0004000E00126300\"}, \"eur\": {\"title\": \"0004000000126100\", "
            + "\"update_title\": \"0004000e00126100\"}}, ";

    private static Editions.Edition table(String titles) {
        return Editions.parse(TABLE.replace("TITLES", titles)).first();
    }

    /** The table's titles per region, the European sets by the same rule as the American ones. */
    @Test
    public void theTableNamesEachRegionsTitlesAndSets() {
        Editions.Edition e = table(TITLES);
        assertEquals("0004000000126300", e.titleOf(Regions.USA));
        assertEquals("0004000E00126300", e.updateTitleOf(Regions.USA));
        assertEquals("0004000000126100", e.titleOf(Regions.EUR));
        assertEquals("the case is the table's normal form", "0004000E00126100", e.updateTitleOf(Regions.EUR));
        assertEquals("the edition's own title is still the American one, for the apps already released",
                "0004000000126300", e.title);
        assertEquals("HeavenfallBeta-android-EUR.hfpatch", e.setName("eur", false));
        assertEquals("HeavenfallBeta-android-EUR-XX.hfpatch", e.setName("eur", true));
        assertEquals("HeavenfallBeta-android-EUR-HUD80.hfpatch", e.setName("eur", false, "HUD80"));
        assertEquals("HeavenfallBeta-android-USA-HUD80.hfpatch", e.setName("usa", false, "HUD80"));
        assertNull(e.setName("eur", true, "HUD80"));
        assertEquals(Arrays.asList(Regions.USA, Regions.EUR), e.regions());
        assertTrue(e.wantedNames().contains("HeavenfallBeta-android-EUR-HUD80.hfpatch"));
    }

    /** A table without "titles" (the one of the apps already released) reads as before: the American titles, the app's own for Europe. */
    @Test
    public void aTableWithoutTitlesStillReads() {
        Editions.Edition e = table("");
        assertEquals("0004000000126300", e.titleOf(Regions.USA));
        assertEquals("0004000E00126300", e.updateTitleOf(Regions.USA));
        assertEquals("0004000000126100", e.titleOf(Regions.EUR));
        assertEquals("0004000E00126100", e.updateTitleOf(Regions.EUR));
    }

    @Test
    public void brokenTitlesAreRefused() {
        String[] bad = {
            "\"titles\": [], ",
            "\"titles\": {\"usa\": 7}, ",
            "\"titles\": {\"jpn\": {\"title\": \"0004000000126300\", \"update_title\": \"0004000E00126300\"}}, ",
            "\"titles\": {\"eur\": {\"title\": \"00126100\", \"update_title\": \"0004000E00126100\"}}, ",
            "\"titles\": {\"eur\": {\"title\": \"0004000000126100\"}}, ",
        };
        for (String titles : bad) {
            try {
                table(titles);
                fail("must be refused: " + titles);
            } catch (Editions.InvalidException expected) {
                // named refusal
            }
        }
    }

    // ---- the plan

    private static UpdatePlan.Input planInput() {
        UpdatePlan.Input in = new UpdatePlan.Input();
        in.appVersion = "1.0.0";
        in.installed = installed(Regions.USA);
        in.latestMod = "v0.2.3";
        in.setAsset = asset("HeavenfallBeta-android-EUR.hfpatch");
        in.setNamesShared = false;
        return in;
    }

    private static ReleaseRules.Asset asset(String name) {
        String repo = Support.REPO;
        ReleaseRules.Result r = ReleaseRules.parse(Support.release("v0.2.3", Support.goodAsset(repo, "v0.2.3", name, 1000, 'e')),
                repo, Arrays.asList(name));
        assertTrue(r.ok());
        return r.release.asset(name);
    }

    /** The mod installed for one region is made again when the game is the other region's, even at the latest version. */
    @Test
    public void aGameOfAnotherRegionMakesTheModAgainAndRebuilds() {
        UpdatePlan.Input in = planInput();
        assertEquals("the same region, the same version: nothing to do (the American path)", UpdatePlan.Status.UP_TO_DATE,
                UpdatePlan.make("beta", in, Support.tuning()).status);
        in.region = Regions.EUR;
        UpdatePlan p = UpdatePlan.make("beta", in, Support.tuning());
        assertEquals(UpdatePlan.Status.STEPS, p.status);
        assertTrue(p.has(UpdatePlan.StepKind.SET));
        assertTrue(p.has(UpdatePlan.StepKind.APPLY));
        assertTrue("the library is built again", p.has(UpdatePlan.StepKind.BUILD));
        in.installed = installed(Regions.EUR);
        assertEquals(UpdatePlan.Status.UP_TO_DATE, UpdatePlan.make("beta", in, Support.tuning()).status);
    }

    // ---- Home

    private static HomeModel.Input good(String installedRegion, String gameRegion) {
        HomeModel.Input in = new HomeModel.Input();
        in.game = HomeModel.Source.GOOD;
        in.update = HomeModel.Source.GOOD;
        in.installed = installed(installedRegion);
        in.region = gameRegion;
        in.library = HomeModel.Library.GOOD;
        in.appVersion = "1.0.0";
        in.latestApp = "v1.0.0";
        in.latestMod = "v0.2.3";
        in.freeBytes = 50L << 30;
        in.memoryInAllMb = 6000;
        in.batteryPercent = 80;
        return in;
    }

    /** The American path: a good American mod with the American game plays, as before. */
    @Test
    public void theAmericanGamePlaysAsBefore() {
        HomeModel.Output out = model.compute(good(Regions.USA, Regions.USA));
        assertEquals(HomeModel.Action.PLAY, out.action);
        assertTrue(out.canPlay);
        out = model.compute(good(Regions.EUR, Regions.EUR));
        assertEquals("the European mod with the European game plays too", HomeModel.Action.PLAY, out.action);
    }

    /** A game of the other region: its own button and state, no Play (the installed mod is for the other game). */
    @Test
    public void aGameOfAnotherRegionOffersToMakeTheModAgain() {
        HomeModel.Output out = model.compute(good(Regions.USA, Regions.EUR));
        assertEquals(HomeModel.Action.CHANGE_REGION, out.action);
        assertEquals("hf_btn_change_region", out.button.key);
        assertEquals("hf_state_region_eur", out.state.key);
        assertTrue(out.enabled);
        assertFalse("Play would start the other game's mod", out.canPlay);
        assertTrue(out.includesBuild);

        out = model.compute(good(Regions.EUR, Regions.USA));
        assertEquals(HomeModel.Action.CHANGE_REGION, out.action);
        assertEquals("hf_state_region_usa", out.state.key);
    }

    /** What is wrong with the files comes first: a mixed pair (the update refused) never reaches the region change. */
    @Test
    public void aMixedPairIsASetupProblemNotARegionChange() {
        HomeModel.Input in = good(Regions.USA, Regions.EUR);
        in.update = HomeModel.Source.WRONG_REGION;
        HomeModel.Output out = model.compute(in);
        assertEquals(HomeModel.Action.SET_UP, out.action);
        assertEquals("hf_problem_update_region", out.state.key);
    }

    /** The change needs the network like an install (the sets come from the release). */
    @Test
    public void theRegionChangeNeedsTheReleaseAndTheRoom() {
        HomeModel.Input in = good(Regions.USA, Regions.EUR);
        in.latestMod = null;
        HomeModel.Output out = model.compute(in);
        assertEquals(HomeModel.Action.CHANGE_REGION, out.action);
        assertFalse(out.enabled);
        in = good(Regions.USA, Regions.EUR);
        in.freeBytes = 1;
        assertFalse(model.compute(in).enabled);
    }

    @Test
    public void theRegionChangeStartsAJobWithMhXxWhenItsDumpIsGood() {
        HomeModel.Input in = good(Regions.USA, Regions.EUR);
        in.xx = HomeModel.Source.GOOD;
        StartChoice c = StartChoice.forAction(HomeModel.Action.CHANGE_REGION, in);
        assertTrue(c.xx);
        assertFalse(c.forceMod);
        in.xx = HomeModel.Source.MISSING;
        assertFalse(StartChoice.forAction(HomeModel.Action.CHANGE_REGION, in).xx);
        assertEquals(HomePresenter.startsJob(HomeModel.Action.CHANGE_REGION), true);
    }

    // ---- the job's record

    private JobPaths paths() throws IOException {
        File home = tmp.newFolder("private");
        File folder = tmp.newFolder("games");
        File game = new File(folder, "g.3ds"), update = new File(folder, "u.cia");
        Files.write(game.toPath(), "g".getBytes(StandardCharsets.UTF_8));
        Files.write(update.toPath(), "u".getBytes(StandardCharsets.UTF_8));
        return new JobPaths(new JobPaths.Places(new File(home, "downloads"), new File(home, "staging"), new File(home, "mod"),
                new File(home, "installed.json"), new File(home, "resume.json"), new File(home, "job.json"),
                new File(home, "lib")), game, update, null);
    }

    /** A job of the American game is written as it was (no region key); a European one keeps its region through a restart. */
    @Test
    public void theJobKeepsItsRegion() throws Exception {
        JobPaths paths = paths();
        UpdateRequest usa = new UpdateRequest("heavenfall_beta", paths, "1.0.0", false, false, false, 0, "");
        assertEquals(Regions.USA, usa.region);
        assertFalse("an American job.json is byte for byte what it was", usa.toJson().contains("region"));
        UpdateRequest eur = new UpdateRequest("heavenfall_beta", paths, "1.0.0", true, false, false, 0, "HUD80", Regions.EUR);
        assertTrue(new JSONObject(eur.toJson()).getString("region").equals("eur"));
        File folder = paths.gameDump.getParentFile();
        UpdateRequest back = UpdateRequest.tryParse(eur.toJson(), paths.places, folder);
        assertNotNull(back);
        assertEquals(Regions.EUR, back.region);
        assertEquals("HUD80", back.variant);
        assertEquals("the region goes on after the app replaced itself", Regions.EUR, back.resumed(null, "1.0.1").region);
        assertEquals(Regions.USA, UpdateRequest.tryParse(usa.toJson(), paths.places, folder).region);
        // a region the app does not play is no job
        JSONObject o = new JSONObject(eur.toJson());
        o.put("region", "jpn");
        assertNull(UpdateRequest.tryParse(o.toString(), paths.places, folder));
        try {
            new UpdateRequest("heavenfall_beta", paths, "1.0.0", false, false, false, 0, "", "jpn");
            fail("a region the app does not play");
        } catch (IllegalArgumentException expected) {
            // named
        }
    }
}
