package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** The save import's rules that are not the screen: which region's save the game takes, and Undo the import's copy. */
public class SaveTransferTest {
    private static final String USA = "00126300", EUR = "00126100", JPN = "0011d700";

    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    /**
     * Catches a European save refused by the USA game the app plays (B210): MH4U's European and USA saves are the same
     * game's, and either goes into the other; the Japanese game (4G) is another one.
     */
    @Test
    public void europeAndUsaTakeEachOthersSaves() {
        assertTrue(SaveTransfer.takes(EUR, USA));
        assertTrue(SaveTransfer.takes(USA, EUR));
        assertTrue(SaveTransfer.takes(USA, USA));
        assertTrue(SaveTransfer.takes(EUR, EUR));
        assertTrue("a place that names no game", SaveTransfer.takes(null, USA));
        assertFalse(SaveTransfer.takes(JPN, USA));
        assertFalse(SaveTransfer.takes(JPN, EUR));
        assertTrue(SaveTransfer.japanese(JPN));
        assertFalse(SaveTransfer.japanese(EUR));
        assertFalse(SaveTransfer.japanese(null));
    }

    private File copy(File backups, String name, boolean restored) throws IOException {
        File d = new File(backups, name);
        assertTrue(new File(d, USA + "/data").mkdirs());
        Files.write(new File(d, USA + "/data/system").toPath(), new byte[512]);
        if (restored) Files.write(new File(d, SaveTransfer.RESTORED).toPath(), new byte[0]);
        return d;
    }

    /** Catches Undo the import giving back another kind of copy (a save folder's, an undo's) or an older import's. */
    @Test
    public void undoTakesTheNewestImportsCopy() throws IOException {
        File backups = tmp.newFolder("save_backups");
        assertNull("no copies", SaveTransfer.undoCopy(backups));
        assertNull("no folder", SaveTransfer.undoCopy(new File(backups, "missing")));
        copy(backups, "2026-11-20_10-00-00-folder", false);
        copy(backups, "2026-11-21_10-00-00-undo", false);
        copy(backups, "2026-11-22_10-00-00-dlc", false);
        assertNull("only imports' copies are undone", SaveTransfer.undoCopy(backups));
        File older = copy(backups, "2026-11-23_10-00-00-import", false);
        File newer = copy(backups, "2026-11-24_09-00-00-import", false);
        File again = copy(backups, "2026-11-24_09-00-00-import-2", false);
        assertEquals(again, SaveTransfer.undoCopy(backups));
        assertTrue(new File(again, SaveTransfer.RESTORED).createNewFile());
        assertEquals(newer, SaveTransfer.undoCopy(backups));
        assertTrue(new File(newer, SaveTransfer.RESTORED).createNewFile());
        assertEquals(older, SaveTransfer.undoCopy(backups));
    }

    /** Catches a copy without a save in it (a cut copy) offered to Undo the import. */
    @Test
    public void undoNeedsASaveInTheCopy() throws IOException {
        File backups = tmp.newFolder("save_backups");
        File empty = new File(backups, "2026-11-25_10-00-00-import");
        assertTrue(empty.mkdirs());
        assertNull(SaveTransfer.undoCopy(backups));
        File good = copy(backups, "2026-11-24_10-00-00-import", false);
        assertEquals(good, SaveTransfer.undoCopy(backups));
    }

    /** Catches the copy made while undoing named as an import's (Undo would then bounce between the two saves). */
    @Test
    public void undoingIsKeptAsItsOwnCopy() {
        assertEquals("undo", SaveTransfer.backupKind(true));
        assertEquals("import", SaveTransfer.backupKind(false));
    }

    /**
     * Catches Undo the import putting the save back in the other region's game: a copy made before the game changed region
     * goes into the game played now; a copy with both games' saves gives each its own.
     */
    @Test
    public void undoAfterAChangeOfRegionGoesIntoTheGamePlayed() throws IOException {
        File copy = copy(tmp.newFolder("save_backups"), "2026-11-24_10-00-00-import", false);
        assertEquals(EUR, SaveTransfer.undoPlace(copy, USA, EUR));
        assertEquals(USA, SaveTransfer.undoPlace(copy, USA, USA));
        assertTrue(new File(copy, EUR + "/data").mkdirs());
        Files.write(new File(copy, EUR + "/data/system").toPath(), new byte[512]);
        assertEquals(USA, SaveTransfer.undoPlace(copy, USA, EUR));
        assertEquals(EUR, SaveTransfer.undoPlace(copy, EUR, EUR));
    }
}
