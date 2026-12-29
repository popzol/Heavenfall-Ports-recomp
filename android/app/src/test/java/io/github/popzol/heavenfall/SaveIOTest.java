package io.github.popzol.heavenfall;

import static org.junit.Assert.*;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class SaveIOTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private File file(String name, int value) throws IOException {
        File f = new File(tmp.getRoot(), name);
        SaveIO.write(f, new byte[]{(byte) value});
        return f;
    }

    private void fails(SaveIO.Finish work) {
        try {
            work.run();
            fail("expected a disk error");
        } catch (IOException expected) {
            // Expected.
        }
    }

    @Test public void shortWriteFullDiskAndFailedSyncPreserveDestination() throws IOException {
        File dst = file("save_folder.txt", 1);
        fails(() -> SaveIO.replace(dst, 2, out -> out.write(2)));
        fails(() -> SaveIO.replace(dst, 1, out -> { out.write(2); throw new IOException("full"); }));
        fails(() -> SaveIO.replace(dst, 1, out -> { out.write(2); out.close(); }));
        assertArrayEquals(new byte[]{1}, Files.readAllBytes(dst.toPath()));
        assertEquals(1, tmp.getRoot().list().length);
        SaveIO.copy(file("incoming", 3), dst);
        assertArrayEquals(new byte[]{3}, Files.readAllBytes(dst.toPath()));
    }

    @Test public void laterRenameAndFolderSettingFailuresRestoreEveryPart() throws IOException {
        File data = file("live/user1", 1), ext = file("live/extdata", 2);
        File first = file("incoming/user1", 3), last = new File(tmp.getRoot(), "incoming/extdata");
        for (boolean marker : new boolean[]{false, true}) {
            if (marker) file("incoming/extdata", 4);
            SaveIO.Transfer transfer = new SaveIO.Transfer();
            transfer.add(first, data, new File(tmp.getRoot(), "old/user1"));
            transfer.add(last, ext, new File(tmp.getRoot(), "old/extdata"));
            fails(() -> transfer.install(() -> { assertTrue(marker); throw new IOException("marker"); }));
            assertArrayEquals(new byte[]{1}, Files.readAllBytes(data.toPath()));
            assertArrayEquals(new byte[]{2}, Files.readAllBytes(ext.toPath()));
            assertTrue(first.exists());
        }
    }

    @Test public void neverOverwriteRecoveryOrPublishAnUnreadableTree() throws IOException {
        File data = file("live/system", 1), old = file("old/system", 2);
        SaveIO.Transfer transfer = new SaveIO.Transfer();
        transfer.add(file("incoming/system", 3), data, old);
        fails(() -> transfer.install(() -> {}));
        assertArrayEquals(new byte[]{2}, Files.readAllBytes(old.toPath()));
        File unreadable = new File(data.getParent()) {
            @Override public File[] listFiles() { return null; }
        };
        fails(() -> SaveIO.copyTree(unreadable, new File(tmp.getRoot(), "backup")));
        fails(() -> SaveIO.checkLength(new ByteArrayInputStream(new byte[4]), 5));
        SaveIO.checkLength(new ByteArrayInputStream(new byte[5]), 5);
    }
}
