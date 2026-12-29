package com.mh4u.port;

import static org.junit.Assert.*;

import io.github.popzol.heavenfall.SaveIO;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class SaveFolderTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private File[] parts(File root, String title) {
        return new File[]{new File(SaveFolder.dataDir(root, title), "system"),
                new File(SaveFolder.dataDir(root, title), "user1"), SaveFolder.metaFile(root, title),
                new File(SaveFolder.extDir(root, title), "user/card")};
    }

    private void check(File root, int expected) throws IOException {
        for (String t : SaveFolder.TITLES)
            for (File f : parts(root, t)) assertArrayEquals(new byte[]{(byte) expected}, Files.readAllBytes(f.toPath()));
    }

    @Test public void failedFolderSelectionRestoresBothRegionsAndCanRetry() throws IOException {
        File root = tmp.newFolder("live"), source = tmp.newFolder("incoming");
        for (String t : SaveFolder.TITLES) {
            for (File f : parts(root, t)) SaveIO.write(f, new byte[]{1});
            for (File f : parts(source, t)) SaveIO.write(f, new byte[]{2});
        }
        try {
            SaveFolder.copySave(source, root, () -> {
                check(root, 2);
                throw new IOException("setting");
            });
            fail("should report failed folder change");
        } catch (IOException expected) {
            assertEquals("setting", expected.getMessage());
        }
        check(root, 1);
        SaveFolder.copySave(source, root, () -> {});
        check(root, 2);
    }

    @Test public void incompleteMigrationDoesNotPublishASave() throws IOException {
        File root = tmp.newFolder("from"), dst = tmp.newFolder("to");
        File src = new File(root, "sdmc");
        assertTrue(src.mkdir());
        File good = new File(src, "system");
        SaveIO.write(good, new byte[]{9});
        File incomplete = new File(src.getPath()) {
            @Override public File[] listFiles() { return new File[]{good, new File(this, "missing")}; }
        };
        File live = new File(dst, "sdmc");
        try {
            AppHome.copyTree(incomplete, live, new int[1]);
            fail("expected migration failure");
        } catch (IOException expected) {
            assertFalse(live.exists());
            assertTrue(good.exists());
        }
        AppHome.copyTree(src, live, new int[1]);
        assertArrayEquals(new byte[]{9}, Files.readAllBytes(new File(live, "system").toPath()));
    }

    @Test public void keepExtdataEvenWithoutSystem() throws IOException {
        File root = tmp.newFolder("incomplete"), keep = tmp.newFolder("backup");
        SaveIO.write(new File(SaveFolder.extDir(root, "00126300"), "user/card"), new byte[]{7});
        assertTrue(SaveFolder.copySaveInto(root, keep));
        assertArrayEquals(new byte[]{7}, Files.readAllBytes(new File(keep, "00126300/extdata/user/card").toPath()));
    }
}
