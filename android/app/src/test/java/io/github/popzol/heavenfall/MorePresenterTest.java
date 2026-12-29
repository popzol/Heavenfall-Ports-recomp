package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.HomeModel.More;
import static io.github.popzol.heavenfall.HomeModel.Source;
import static io.github.popzol.heavenfall.HomeModel.Storage;
import static io.github.popzol.heavenfall.Support.sha;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.junit.Test;

import io.github.popzol.heavenfall.MorePresenter.Command;

public class MorePresenterTest {
    private final HomeModel model = Support.model();

    private HomeModel.Input input() {
        HomeModel.Input in = new HomeModel.Input();
        in.game = Source.GOOD;
        in.update = Source.GOOD;
        in.installed = Support.installed("beta", "0.2.3", "s", sha('a'), false, sha('b'), "t", sha('b'));
        in.latestMod = "v0.2.3";
        in.latestApp = "v1.0.0";
        in.appVersion = "1.0.0";
        in.library = HomeModel.Library.GOOD;
        return in;
    }

    private static List<MorePresenter.Row> all(List<MorePresenter.Group> groups) {
        List<MorePresenter.Row> rows = new ArrayList<>();
        for (MorePresenter.Group g : groups) rows.addAll(g.rows);
        return rows;
    }

    private List<MorePresenter.Row> rows(HomeModel.Input in) {
        return all(MorePresenter.groups(model.compute(in)));
    }

    private static MorePresenter.Row row(List<MorePresenter.Row> rows, More m) {
        for (MorePresenter.Row r : rows) {
            if (r.entry == m) return r;
        }
        throw new AssertionError(m);
    }

    private static boolean has(List<MorePresenter.Row> rows, More m) {
        for (MorePresenter.Row r : rows) if (r.entry == m) return true;
        return false;
    }

    /** Catches More losing its groups (Your save, Game and mod, App) or their order. */
    @Test
    public void moreIsInThreeGroups() {
        HomeModel.Input in = input();
        in.undoImport = true;
        List<MorePresenter.Group> groups = MorePresenter.groups(model.compute(in));
        assertEquals(3, groups.size());
        assertEquals("hf_more_group_save", groups.get(0).title.key);
        assertEquals("hf_more_group_game", groups.get(1).title.key);
        assertEquals("hf_more_group_app", groups.get(2).title.key);
        List<More> save = new ArrayList<>(), game = new ArrayList<>(), app = new ArrayList<>();
        for (MorePresenter.Row r : groups.get(0).rows) save.add(r.entry);
        for (MorePresenter.Row r : groups.get(1).rows) game.add(r.entry);
        for (MorePresenter.Row r : groups.get(2).rows) app.add(r.entry);
        assertEquals(Arrays.asList(More.IMPORT_SAVE, More.EXPORT_SAVE, More.UNDO_IMPORT, More.SAVE_FOLDER, More.EVENT_QUESTS), save);
        assertEquals(Arrays.asList(More.GAME_FOLDER, More.MH_XX, More.MH4G, More.MY_SONGS, More.CHECK_UPDATES, More.REINSTALL, More.REBUILD), game);
        assertEquals(Arrays.asList(More.LANGUAGE, More.CONTROLLERS, More.SHARE_LOG, More.CREDITS), app);
    }

    /** Catches Options back in More: Home has its own button for them. */
    @Test
    public void optionsAreHomesOwn() {
        for (More m : More.values()) assertFalse(m.name(), m.name().equals("OPTIONS"));
        for (MorePresenter.Row r : rows(input())) assertFalse(r.label.key.equals("hf_more_options"));
    }

    /** Catches Undo the import offered with no copy to give back (the button would do nothing), or missing with one. */
    @Test
    public void undoOnlyWithItsCopy() {
        HomeModel.Input in = input();
        assertFalse(has(rows(in), More.UNDO_IMPORT));
        in.undoImport = true;
        assertTrue(has(rows(in), More.UNDO_IMPORT));
        assertEquals(Command.CONFIRM_UNDO_IMPORT, row(rows(in), More.UNDO_IMPORT).press());
    }

    /** An enabled entry does what its name says. */
    @Test
    public void enabledEntriesRun() {
        HomeModel.Input in = input();
        in.undoImport = true;
        List<MorePresenter.Row> rows = rows(in);
        assertEquals(Command.IMPORT_SAVE, row(rows, More.IMPORT_SAVE).press());
        assertEquals(Command.EXPORT_SAVE, row(rows, More.EXPORT_SAVE).press());
        assertEquals(Command.SAVE_FOLDER, row(rows, More.SAVE_FOLDER).press());
        assertEquals(Command.EVENT_QUESTS, row(rows, More.EVENT_QUESTS).press());
        assertEquals(Command.CHOOSE_FOLDER, row(rows, More.GAME_FOLDER).press());
        assertEquals(Command.OPEN_XX, row(rows, More.MH_XX).press());
        assertEquals(Command.OPEN_MH4G, row(rows, More.MH4G).press());
        assertEquals(Command.OPEN_SONGS, row(rows, More.MY_SONGS).press());
        assertEquals(Command.CHECK_UPDATES, row(rows, More.CHECK_UPDATES).press());
        assertEquals(Command.CONFIRM_REINSTALL, row(rows, More.REINSTALL).press());
        assertEquals(Command.CONFIRM_REBUILD, row(rows, More.REBUILD).press());
        assertEquals(Command.CHOOSE_LANGUAGE, row(rows, More.LANGUAGE).press());
        assertEquals(Command.OPEN_CONTROLLERS, row(rows, More.CONTROLLERS).press());
        assertEquals(Command.OPEN_CREDITS, row(rows, More.CREDITS).press());
        assertEquals(Command.SHARE_LOG, row(rows, More.SHARE_LOG).press());
        for (MorePresenter.Row r : rows) assertNull(r.entry.name(), r.unavailable);
    }

    /** Catches a disabled entry saying only "not available" instead of why (the storage permission here). */
    @Test
    public void disabledEntriesSayWhy() {
        HomeModel.Input in = input();
        in.storage = Storage.NO_PERMISSION;
        List<MorePresenter.Row> rows = rows(in);
        for (More m : new More[] {More.GAME_FOLDER, More.MH_XX, More.MH4G, More.IMPORT_SAVE, More.EVENT_QUESTS}) {
            MorePresenter.Row r = row(rows, m);
            assertFalse(m.name(), r.enabled);
            assertEquals(m.name(), Command.NONE, r.press());
            assertEquals(m.name(), "hf_more_why_storage", r.unavailable.key);
        }
        assertEquals(Command.CHOOSE_LANGUAGE, row(rows, More.LANGUAGE).press());
        assertEquals(Command.SHARE_LOG, row(rows, More.SHARE_LOG).press());
    }

    /** Catches My songs offered under an open game (it has read its files' list), under a job or with no mod to play them. */
    @Test
    public void mySongsWaitForTheGameToClose() {
        HomeModel.Input open = input(), job = input(), none = input();
        open.gameOpen = true;
        job.job = HomeModel.Job.RUNNING;
        none.installed = null;
        assertEquals("hf_more_why_game_open", row(rows(open), More.MY_SONGS).unavailable.key);
        assertEquals("hf_more_why_job", row(rows(job), More.MY_SONGS).unavailable.key);
        assertEquals("hf_more_why_not_installed", row(rows(none), More.MY_SONGS).unavailable.key);
    }

    /** Catches an entry that ends the app, or starts a job, open while a song is made; and My songs closed (its Cancel). */
    @Test
    public void whatEndsTheAppWaitsForASong() {
        HomeModel.Input in = input();
        in.undoImport = true;
        in.songBusy = true;
        List<MorePresenter.Row> rows = rows(in);
        for (More m : new More[] {More.IMPORT_SAVE, More.UNDO_IMPORT, More.SAVE_FOLDER, More.EVENT_QUESTS, More.REINSTALL,
                More.REBUILD}) {
            assertEquals(m.name(), "hf_more_why_song", row(rows, m).unavailable.key);
        }
        assertTrue(row(rows, More.MY_SONGS).enabled);
    }

    /** Catches Reinstall and Build again giving no reason when nothing is installed, the dumps are wrong or offline. */
    @Test
    public void reinstallAndRebuildSayWhy() {
        HomeModel.Input none = input();
        none.installed = null;
        assertEquals("hf_more_why_not_installed", row(rows(none), More.REBUILD).unavailable.key);
        assertEquals("hf_more_why_not_installed", row(rows(none), More.REINSTALL).unavailable.key);

        HomeModel.Input dumps = input();
        dumps.update = Source.WRONG_VERSION;
        assertEquals("hf_more_why_dumps", row(rows(dumps), More.REBUILD).unavailable.key);

        HomeModel.Input offline = input();
        offline.latestMod = null;
        assertTrue(row(rows(offline), More.REBUILD).enabled);
        assertEquals("hf_more_why_offline", row(rows(offline), More.REINSTALL).unavailable.key);
        HomeModel.Input otherRegion = input();
        otherRegion.region = Regions.EUR;   // (the installed mod is the American game's)
        assertEquals("hf_more_why_home", row(rows(otherRegion), More.REBUILD).unavailable.key);

        HomeModel.Input folder = input();
        folder.storage = Storage.NO_FOLDER;
        assertEquals("hf_more_why_folder", row(rows(folder), More.REBUILD).unavailable.key);
    }

    /** While a job runs: what would restart the app or read the dumps waits, and says so; the harmless rest works. */
    @Test
    public void duringAJobOnlyHarmlessEntries() {
        HomeModel.Input in = input();
        in.job = HomeModel.Job.RUNNING;
        in.undoImport = true;
        List<MorePresenter.Row> rows = rows(in);
        for (More m : new More[] {More.IMPORT_SAVE, More.UNDO_IMPORT, More.SAVE_FOLDER, More.EVENT_QUESTS, More.REINSTALL,
                More.REBUILD, More.GAME_FOLDER, More.CHECK_UPDATES}) {
            assertEquals(m.name(), Command.NONE, row(rows, m).press());
            assertEquals(m.name(), "hf_more_why_job", row(rows, m).unavailable.key);
        }
        assertEquals(Command.EXPORT_SAVE, row(rows, More.EXPORT_SAVE).press());
        assertEquals(Command.OPEN_CREDITS, row(rows, More.CREDITS).press());
        assertEquals(Command.OPEN_CONTROLLERS, row(rows, More.CONTROLLERS).press());
    }

    /** Catches bringing a save in (it restarts the app) while the game is open: what was not saved in it would be lost. */
    @Test
    public void noImportWithTheGameOpen() {
        HomeModel.Input in = input();
        in.gameOpen = true;
        in.undoImport = true;
        List<MorePresenter.Row> rows = rows(in);
        for (More m : new More[] {More.IMPORT_SAVE, More.UNDO_IMPORT, More.SAVE_FOLDER, More.EVENT_QUESTS}) {
            assertEquals(m.name(), Command.NONE, row(rows, m).press());
            assertEquals(m.name(), "hf_more_why_game_open", row(rows, m).unavailable.key);
        }
        assertEquals(Command.EXPORT_SAVE, row(rows, More.EXPORT_SAVE).press());
    }

    /** Reinstall, Build again and Undo the import ask first, each in its own words. */
    @Test
    public void confirmationsAreTheirOwn() {
        assertEquals("hf_confirm_reinstall_title", MorePresenter.confirmTitle(Command.CONFIRM_REINSTALL).key);
        assertEquals("hf_confirm_reinstall_text", MorePresenter.confirmText(Command.CONFIRM_REINSTALL).key);
        assertEquals("hf_confirm_rebuild_title", MorePresenter.confirmTitle(Command.CONFIRM_REBUILD).key);
        assertEquals("hf_confirm_rebuild_text", MorePresenter.confirmText(Command.CONFIRM_REBUILD).key);
        assertEquals("hf_confirm_undo_import_title", MorePresenter.confirmTitle(Command.CONFIRM_UNDO_IMPORT).key);
        assertEquals("hf_confirm_undo_import_text", MorePresenter.confirmText(Command.CONFIRM_UNDO_IMPORT).key);
    }

    /** Catches a request Home left (from the options' Build the game code / Game folder) not reaching its entry. */
    @Test
    public void homesRequestsReachTheirEntries() {
        assertEquals(More.REBUILD, MorePresenter.entryFor(HomeRequest.Kind.REBUILD));
        assertEquals(More.GAME_FOLDER, MorePresenter.entryFor(HomeRequest.Kind.FOLDER));
        assertNull(MorePresenter.entryFor(null));
    }

    /** The MH XX page says what the copy is, how it stands, and what to do. */
    @Test
    public void xxPageStates() {
        HomeModel.Input in = input();
        in.xx = Source.MISSING;
        MorePresenter.GamePage missing = MorePresenter.gamePage(in, More.MH_XX);
        assertEquals("hf_problem_xx_missing", missing.state.key);
        assertEquals("hf_advice_xx_missing", missing.advice.key);

        in.xx = Source.ENCRYPTED;
        assertEquals("hf_problem_xx_encrypted", MorePresenter.gamePage(in, More.MH_XX).state.key);

        in.xx = Source.GOOD;
        MorePresenter.GamePage found = MorePresenter.gamePage(in, More.MH_XX);
        assertEquals("hf_xx_state_found", found.state.key);
        assertEquals("hf_xx_advice_update", found.advice.key);

        in.installed = Support.installed("beta", "0.2.3", "s", sha('a'), true, sha('b'), "t", sha('b'));
        MorePresenter.GamePage used = MorePresenter.gamePage(in, More.MH_XX);
        assertEquals("hf_xx_state_in_use", used.state.key);
        assertNull(used.advice);
        assertTrue(used.what.key.startsWith("hf_xx_"));
        assertEquals("hf_xx_where", used.where.key);
        assertNotNull(used.state);
    }

    @Test
    public void mh4gPageFollowsItsOwnCopyReleaseAndInstalledState() {
        HomeModel.Input in = input();
        in.xx = Source.GOOD;
        assertEquals("hf_problem_mh4g_missing", MorePresenter.gamePage(in, More.MH4G).state.key);
        in.mh4g = Source.GOOD;
        assertEquals("hf_note_mh4g_missing", MorePresenter.gamePage(in, More.MH4G).advice.key);
        in.mh4gBytes = java.util.Collections.singletonMap("", 123L);
        MorePresenter.GamePage page = MorePresenter.gamePage(in, More.MH4G);
        assertEquals("hf_mh4g_state_found", page.state.key);
        assertEquals("hf_mh4g_advice_update", page.advice.key);
        in.installed = in.installed.applied("0.2.3", "s", sha('a'), false, true, sha('b'), sha('b'), "", Regions.USA);
        assertEquals("hf_mh4g_state_in_use", MorePresenter.gamePage(in, More.MH4G).state.key);
        in.mh4g = Source.MISSING;
        assertEquals("hf_note_mh4g_save", MorePresenter.gamePage(in, More.MH4G).advice.key);
    }
}
