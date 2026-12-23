package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.SortedMap;
import java.util.TreeMap;
import java.util.zip.CRC32;

import org.junit.Test;

/** songs.bin against the frozen layout (Heavenfall's docs/music/battle_music.md, "Custom songs"), laid here by hand. */
public class SongIndexTest {
    private static void little(ByteArrayOutputStream out, long value, int bytes) {
        for (int i = 0; i < bytes; i++) out.write((int) (value >> 8 * i));
    }

    private static byte[] entry(String name, long size, long number) {
        ByteArrayOutputStream e = new ByteArrayOutputStream();
        e.write(1);                                             // +0 flags: used
        e.write(name.length());                                 // +1 name length
        byte[] units = Arrays.copyOf(name.getBytes(StandardCharsets.UTF_16LE), 48);
        e.write(units, 0, 48);                                  // +2 the name, 24 units
        little(e, 0, 2);                                        // +50
        little(e, size, 4);                                     // +52
        little(e, number, 4);                                   // +56
        little(e, 0, 4);                                        // +60
        return e.toByteArray();
    }

    /** An index of {@code header} + {@code size}-byte entries, {@code extra} bytes added to each. */
    private static byte[] index(int version, int headerSize, int entrySize, byte[]... entries) {
        ByteArrayOutputStream rest = new ByteArrayOutputStream(), out = new ByteArrayOutputStream();
        for (byte[] e : entries) rest.write(e, 0, e.length);
        CRC32 crc = new CRC32();
        byte[] after = Arrays.copyOf(new byte[headerSize - 16], headerSize - 16 + rest.size());
        System.arraycopy(rest.toByteArray(), 0, after, headerSize - 16, rest.size());
        crc.update(after);
        for (char c : "HFCS".toCharArray()) out.write(c);       // +0x00
        little(out, version, 2);                                // +0x04
        little(out, headerSize, 2);                             // +0x06
        little(out, entrySize, 2);                              // +0x08
        little(out, entries.length, 2);                         // +0x0A
        little(out, crc.getValue(), 4);                         // +0x0C, of everything after the header
        out.write(after, 0, after.length);
        return out.toByteArray();
    }

    /** Catches a field out of its place, the wrong byte order, a CRC over other bytes or an unused slot not all zeros. */
    @Test
    public void theBytesAreTheFrozenLayouts() {
        TreeMap<Integer, SongIndex.Entry> songs = new TreeMap<>();
        songs.put(0, new SongIndex.Entry("Año", 0x01020304L, 7));
        songs.put(2, new SongIndex.Entry("123456789012345678901234", 0xFFFFFFFFL, 0xFFFFFFFEL));
        byte[] expected = index(1, 16, 64, entry("Año", 0x01020304L, 7), new byte[64],
                entry("123456789012345678901234", 0xFFFFFFFFL, 0xFFFFFFFEL));
        byte[] built = SongIndex.build(songs, 3);
        assertArrayEquals(expected, built);
        SortedMap<Integer, SongIndex.Entry> read = SongIndex.parse(built);
        assertEquals(songs.keySet(), read.keySet());
        assertEquals("Año", read.get(0).name);
        assertEquals(0xFFFFFFFFL, read.get(2).size);
        assertEquals(0xFFFFFFFEL, read.get(2).number);
        assertEquals(16 + 128 * 64, SongIndex.build(new TreeMap<>(), 128).length);
    }

    /** Catches an index the game refuses taken as good here, and one of a later tool with longer entries refused. */
    @Test
    public void whatTheGameRefusesIsRefused() {
        byte[] good = index(1, 16, 64, entry("a", 1, 1));
        assertEquals(1, SongIndex.parse(good).size());
        assertEquals("a", SongIndex.parse(index(1, 16, 72, Arrays.copyOf(entry("a", 1, 1), 72))).get(0).name);
        assertNull("a longer header", SongIndex.parse(index(1, 24, 64, entry("a", 1, 1))));
        assertNull("bytes after its end", SongIndex.parse(Arrays.copyOf(good, good.length + 1)));
        assertNull("another version", SongIndex.parse(index(2, 16, 64, entry("a", 1, 1))));
        assertNull("cut", SongIndex.parse(Arrays.copyOf(good, good.length - 1)));
        assertNull("no header", SongIndex.parse(new byte[15]));
        assertNull("no file", SongIndex.parse(null));
        byte[] changed = good.clone();
        changed[20]++;
        assertNull("a wrong CRC", SongIndex.parse(changed));
        byte[] magic = good.clone();
        magic[0] = 'X';
        assertNull("another magic", SongIndex.parse(magic));
        byte[] longName = entry("a", 1, 1);
        longName[1] = 25;
        assertEquals("a name past its room is read as the room", SongIndex.NAME_UNITS,
                SongIndex.parse(index(1, 16, 64, longName)).get(0).name.length());
    }
}
