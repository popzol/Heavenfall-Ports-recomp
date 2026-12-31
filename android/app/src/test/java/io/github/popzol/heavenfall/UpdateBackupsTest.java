package io.github.popzol.heavenfall;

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
import java.util.TreeSet;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * The backup an update makes of the save before it writes anything: one copy from updates at most, in a folder that
 * names the version it was taken from; the previous one goes only from its expected folder with its marker intact;
 * the import's copies (save_backups/<date>-import) and anything else are never touched.
 */
public class UpdateBackupsTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private File saveBackups;
    private File updates;
    private boolean hasSave = true;
    private IOException cutAfterFirstFile;
    private String saveText = "hunter A";

    /** A save of one file and the extdata with a sidecar, as {@code SaveFolder} copies them. */
    private final UpdateBackups.Source source = folder -> {
        if (!hasSave) return false;
        File data = new File(folder, "00126300/data");
        Files.createDirectories(data.toPath());
        Files.write(new File(data, "system").toPath(), saveText.getBytes(StandardCharsets.UTF_8));
        if (cutAfterFirstFile != null) throw cutAfterFirstFile;
        File ext = new File(folder, "00126300/extdata/user");
        Files.createDirectories(ext.toPath());
        Files.write(new File(ext, "hfxu1a").toPath(), new byte[] {1, 2, 3});
        return true;
    };

    @Before
    public void start() throws IOException {
        saveBackups = tmp.newFolder("save_backups");
        updates = new File(saveBackups, "update");
    }

    private UpdateBackups backups() {
        return new UpdateBackups(updates, source, () -> true);
    }

    @Test
    public void aDamagedSaveKeepsThePreviousUpdateCopy() throws Exception {
        File first = backups().make("v1", "1.4.0", 1_000_000_000_000L);
        File second = new UpdateBackups(updates, source, () -> false).make("v2", "1.4.0", 1_000_000_100_000L);
        assertTrue(first.exists());
        assertEquals(second, backups().expected());
    }

    @Test
    public void aReplacementInProgressDoesNotDisplaceTheLastCompleteCopy() throws IOException {
        File old = new File(tmp.newFolder(), "hfkeep100");
        File newer = new File(tmp.newFolder(), "hfkeep100");
        byte[] full = new byte[0xe000];
        full[full.length - 1] = 1;
        Files.write(old.toPath(), full);
        Files.write(newer.toPath(), new byte[17]);
        assertFalse(UpdateBackups.covers(newer, old));
        Files.write(newer.toPath(), new byte[full.length]);
        assertFalse(UpdateBackups.covers(newer, old));
        Files.write(newer.toPath(), full);
        assertTrue(UpdateBackups.covers(newer, old));
    }

    private String[] folders() {
        File[] kids = updates.listFiles(File::isDirectory);
        String[] names = kids == null ? new String[0] : Arrays.stream(kids).map(File::getName).toArray(String[]::new);
        Arrays.sort(names);
        return names;
    }

    private File importCopy() throws IOException {
        File copy = new File(saveBackups, "2026-11-30_10-00-00-import");
        Files.createDirectories(new File(copy, "00126300/data").toPath());
        Files.write(new File(copy, "00126300/data/system").toPath(), "the player's own".getBytes(StandardCharsets.UTF_8));
        return copy;
    }

    @Test
    public void theBackupHoldsTheSaveAndNamesTheVersionItWasTakenFrom() throws Exception {
        File made = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        assertNotNull(made);
        assertEquals("it sits in the updates folder", updates, made.getParentFile());
        assertTrue(made.getName(), made.getName().contains("v0.3.0"));
        assertTrue(made.getName(), made.getName().contains("1.1.0"));
        assertEquals("hunter A", new String(Files.readAllBytes(new File(made, "00126300/data/system").toPath()), StandardCharsets.UTF_8));
        assertTrue("the extdata's sidecars too", new File(made, "00126300/extdata/user/hfxu1a").isFile());
        assertEquals(made, backups().expected());
    }

    @Test
    public void aNewBackupRemovesThePreviousOneAndOnlyOneStays() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        saveText = "hunter B";
        File second = backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        assertFalse("the previous one is gone", first.exists());
        assertEquals(1, folders().length);
        assertTrue(second.getName(), second.getName().contains("v0.3.1"));
        assertEquals("hunter B", new String(Files.readAllBytes(new File(second, "00126300/data/system").toPath()), StandardCharsets.UTF_8));
    }

    @Test
    public void theImportsCopiesAndOtherFoldersAreNeverTouched() throws Exception {
        File imported = importCopy();
        File mine = new File(updates, "my own copy");
        Files.createDirectories(mine.toPath());
        Files.write(new File(mine, "note.txt").toPath(), new byte[] {9});
        backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        backups().make("v0.3.2", "1.1.2", 1_000_000_200_000L);
        assertTrue(new File(imported, "00126300/data/system").isFile());
        assertTrue(new File(mine, "note.txt").isFile());
        assertEquals("the folder of mine and the one backup", 2, folders().length);
    }

    @Test
    public void personalFilesAndUnmarkedPartialDirectoriesSurviveRotation() throws Exception {
        File old = backups().make("v1", "1.1", 1_000_000_000_000L);
        File personal = new File(old, "00126300/data/notes.txt");
        Files.createFile(personal.toPath());
        File partial = new File(updates, ".partial");
        assertTrue(partial.mkdir());
        backups().make("v2", "1.2", 1_000_000_200_000L);
        assertTrue(personal.isFile());
        assertTrue(partial.isDirectory());
    }

    @Test
    public void aPreviousOneMovedOrRenamedIsNotRemoved() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        File renamed = new File(updates, "kept by the player");
        assertTrue(first.renameTo(renamed));
        backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        assertTrue("the renamed one stays", new File(renamed, "00126300/data/system").isFile());
        assertEquals(2, folders().length);
    }

    @Test
    public void aPreviousOneWithoutItsMarkerIsNotRemoved() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        assertTrue(new File(first, UpdateBackups.MARKER).delete());
        backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        assertTrue("without its marker it is no longer ours", first.isDirectory());
        assertEquals(2, folders().length);
    }

    @Test
    public void aFolderCopiedFromAnotherOneWithItsMarkerIsNotTheExpectedOne() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        // the marker names the folder it marks: a copy of the marker into another folder marks nothing
        File other = new File(updates, "other");
        Files.createDirectories(other.toPath());
        Files.copy(new File(first, UpdateBackups.MARKER).toPath(), new File(other, UpdateBackups.MARKER).toPath());
        Files.write(new File(updates, UpdateBackups.POINTER).toPath(), "other".getBytes(StandardCharsets.UTF_8));
        assertNull(backups().expected());
        backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        assertTrue(other.isDirectory());
        assertTrue(first.isDirectory());
    }

    @Test
    public void aPointerOutsideTheUpdatesFolderRemovesNothing() throws Exception {
        File imported = importCopy();
        Files.createDirectories(updates.toPath());
        Files.write(new File(updates, UpdateBackups.POINTER).toPath(), "../2026-11-30_10-00-00-import".getBytes(StandardCharsets.UTF_8));
        Files.write(new File(imported, UpdateBackups.MARKER).toPath(), "heavenfall-update-backup 1\n".getBytes(StandardCharsets.UTF_8));
        assertNull(backups().expected());
        backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
        assertTrue(new File(imported, "00126300/data/system").isFile());
    }

    @Test
    public void aFailedCopyThrowsLeavesNoHalfBackupAndKeepsThePreviousOne() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        cutAfterFirstFile = new IOException("no space left");
        try {
            backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L);
            fail("a failed copy must be reported");
        } catch (IOException e) {
            assertEquals("no space left", e.getMessage());
        }
        assertTrue("the previous one is still there", first.isDirectory());
        assertEquals(first, backups().expected());
        assertEquals("no half copy is left", new TreeSet<>(Arrays.asList(first.getName())), new TreeSet<>(Arrays.asList(folders())));
    }

    @Test
    public void withoutASaveNothingIsMadeAndNothingIsRemoved() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        hasSave = false;
        assertNull(backups().make("v0.3.1", "1.1.1", 1_000_000_100_000L));
        assertTrue(first.isDirectory());
        assertEquals(1, folders().length);
    }

    @Test
    public void aVersionNeverLeavesTheUpdatesFolder() throws Exception {
        File made = backups().make("../../v0/3\\x", "1.1.0 beta", 1_000_000_000_000L);
        assertEquals(updates, made.getParentFile());
        assertTrue(made.isDirectory());
    }

    @Test
    public void twoBackupsInTheSameSecondDoNotCollide() throws Exception {
        File first = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        File second = backups().make("v0.3.0", "1.1.0", 1_000_000_000_000L);
        assertFalse(first.equals(second));
        assertEquals(1, folders().length);
        assertTrue(second.isDirectory());
    }
}
