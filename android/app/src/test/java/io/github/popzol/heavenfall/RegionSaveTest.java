package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * The save of a game that changes region: backup, then move, then one notice (the rule the PC program has too), on
 * synthetic folders laid out as the game's save is (title/00040000/<title>/data/00000001, extdata/00000000/<id>).
 */
public class RegionSaveTest {
    private static final String ZEROS = "00000000000000000000000000000000";
    private static final long NOW = 1_800_000_000_000L;

    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private File root;
    private File backups;
    private RegionSave rule;

    @Before
    public void start() throws IOException {
        root = tmp.newFolder("user");
        backups = tmp.newFolder("save_backups");
        rule = new RegionSave(root, backups, () -> NOW);
    }

    // ---- synthetic saves

    private File sdmc() {
        return new File(root, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS);
    }

    private File data(String title) {
        return new File(sdmc(), "title/00040000/" + title + "/data/00000001");
    }

    private File ext(String id) {
        return new File(sdmc(), "extdata/00000000/" + id);
    }

    private static byte[] bytes(int n, int seed) {
        byte[] b = new byte[n];
        for (int i = 0; i < n; i++) b[i] = (byte) (seed * 31 + i * 7);
        return b;
    }

    private void write(File f, byte[] content) throws IOException {
        Files.createDirectories(f.getParentFile().toPath());
        Files.write(f.toPath(), content);
    }

    /** A game's save: the system file, the given hunters, its metadata and extra data (a guild card, the options file). */
    private void save(String title, String ext, int seed, String... hunters) throws IOException {
        write(new File(data(title), "system"), bytes(64, seed));
        for (String h : hunters) write(new File(data(title), h), bytes(200, seed + h.hashCode() % 50));
        write(new File(sdmc(), "title/00040000/" + title + "/data/00000001.metadata"), bytes(16, seed + 1));
        write(new File(ext(ext), "user/guild1"), bytes(100, seed + 2));
        write(new File(ext(ext), "user/hfoption"), bytes(8, seed + 3));
    }

    private static byte[] read(File f) throws IOException {
        return Files.readAllBytes(f.toPath());
    }

    private File region() {
        return new File(backups, "region");
    }

    // ---- case 1: the new game has no save with hunters: copy, move, notice

    @Test
    public void americanSaveMovesToTheEuropeanGameAfterItsCopy() throws IOException {
        save("00126300", "00001263", 1, "user1", "user2");
        write(new File(ext("00001263"), "user/hfkeep100"), bytes(17, 7));
        write(new File(ext("00001263"), "user/hfkeep102"), bytes(0xe000, 8));
        byte[] system = read(new File(data("00126300"), "system"));
        byte[] user1 = read(new File(data("00126300"), "user1"));
        byte[] user2 = read(new File(data("00126300"), "user2"));
        byte[] meta = read(new File(sdmc(), "title/00040000/00126300/data/00000001.metadata"));
        byte[] card = read(new File(ext("00001263"), "user/guild1"));
        // the European game has the leftovers of a game never played with hunters: a system file and its options file
        write(new File(data("00126100"), "system"), bytes(10, 9));
        write(new File(ext("00001261"), "user/hfoption"), bytes(8, 9));
        // a third title's save, which the rule must never touch
        write(new File(data("0011d700"), "user1"), bytes(50, 77));
        byte[] other = read(new File(data("0011d700"), "user1"));

        RegionSave.Result r = rule.move(Regions.USA, Regions.EUR);

        assertEquals(RegionSave.Outcome.MOVED, r.outcome);
        assertEquals("hf_note_save_moved_eur", RegionSave.noticeKey(r));
        assertTrue(r.logLine(), r.logLine().contains("usa") && r.logLine().contains("eur"));
        // moved, byte for byte
        assertArrayEquals(user1, read(new File(data("00126100"), "user1")));
        assertArrayEquals(user2, read(new File(data("00126100"), "user2")));
        assertArrayEquals("the old system file replaces the leftover one", system, read(new File(data("00126100"), "system")));
        assertArrayEquals(meta, read(new File(sdmc(), "title/00040000/00126100/data/00000001.metadata")));
        assertArrayEquals(card, read(new File(ext("00001261"), "user/guild1")));
        assertArrayEquals(bytes(17, 7), read(new File(ext("00001261"), "user/hfkeep100")));
        assertArrayEquals(bytes(0xe000, 8), read(new File(ext("00001261"), "user/hfkeep102")));
        // the old place has nothing left
        assertFalse(new File(data("00126300"), "user1").exists());
        assertFalse(new File(sdmc(), "title/00040000/00126300/data/00000001.metadata").exists());
        assertFalse(ext("00001263").exists());
        assertFalse(rule.hasHunters(Regions.USA));
        assertTrue(rule.hasHunters(Regions.EUR));
        assertArrayEquals("another title's file is not touched", other, read(new File(data("0011d700"), "user1")));

        // the copy: both regions' folders, whatever was there, under their paths, as they were before the move
        File copy = r.backup;
        assertNotNull(copy);
        assertEquals(region(), copy.getParentFile());
        String stamp = DateTimeFormatter.ofPattern("yyyy-MM-dd_HH-mm-ss").format(Instant.ofEpochMilli(NOW).atZone(ZoneId.systemDefault()));
        assertEquals(stamp, copy.getName());
        String rel = "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS + "/";
        assertArrayEquals(user1, read(new File(copy, rel + "title/00040000/00126300/data/00000001/user1")));
        assertArrayEquals(meta, read(new File(copy, rel + "title/00040000/00126300/data/00000001.metadata")));
        assertArrayEquals(card, read(new File(copy, rel + "extdata/00000000/00001263/user/guild1")));
        assertArrayEquals(bytes(17, 7), read(new File(copy, rel + "extdata/00000000/00001263/user/hfkeep100")));
        assertArrayEquals(bytes(0xe000, 8), read(new File(copy, rel + "extdata/00000000/00001263/user/hfkeep102")));
        assertArrayEquals("the other region's leftovers are in the copy too", bytes(10, 9),
                read(new File(copy, rel + "title/00040000/00126100/data/00000001/system")));
        assertArrayEquals(bytes(8, 9), read(new File(copy, rel + "extdata/00000000/00001261/user/hfoption")));
        assertFalse("only the two games' folders are copied", new File(copy, rel + "title/00040000/0011d700").exists());
    }

    @Test
    public void europeanSaveMovesBackToTheAmericanGame() throws IOException {
        save("00126100", "00001261", 4, "user3");
        byte[] user3 = read(new File(data("00126100"), "user3"));
        RegionSave.Result r = rule.move(Regions.EUR, Regions.USA);
        assertEquals(RegionSave.Outcome.MOVED, r.outcome);
        assertEquals("hf_note_save_moved_usa", RegionSave.noticeKey(r));
        assertArrayEquals(user3, read(new File(data("00126300"), "user3")));
        assertTrue(new File(ext("00001263"), "user/guild1").isFile());
        assertFalse(ext("00001261").exists());
        assertTrue(new File(r.backup, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS + "/title/00040000/00126100/data/00000001/user3").isFile());
    }

    /** Two changes in the same second keep both copies. */
    @Test
    public void aCopyIsNeverOverwritten() throws IOException {
        save("00126300", "00001263", 1, "user1");
        File first = rule.move(Regions.USA, Regions.EUR).backup;
        File second = rule.move(Regions.EUR, Regions.USA).backup;
        assertNotNull(first);
        assertNotNull(second);
        assertTrue(!first.equals(second) && first.isDirectory() && second.isDirectory());
        // the second copy holds the save as the first move left it
        assertTrue(new File(second, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS + "/title/00040000/00126100/data/00000001/user1").isFile());
    }

    /** Hunters are user1..user3 with bytes: a system file alone, or an empty user file, is no save with hunters. */
    @Test
    public void onlyAFileWithBytesIsAHunter() throws IOException {
        write(new File(data("00126300"), "system"), bytes(64, 1));
        write(new File(data("00126300"), "user1"), new byte[0]);
        assertFalse(rule.hasHunters(Regions.USA));
        write(new File(data("00126300"), "user2"), bytes(1, 1));
        assertTrue(rule.hasHunters(Regions.USA));
        assertFalse(rule.hasHunters(Regions.EUR));
    }

    // ---- case 2: both regions have a save with hunters: nothing moves, one notice

    @Test
    public void bothSavesStayWhereTheyAreAndTheNoticeSaysSo() throws IOException {
        save("00126300", "00001263", 1, "user1");
        save("00126100", "00001261", 2, "user2");
        byte[] a = read(new File(data("00126300"), "user1"));
        byte[] e = read(new File(data("00126100"), "user2"));
        RegionSave.Result r = rule.move(Regions.USA, Regions.EUR);
        assertEquals(RegionSave.Outcome.EACH_KEEPS_OWN, r.outcome);
        assertEquals("hf_note_save_each_own", RegionSave.noticeKey(r));
        assertNull(r.backup);
        assertArrayEquals(a, read(new File(data("00126300"), "user1")));
        assertArrayEquals(e, read(new File(data("00126100"), "user2")));
        assertFalse("the new game's save did not get the old one's hunter", new File(data("00126100"), "user1").exists());
        assertFalse("nothing was copied", region().exists());
        // and the other way round
        assertEquals(RegionSave.Outcome.EACH_KEEPS_OWN, rule.move(Regions.EUR, Regions.USA).outcome);
    }

    // ---- case 3: the old region has no save: nothing to do

    @Test
    public void nothingToMoveWhenTheOldGameHasNoSave() throws IOException {
        RegionSave.Result none = rule.move(Regions.USA, Regions.EUR);
        assertEquals(RegionSave.Outcome.NOTHING, none.outcome);
        assertNull(RegionSave.noticeKey(none));
        assertFalse(region().exists());
        assertFalse("no folder was made for it", new File(root, "sdmc").exists());
        // the new game's own save stays, and says nothing either
        save("00126100", "00001261", 3, "user1");
        byte[] e = read(new File(data("00126100"), "user1"));
        assertEquals(RegionSave.Outcome.NOTHING, rule.move(Regions.USA, Regions.EUR).outcome);
        assertArrayEquals(e, read(new File(data("00126100"), "user1")));
        assertFalse(region().exists());
    }

    @Test
    public void theSameRegionIsNoChange() throws IOException {
        save("00126300", "00001263", 1, "user1");
        assertEquals(RegionSave.Outcome.NOTHING, rule.move(Regions.USA, Regions.USA).outcome);
        assertTrue(new File(data("00126300"), "user1").isFile());
        assertFalse(region().exists());
    }

    // ---- never lose a save

    /** A copy that cannot be made stops the move: the save stays where it is. */
    @Test
    public void noCopyNoMove() throws IOException {
        save("00126300", "00001263", 1, "user1");
        byte[] user1 = read(new File(data("00126300"), "user1"));
        Files.write(region().toPath(), new byte[] {1});   // a file where the copy's folder must go
        try {
            rule.move(Regions.USA, Regions.EUR);
            fail("the copy cannot be made");
        } catch (IOException expected) {
            // named
        }
        assertArrayEquals(user1, read(new File(data("00126300"), "user1")));
        assertFalse(new File(data("00126100"), "user1").exists());
        assertTrue(ext("00001263").isDirectory());
    }

    @Test
    public void onlyTheRegionsTheAppPlaysAreAccepted() {
        try {
            rule.move("jpn", Regions.EUR);
            fail("a region the app does not play");
        } catch (IllegalArgumentException | IOException expected) {
            // named
        }
    }

    /** The notice's keys are the only ones the notice file may name. */
    @Test
    public void theNoticeKeysAreKnown() {
        assertTrue(RegionSave.isNoticeKey("hf_note_save_moved_eur"));
        assertTrue(RegionSave.isNoticeKey("hf_note_save_moved_usa"));
        assertTrue(RegionSave.isNoticeKey("hf_note_save_each_own"));
        assertFalse(RegionSave.isNoticeKey("hf_btn_close"));
        assertFalse(RegionSave.isNoticeKey(""));
    }

    /**
     * B507: catches Import save not offering the other region's save the change of region left in the app's own save
     * folder (its notice sends the player to Import save for it): the other region's save with a hunter is named, one
     * without a hunter or the game's own region is not.
     */
    @Test
    public void theOtherRegionsSaveLeftInTheSaveFolderIsTheOneImportSaveOffers() throws IOException {
        save("00126300", "00001263", 1, "user1");
        assertNull("no European save yet", rule.otherSave(Regions.USA));
        save("00126100", "00001261", 5);
        assertNull("a European save without a hunter", rule.otherSave(Regions.USA));
        write(new File(data("00126100"), "user2"), bytes(200, 9));
        assertEquals(data("00126100").getAbsoluteFile(), rule.otherSave(Regions.USA).getAbsoluteFile());
        assertEquals(data("00126300").getAbsoluteFile(), rule.otherSave(Regions.EUR).getAbsoluteFile());
        assertNull(rule.otherSave("jpn"));
        assertNull(rule.otherSave(null));
    }

    /**
     * B509: catches a move cut short splitting one save between the two games (file by file, the hunters half in each):
     * a hunter file that cannot move (held open; Windows refuses to move its folder) leaves every place as it was, the
     * copy made, and the next run can try again.
     */
    @Test
    public void aMoveThatCannotFinishPutsEverythingBack() throws IOException {
        org.junit.Assume.assumeTrue("Windows holds an open file's folder", System.getProperty("os.name", "").startsWith("Windows"));
        save("00126300", "00001263", 1, "user1", "user2");
        byte[] user1 = read(new File(data("00126300"), "user1"));
        write(new File(data("00126100"), "system"), bytes(10, 9));
        try (java.io.FileInputStream held = new java.io.FileInputStream(new File(data("00126300"), "user2"))) {
            rule.move(Regions.USA, Regions.EUR);
            fail("the move went through a folder held open");
        } catch (IOException expected) {
            assertTrue(expected.getMessage(), expected.getMessage().contains("put back"));
        }
        assertArrayEquals(user1, read(new File(data("00126300"), "user1")));
        assertTrue(new File(data("00126300"), "user2").isFile() && new File(data("00126300"), "system").isFile());
        assertTrue(new File(sdmc(), "title/00040000/00126300/data/00000001.metadata").isFile());
        assertTrue(new File(ext("00001263"), "user/guild1").isFile());
        assertFalse("no hunter reached the European game", rule.hasHunters(Regions.EUR));
        assertArrayEquals(bytes(10, 9), read(new File(data("00126100"), "system")));
        assertFalse(ext("00001261").exists());
        assertEquals("the copy was made first", 1, region().list().length);
        assertEquals(RegionSave.Outcome.MOVED, rule.move(Regions.USA, Regions.EUR).outcome);   // (and the next run moves it)
        assertArrayEquals(user1, read(new File(data("00126100"), "user1")));
    }

    /**
     * B509: catches a move cut short (the app killed between two steps) never finished: the extdata and the .metadata went
     * first, the save's folder last, so the old game still has its hunters and the next run moves the rest, keeping what
     * already reached the new places.
     */
    @Test
    public void aMoveCutShortIsFinishedByTheNextRun() throws IOException {
        save("00126300", "00001263", 1, "user1");
        File oldMeta = new File(sdmc(), "title/00040000/00126300/data/00000001.metadata");
        File newMeta = new File(sdmc(), "title/00040000/00126100/data/00000001.metadata");
        byte[] meta = read(oldMeta), card = read(new File(ext("00001263"), "user/guild1"));
        write(newMeta, meta);                                     // (what the cut run already moved)
        write(new File(ext("00001261"), "user/guild1"), card);
        Files.delete(oldMeta.toPath());
        Files.delete(new File(ext("00001263"), "user/guild1").toPath());
        Files.delete(new File(ext("00001263"), "user/hfoption").toPath());
        Files.delete(new File(ext("00001263"), "user").toPath());
        Files.delete(ext("00001263").toPath());
        assertEquals(RegionSave.Outcome.MOVED, rule.move(Regions.USA, Regions.EUR).outcome);
        assertTrue(rule.hasHunters(Regions.EUR) && !rule.hasHunters(Regions.USA));
        assertArrayEquals(meta, read(newMeta));
        assertArrayEquals(card, read(new File(ext("00001261"), "user/guild1")));
    }
}
