package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** The builder's logs of the last runs. */
public class RunLogsTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private static String text(File f) throws IOException {
        return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
    }

    private static void run(File dir, String name, int keep, String content) throws IOException {
        RunLogs.rotate(dir, name, keep);
        Files.write(new File(dir, name).toPath(), content.getBytes(StandardCharsets.UTF_8));
    }

    /**
     * Catches (A20) a log overwritten by the next run (the player's sixth attempt left only the sixth), a shift that
     * loses the newest, and a fourth log kept when three are asked for.
     */
    @Test
    public void theLastThreeRunsAreKeptNewestFirst() throws IOException {
        File dir = tmp.newFolder();
        for (int i = 1; i <= 5; i++) run(dir, "builder_log.txt", 3, "run " + i);
        assertEquals("run 5", text(new File(dir, "builder_log.txt")));
        assertEquals("run 4", text(new File(dir, "builder_log.txt.1")));
        assertEquals("run 3", text(new File(dir, "builder_log.txt.2")));
        assertFalse(new File(dir, "builder_log.txt.3").exists());
        assertEquals(3, dir.list().length);
    }

    /** Catches Share log's order and a log that is not there being listed. */
    @Test
    public void everyLogThereIsIsListedOldestFirst() throws IOException {
        File dir = tmp.newFolder();
        assertTrue(RunLogs.existing(dir, "builder_log.txt", 3).isEmpty());
        run(dir, "builder_log.txt", 3, "a");
        run(dir, "builder_log.txt", 3, "b");
        List<String> names = new ArrayList<>();
        for (File f : RunLogs.existing(dir, "builder_log.txt", 3)) names.add(f.getName());
        assertEquals(Arrays.asList("builder_log.txt.1", "builder_log.txt"), names);
    }

    /** Catches a run that cannot start because a log in the middle of the chain is missing, and a setting lowered. */
    @Test
    public void aGapAndALowerSettingAreHandled() throws IOException {
        File dir = tmp.newFolder();
        Files.write(new File(dir, "builder_log.txt").toPath(), "new".getBytes(StandardCharsets.UTF_8));
        Files.write(new File(dir, "builder_log.txt.2").toPath(), "old".getBytes(StandardCharsets.UTF_8));
        RunLogs.rotate(dir, "builder_log.txt", 3);
        assertEquals("new", text(new File(dir, "builder_log.txt.1")));
        assertFalse(new File(dir, "builder_log.txt").exists());
        assertFalse("the one that fell off the end", new File(dir, "builder_log.txt.2").exists());

        File small = tmp.newFolder();
        for (int i = 1; i <= 3; i++) run(small, "builder_log.txt", 3, "run " + i);
        run(small, "builder_log.txt", 1, "run 4");
        assertEquals("run 4", text(new File(small, "builder_log.txt")));
        assertEquals(1, small.list().length);
    }

    /** Catches a keep below one (it would delete the run that is about to write). */
    @Test(expected = IllegalArgumentException.class)
    public void keepsAtLeastOne() throws IOException {
        RunLogs.rotate(tmp.newFolder(), "builder_log.txt", 0);
    }
}
