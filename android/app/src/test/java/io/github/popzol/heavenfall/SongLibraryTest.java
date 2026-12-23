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
    private File folder;

    @Before
    public void folder() {
        folder = LauncherMod.songsDir(temp.getRoot());
    }

    /** As the app opens it at each use: nothing is kept in memory between two calls. */
    private SongLibrary library(int slots) {
        String json = Support.songsJson().replace("\"slots\": 128", "\"slots\": " + slots);
        return new SongLibrary(folder, SongSettings.parse(json), SongFont.ASCII);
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
        assertEquals("[library.json, romfs]", names(folder));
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

    /** Catches a stop between a new song's file and the index, or in a removal, that shows a song without its file or reuses its slot. */
    @Test
    public void aStopHalfWay() throws IOException {
        add(4, "kept");
        byte[] before = Files.readAllBytes(new File(folder, CUSTOM + "songs.bin").toPath());
        add(4, "cut");
        Files.write(new File(folder, CUSTOM + "songs.bin").toPath(), before);   // the song's file and the record, not the index
        assertEquals(1, library(4).list().size());
        assertEquals(2, add(4, "next"));
        assertEquals("its number was the cut one's", 3, index().get(2).number);
    }

    /** Catches the slots' history lost with the app's own file: a slot below a used one had a song. */
    @Test
    public void withoutTheRecordTheIndexTells() throws IOException {
        for (int i = 0; i < 3; i++) add(4, "s" + i);
        library(4).remove(1);
        Files.delete(new File(folder, SongLibrary.RECORD).toPath());
        List<SongLibrary.Song> songs = library(4).list();
        assertEquals(2, songs.size());
        assertEquals("s2", songs.get(1).title);
        assertEquals(3, add(4, "new"));
        assertEquals(1, add(4, "last"));
        assertEquals(5, index().get(1).number);
    }

    /** Catches every song lost with a damaged index, and a missing or cut song file not told apart from a good one. */
    @Test
    public void withoutTheIndexTheRecordTells() throws IOException {
        add(4, "one");
        add(4, "two");
        Files.write(new File(folder, CUSTOM + "songs.bin").toPath(), new byte[40]);
        assertEquals(2, library(4).list().size());
        library(4).rename(0, "One");
        assertEquals("[0, 1]", index().keySet().toString());
        Files.write(slotFile(1).toPath(), new byte[3]);
        assertFalse(library(4).list().get(0).broken);
        assertTrue(library(4).list().get(1).broken);
    }
}
