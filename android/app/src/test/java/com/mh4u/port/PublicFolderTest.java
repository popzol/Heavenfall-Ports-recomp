package com.mh4u.port;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class PublicFolderTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    @Test
    public void migrationChoosesTheFolderThatStillHasHunters() throws Exception {
        File home = tmp.newFolder("private"), ext = tmp.newFolder("external"), active = new File(home,"user");
        File original = new File(ext,"user"), selector = new File(home,"save_folder.txt");
        File source = SaveFolder.dataDir(original,"00126100");
        assertTrue(source.mkdirs());
        Files.write(new File(source,"system").toPath(),new byte[512]);
        Files.write(new File(source,"user1").toPath(),new byte[81408]);
        AppHome.keepHunters(home,active,ext);
        assertEquals(original.getAbsolutePath(),AppHome.read(selector));
        assertFalse(active.exists());
        AppHome.write(selector,active.getAbsolutePath());
        File dst = SaveFolder.dataDir(active,"00126300");
        assertTrue(dst.mkdirs());
        Files.write(new File(dst,"system").toPath(),new byte[512]);
        Files.write(new File(dst,"user2").toPath(),new byte[81408]);
        AppHome.keepHunters(home,active,ext);
        assertEquals(active.getAbsolutePath(),AppHome.read(selector));
    }

    @Test
    public void onlySyncCopiesAreOffered() {
        assertEquals(null,SaveFolder.base("user1.notes"));
        assertEquals("user2",SaveFolder.base("user2 (1)"));
    }

    @Test
    public void testBackupsCannotReplaceOrPruneThePlayersCopies() throws Exception {
        File documents = tmp.newFolder("Documents");
        String app = "io.github.popzol.heavenfall";
        File player = PublicFolder.location(app, documents, null);
        File debug = PublicFolder.location(app + ".test", documents, null);
        assertEquals(new File(documents, "MH4UHeavenfall"), player);
        assertEquals(new File(documents, "MH4UHeavenfallTest"), debug);
        assertEquals(debug, PublicFolder.location(app + ".test", documents, player));
        File shared = tmp.newFolder("chosen");
        assertEquals(shared, PublicFolder.location(app, documents, shared));
        assertEquals(new File(shared, debug.getName()), PublicFolder.location(app + ".test", documents, shared));

        String first = "2026-01-01_1200_daily";
        File original = new File(new File(player, "backups"), first);
        assertTrue(original.mkdirs());
        File backups = new File(debug, "backups");
        assertTrue(new File(backups, first).mkdirs());
        for (int i = 1; i <= SaveBackup.KEEP + 1; i++) {
            File made = new File(backups, "2026-01-01_120" + i + "_daily");
            assertTrue(made.mkdirs());
            assertTrue(new File(made, ".heavenfall-backup").createNewFile());
        }
        SaveBackup.prune(backups, "_daily");
        assertFalse(new File(backups, "2026-01-01_1201_daily").exists());
        assertTrue(new File(backups, "2026-01-01_1202_daily").isDirectory());
        assertTrue(new File(backups, first).exists());
        assertTrue(original.isDirectory());
    }
}
