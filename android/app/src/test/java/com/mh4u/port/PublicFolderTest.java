package com.mh4u.port;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class PublicFolderTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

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
        for (int i = 1; i <= SaveBackup.KEEP; i++) {
            assertTrue(new File(backups, "2026-01-01_120" + i + "_daily").mkdirs());
        }
        SaveBackup.prune(backups, "_daily");
        assertFalse(new File(backups, first).exists());
        assertTrue(original.isDirectory());
    }
}
