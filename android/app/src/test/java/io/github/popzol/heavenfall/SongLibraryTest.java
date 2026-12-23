package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.SortedMap;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** The player's songs on disk: the files the game finds, the slots a song may take, and what a stop half way leaves. */
public class SongLibraryTest {
    private static final String CUSTOM = "romfs/sound/bgm/custom/";

    @Rule
    public final TemporaryFolder temp = new TemporaryFolder();
    private File folder, record;

    @Before
    public void folder() {
        folder = LauncherMod.songsDir(temp.getRoot());
        record = new File(temp.getRoot(), "heavenfall/" + SongLibrary.RECORD);
        assertTrue(folder.getParentFile().mkdirs());
    }

    /** As the app opens it at each use: nothing is kept in memory between two calls. */
    private SongLibrary library(int slots) {
        String json = Support.songsJson().replace("\"slots\": 128", "\"slots\": " + slots);
        return new SongLibrary(folder, record, SongSettings.parse(json), SongFont.ASCII);
    }

    private File made(String bytes) throws IOException {
        File f = temp.newFile();
        Files.write(f.toPath(), bytes.getBytes(StandardCharsets.US_ASCII));
        return f;
    }

    private int add(int slots, String title) throws IOException {
        return library(slots).add(made("song of " + title), title).slot;
    }

    private SortedMap<Integer, SongIndex.Entry> index() throws IOException {
        return SongIndex.parse(Files.readAllBytes(new File(folder, CUSTOM + "songs.bin").toPath()));
    }

    private File slotFile(int slot) {
        return new File(folder, CUSTOM + String.format("c%03d.mca", slot));
    }

    /** Catches a song under a name or in a folder the game does not open, an index that disagrees, or a temporary file left. */
    @Test
    public void theFilesTheGameFinds() throws IOException {
        assertEquals(new File(temp.getRoot(), "user/load/mods/Heavenfall songs"), folder);
        assertTrue(library(128).list().isEmpty());
        assertFalse("looking writes nothing", folder.exists());
        assertEquals(0, add(128, "First"));
        assertEquals(1, add(128, "Second"));
        assertArrayEquals("song of Second".getBytes(StandardCharsets.US_ASCII), Files.readAllBytes(slotFile(1).toPath()));
        assertEquals("[c000.mca, c001.mca, songs.bin]", names(new File(folder, CUSTOM)));
        assertEquals("the app's own record is not in the mod folder", "[romfs]", names(folder));
        assertEquals("Second", index().get(1).name);
        assertEquals("song of Second".length(), index().get(1).size);
        assertEquals(128 * 64 + 16, new File(folder, CUSTOM + "songs.bin").length());
        library(128).rename(1, "Canción");
        assertEquals("Cancion", index().get(1).name);
        assertEquals("the title is kept as typed", "Canción", library(128).list().get(1).title);
        library(128).remove(0);
        assertEquals("[c001.mca, songs.bin]", names(new File(folder, CUSTOM)));
        assertEquals("[1]", index().keySet().toString());
        assertNull(library(128).rename(0, "gone"));
    }

    private static String names(File dir) {
        String[] names = dir.list();
        Arrays.sort(names);
        return Arrays.toString(names);
    }

    /**
     * Catches a freed slot given to a new song while one was never used, or the last freed before the first: a playlist
     * that named the old song would play the new one.
     */
    @Test
    public void aFreedSlotWaitsUntilNoneIsLeft() throws IOException {
        for (int slot = 0; slot < 3; slot++) assertEquals(slot, add(5, "s" + slot));
        library(5).remove(2);
        library(5).remove(0);
        assertEquals(3, add(5, "a"));
        assertEquals(4, add(5, "b"));
        assertEquals("the one freed longest ago", 2, add(5, "c"));
        library(5).remove(3);
        assertEquals(0, add(5, "d"));
        assertEquals(3, add(5, "e"));
        try {
            add(5, "one too many");
            fail("five slots took six songs");
        } catch (SongLibrary.FullException expected) {
            assertEquals(5, index().size());
        }
        List<Long> numbers = new ArrayList<>();
        for (SongIndex.Entry e : index().values()) numbers.add(e.number);
        assertEquals("a song's number is never given again", Arrays.asList(7L, 2L, 6L, 8L, 5L), numbers);
    }

    /**
     * Catches the slots' history gone with the songs' folder (the Mods page's Remove takes it out whole): the next song
     * would take slot 0 again, and playlists that named the old songs would play it.
     */
    @Test
    public void theHistoryOutlivesTheSongsFolder() throws IOException {
        for (int i = 0; i < 2; i++) add(4, "s" + i);
        library(4).remove(0);
        wipe(folder);
        assertTrue(library(4).list().isEmpty());
        assertTrue(library(4).repair().isEmpty());
        assertFalse("nothing to put right makes no folder", folder.exists());
        assertEquals(2, add(4, "a"));
        assertEquals(3, add(4, "b"));
        assertEquals("slot 0 was freed before the folder went", 0, add(4, "c"));
        assertEquals(1, add(4, "d"));
        assertEquals("numbers go on", 6, index().get(1).number);
    }

    /** Catches songs taken as removed because the whole mods folder is not there for a moment (the app's folder moving). */
    @Test
    public void aMissingModsFolderIsNotARemoval() throws IOException {
        add(4, "kept");
        File mods = folder.getParentFile(), away = new File(temp.getRoot(), "away");
        assertTrue(mods.renameTo(away));
        assertEquals(1, library(4).list().size());
        assertTrue(library(4).list().get(0).broken);
        assertTrue(away.renameTo(mods));
        assertFalse(library(4).repair().get(0).broken);
    }

    private static void wipe(File f) throws IOException {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) wipe(k);
        Files.delete(f.toPath());
    }

    /** Catches a record in its first place, inside the songs' folder, forgotten: every slot would look new. */
    @Test
    public void theOldPlacesRecordMovesOut() throws IOException {
        for (int i = 0; i < 3; i++) add(5, "s" + i);
        library(5).remove(1);
        Files.delete(record.toPath());
        File old = new File(folder, "library.json");
        write(old, "{\"format\":1,\"next_number\":9,\"freed\":[3,1],\"songs\":[{\"slot\":0,\"number\":1,\"title\":\"Título\"},"
                + "{\"slot\":2,\"number\":3,\"title\":\"s2\"}]}");
        List<SongLibrary.Song> songs = library(5).repair();
        assertEquals("Título", songs.get(0).title);
        assertFalse(songs.get(0).broken);
        assertTrue(record.isFile());
        assertFalse(old.exists());
        assertEquals(4, add(5, "a"));
        assertEquals("the order they were freed in", 3, add(5, "b"));
        assertEquals(1, add(5, "c"));
        assertEquals(9, index().get(4).number);
    }

    private static void write(File file, String text) throws IOException {
        Files.write(file.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private interface Act {
        void run(SongLibrary library) throws IOException;
    }

    /** Catches a record that cannot be read, or a later app's, taken as none and written over: the history would be lost. */
    @Test
    public void aRecordNotUnderstoodIsLeftAlone() throws IOException {
        add(4, "one");
        String good = Records.read(record);
        byte[] index = Files.readAllBytes(new File(folder, CUSTOM + "songs.bin").toPath());
        File song = made("another");
        for (String bad : new String[] {"", "{", "[]", good.substring(0, good.length() - 2),
                good.replace("\"format\":1", "\"format\":2"), good.replace("\"slot\":0", "\"slot\":4"),
                good.replace("\"number\":1", "\"number\":\"1\""), good.replace("\"freed\":[]", "\"freed\":[{\"slot\":0,\"when\":1}]"),
                good.replace("\"next_number\"", "\"next\"")}) {
            assertFalse("the record's text changed: this test has to follow it", bad.equals(good));
            write(record, bad);
            for (Act act : new Act[] {SongLibrary::list, SongLibrary::repair, l -> l.add(song, "x"), l -> l.rename(0, "x"),
                    l -> l.remove(0), SongLibrary::nextNumber}) {
                try {
                    act.run(library(4));
                    fail("must be refused: " + bad);
                } catch (SongLibrary.DamagedException expected) {
                    assertEquals(bad, bad.contains("\"format\":2"), expected.later);
                }
            }
            assertEquals("not written over", bad, Records.read(record));
            assertArrayEquals(index, Files.readAllBytes(new File(folder, CUSTOM + "songs.bin").toPath()));
            assertTrue(slotFile(0).isFile());
            assertEquals("what the game still plays is shown", "one", library(4).played().get(0).name);
        }
    }

    /** Catches a page that shows songs the game does not see: the index missing, damaged, or not the record's. */
    @Test
    public void theIndexIsMadeAgainFromTheRecord() throws IOException {
        add(4, "one");
        byte[] old = Files.readAllBytes(new File(folder, CUSTOM + "songs.bin").toPath());
        add(4, "two");
        File file = new File(folder, CUSTOM + "songs.bin");
        byte[] good = Files.readAllBytes(file.toPath());
        for (byte[] wrong : new byte[][] {null, new byte[0], new byte[40], old}) {
            if (wrong == null) Files.delete(file.toPath());
            else Files.write(file.toPath(), wrong);
            assertEquals(2, library(4).repair().size());
            assertArrayEquals(good, Files.readAllBytes(file.toPath()));
        }
        Files.write(slotFile(1).toPath(), new byte[3]);
        List<SongLibrary.Song> songs = library(4).repair();
        assertFalse(songs.get(0).broken);
        assertTrue(songs.get(1).broken);
        assertEquals("a song whose file is cut is not offered to the game", "[0]", index().keySet().toString());
    }

    /**
     * Catches what a stop leaves: a song whose file was already in place lost, half a song kept, a removed song's file left
     * on the phone, or a file nothing knows of deleted.
     */
    @Test
    public void whatAStopLeavesIsPutRight() throws IOException {
        add(6, "one");
        add(6, "two");
        String coming = ",\"coming\":{\"slot\":2,\"number\":3,\"title\":\"three\",\"size\":5}}";
        String noted = Records.read(record).replaceAll("}$", "").replace("\"next_number\":3", "\"next_number\":4") + coming;
        write(record, noted);                                                    // stopped before the song's file was whole
        Files.write(new File(folder, CUSTOM + "c002.mca.tmp").toPath(), new byte[3]);
        Files.write(slotFile(5).toPath(), new byte[7]);
        assertEquals(2, library(6).repair().size());
        assertEquals("[c000.mca, c001.mca, c005.mca, songs.bin]", names(new File(folder, CUSTOM)));
        write(record, noted);                                                    // stopped after it
        Files.write(slotFile(2).toPath(), new byte[5]);
        assertEquals("three", library(6).repair().get(2).title);
        assertEquals("[0, 1, 2]", index().keySet().toString());
        library(6).remove(1);
        Files.write(slotFile(1).toPath(), new byte[9]);                          // stopped before the removed song's file went
        library(6).repair();
        assertFalse(slotFile(1).exists());
        assertEquals("the file nothing knows of holds its slot", 3, add(6, "a"));
        assertEquals(4, add(6, "b"));
        assertEquals(1, add(6, "c"));
        assertTrue(slotFile(5).isFile());
    }

    /** Catches the songs lost with the app's own record: the index names them, and a slot below a used one had a song. */
    @Test
    public void withoutTheRecordTheIndexTells() throws IOException {
        for (int i = 0; i < 3; i++) add(4, "s" + i);
        library(4).remove(1);
        Files.delete(record.toPath());
        List<SongLibrary.Song> songs = library(4).repair();
        assertEquals(2, songs.size());
        assertEquals("s2", songs.get(1).title);
        assertTrue(record.isFile());
        assertEquals(3, add(4, "new"));
        assertEquals(1, add(4, "last"));
        assertEquals(5, index().get(1).number);
    }
}
