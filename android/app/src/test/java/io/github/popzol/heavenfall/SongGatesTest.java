package io.github.popzol.heavenfall;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** What the rest of the app knows of a song being made, and what the page knows of the installed mod. */
public class SongGatesTest {
    @Rule
    public final TemporaryFolder temp = new TemporaryFolder();

    private static String body(String file, String from) {
        String text = Support.read("src/main/java/" + file);
        int at = text.indexOf(from);
        assertTrue(file + ": " + from, at >= 0);
        return text.substring(at, Math.min(text.length(), at + 500));
    }

    /** Catches a way that ends the process, or starts the game in it, no longer asking about the song: it would be lost. */
    @Test
    public void whatEndsTheProcessAsksFirst() {
        String port = "com/mh4u/port/", app = "io/github/popzol/heavenfall/app/";
        assertTrue(body(port + "SaveFolderActivity.java", "private void commit(").contains("SongGate.refuses(this)"));
        assertTrue(body(port + "SaveActivity.java", "private void stage(").contains("SongGate.refuses(this)"));
        assertTrue(body(port + "SaveActivity.java", "static String stageUndo(").contains("SongWork.isBusy()"));
        assertTrue(body(port + "ExtraImportActivity.java", "private void confirm(").contains("SongGate.refuses(this)"));
        assertTrue(body(app + "Actions.java", "static void play(").contains("SongGate.refuses(a)"));
        assertTrue(body(app + "Actions.java", "static void installByHand(").contains("SongGate.refuses(a)"));
        assertTrue(body(app + "StartGate.java", "public static StartCheck.Problem problem(").contains("SongWork.isBusy()"));
        assertTrue(body(app + "SelfUpdate.java", "gate.left(").contains("SongWork.isBusy()"));
        assertTrue(Support.read("src/main/java/" + app + "UpdateService.java").contains("SongWork.isBusy()"));
    }

    /** Catches an older mod taken as one with the songs, the path missed where two reads meet, or a mod that cannot be read. */
    @Test
    public void theModsCodeTellsWhetherItPlaysSongs() throws IOException {
        SongSettings settings = Support.songSettings();
        File mod = temp.newFolder("mod"), code = new File(mod, "exefs/code.bin");
        assertTrue("nothing is said of a mod that cannot be read", ModSongs.plays(mod, settings));
        assertTrue(code.getParentFile().mkdirs());
        byte[] path = "rom:/sound/bgm/custom/songs.bin".getBytes(StandardCharsets.US_ASCII);
        for (int at : new int[] {0, (1 << 18) - path.length, (1 << 18) - 5, (1 << 18), 600_000 - path.length}) {
            byte[] data = new byte[600_000];
            Arrays.fill(data, (byte) 'r');
            Files.write(code.toPath(), data);
            assertFalse(ModSongs.plays(mod, settings));
            System.arraycopy(path, 0, data, at, path.length);
            Files.write(code.toPath(), data);
            assertTrue("at " + at, ModSongs.plays(mod, settings));
        }
    }
}
