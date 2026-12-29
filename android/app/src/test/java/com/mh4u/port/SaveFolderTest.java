package com.mh4u.port;

import static org.junit.Assert.*;

import io.github.popzol.heavenfall.Records;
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

    @Test public void absentPartsDoNotFollowAnUnrelatedHunter() throws IOException {
        File root = tmp.newFolder("live"), source = tmp.newFolder("incoming");
        String title = "00126300";
        for (File f : parts(root, title)) SaveIO.write(f, new byte[]{1});
        SaveIO.write(parts(source, title)[0], new byte[]{2});
        SaveFolder.copySave(source, root, () -> {});
        assertFalse(SaveFolder.metaFile(root, title).exists());
        assertFalse(SaveFolder.extDir(root, title).exists());
        AppHome.copyTree(new File(source, "sdmc"), new File(root, "sdmc"), new int[1]);
        SaveIO.write(parts(source, title)[1], new byte[]{3});
        AppHome.copyTree(new File(source, "sdmc"), new File(root, "sdmc"), new int[1]);
        assertFalse(parts(root, title)[1].exists());
    }

    @Test public void aDailyLookingFolderWithoutOurMarkerIsPersonal() throws IOException {
        File dir = tmp.newFolder("daily");
        for (int n = 1; n <= 8; n++) SaveIO.write(new File(dir, "2000-01-0" + n + "_0000_daily-personal/user1"), new byte[]{1});
        for (File folder : dir.listFiles())
            SaveIO.write(new File(folder, ".mh4u-backup"), "unrelated".getBytes(java.nio.charset.StandardCharsets.UTF_8));
        SaveBackup.prune(dir, "_daily");
        assertEquals(8, dir.list().length);
    }

    @Test public void pendingInstructionsAreBoundToTheSelectedRoot() throws IOException {
        File root = tmp.newFolder("root"), other = tmp.newFolder("other"), ready = tmp.newFile("ready");
        SaveIO.write(ready, root.getAbsolutePath().getBytes(java.nio.charset.StandardCharsets.UTF_8));
        SaveFolder.checkTarget(ready, root, null);
        try {
            SaveFolder.checkTarget(ready, root, root);
            fail("disconnected storage should block a pending import");
        } catch (IOException expected) {
            assertFalse(new File(root, "sdmc").exists());
        }
        try {
            SaveFolder.checkTarget(ready, other, null);
            fail("instruction followed a different save");
        } catch (IOException expected) {
            assertTrue(ready.isFile());
        }
    }

    @Test public void interruptedDlcReplacementRestoresInstalledContent() throws IOException {
        File root = tmp.newFolder("dlc");
        DlcImport.Title title = new DlcImport.Title();
        title.folder = tmp.newFolder("copy");
        String path = "content/00000000.tmd";
        File live = new File(DlcImport.target(root, title), path);
        SaveIO.write(live, new byte[]{1});
        try {
            DlcImport.install(title, root, null);
            fail("source metadata missing");
        } catch (IOException expected) {
            assertArrayEquals(new byte[]{1}, Files.readAllBytes(live.toPath()));
        }
        SaveIO.write(new File(title.folder, path), new byte[]{2});
        class Cut extends Error {}
        Records.setFolderSync(dir -> {
            if (new File(root, ".mh4n-txn").exists() && !live.exists()) throw new Cut();
        });
        try {
            DlcImport.install(title, root, null);
            fail("no cut after displacing the installed content");
        } catch (Cut cut) {
            assertFalse(live.exists());
        } finally {
            Records.setFolderSync(null);
        }
        SaveFolder.recover(root);
        assertArrayEquals(new byte[]{1}, Files.readAllBytes(live.toPath()));
    }

    @Test public void keepExtdataEvenWithoutSystem() throws IOException {
        File root = tmp.newFolder("incomplete"), keep = tmp.newFolder("backup");
        SaveIO.write(new File(SaveFolder.extDir(root, "00126300"), "user/card"), new byte[]{7});
        assertTrue(SaveFolder.copySaveInto(root, keep));
        assertArrayEquals(new byte[]{7}, Files.readAllBytes(new File(keep, "00126300/extdata/user/card").toPath()));
    }
}
