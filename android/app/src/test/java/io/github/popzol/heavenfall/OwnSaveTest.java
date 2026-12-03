package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** Which save a mod plays on (its exheader's extdata id) and the mark of the move an update owes. */
public class OwnSaveTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private File exheader(long id, int size) throws Exception {
        byte[] b = new byte[size];
        for (int i = 0; i < 8 && 0x230 + i < size; i++) b[0x230 + i] = (byte) (id >>> (8 * i));
        File f = tmp.newFile();
        Files.write(f.toPath(), b);
        return f;
    }

    /** Catches the id read at another place or with another byte order (Heavenfall's own_exheader writes a u64 LE). */
    @Test
    public void theExheadersExtdataIdIsRead() throws Exception {
        assertEquals(0x69694, OwnSave.extdataId(exheader(0x69694, 0x800)));
        assertEquals(0x1263, OwnSave.extdataId(exheader(0x1263, 0x800)));
        assertEquals("a cut exheader is no answer", -1, OwnSave.extdataId(exheader(0x69694, 0x400)));
        assertEquals("no mod", -1, OwnSave.extdataId(new File(tmp.getRoot(), "none")));
    }

    /** Catches MH4U's or MH4G's own save taken for an edition's (a move over the game's own save). */
    @Test
    public void onlyAnEditionsIdIsAnOwnSave() {
        assertTrue(OwnSave.isOwn(0x69694));
        assertTrue(OwnSave.isOwn(0x69692));
        assertFalse(OwnSave.isOwn(0x1263));
        assertFalse(OwnSave.isOwn(0x1261));
        assertFalse(OwnSave.isOwn(0x11D7));
        assertFalse(OwnSave.isOwn(0));
        assertFalse(OwnSave.isOwn(-1));
        assertFalse("another game's extdata beside them", OwnSave.isOwn(0x1234));
        assertEquals("the engine's folder name", "00069694", OwnSave.folder(0x69694));
        assertEquals(0x69694, OwnSave.idOf("00069694"));
        assertEquals(-1, OwnSave.idOf("00001263"));
        assertEquals(-1, OwnSave.idOf("0006969"));
        assertEquals(SaveTransfer.USA, OwnSave.region(0x69694));
        assertEquals(SaveTransfer.EUR, OwnSave.region(0x69693));
        assertEquals(SaveTransfer.JPN, OwnSave.region(0x69696));
    }

    /** Catches a mark made by any install but the one from MH4U's save to an own one, or one that does not read back. */
    @Test
    public void theMarkIsMadeOnlyFromTheGamesSaveToAnOwnOne() throws Exception {
        File installed = new File(tmp.getRoot(), "installed.json");
        assertFalse(OwnSave.markIfMoving(installed, -1, 0x69694));      // a fresh install
        assertFalse(OwnSave.markIfMoving(installed, 0x69694, 0x69694)); // between own-save sets
        assertFalse(OwnSave.markIfMoving(installed, 0x1263, 0x1263));   // between sets on MH4U's save
        assertEquals(-1, OwnSave.pending(installed));
        assertTrue(OwnSave.markIfMoving(installed, 0x1263, 0x69694));
        assertEquals(0x69694, OwnSave.pending(installed));
        assertEquals("own=00069694\n", new String(Files.readAllBytes(OwnSave.mark(installed).toPath()),
                StandardCharsets.UTF_8));
        OwnSave.clear(installed);
        assertEquals(-1, OwnSave.pending(installed));
        Files.write(OwnSave.mark(installed).toPath(), "own=00001263\n".getBytes(StandardCharsets.UTF_8));
        assertEquals("a mark naming MH4U's own save is none", -1, OwnSave.pending(installed));
    }
}
