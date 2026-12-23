package io.github.popzol.heavenfall;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.Map;
import java.util.SortedMap;
import java.util.TreeMap;
import java.util.zip.CRC32;

/**
 * The index of the player's songs, {@code songs.bin}, which the game reads once per session. Little endian; the layout is
 * Heavenfall's docs/music/battle_music.md, "Custom songs" (its Python twin: {@code core/music/custom/index.py}).
 */
public final class SongIndex {
    public static final int MAX_SLOTS = 128;
    public static final int NAME_UNITS = 24;
    static final int HEADER = 16, ENTRY = 64;
    private static final int MAGIC = 0x53434648;   // "HFCS"
    private static final int VERSION = 1, USED = 1;
    private static final long U32 = 0xFFFFFFFFL;

    /** A used slot. */
    public static final class Entry {
        /** The name as the game shows it. */
        public final String name;
        /** The size of the slot's file in bytes. */
        public final long size;
        /** The song's number, never given to another one. */
        public final long number;

        public Entry(String name, long size, long number) {
            if (name.length() > NAME_UNITS) throw new IllegalArgumentException("a name of " + name.length() + " units");
            if (size < 0 || size > U32 || number < 0 || number > U32) throw new IllegalArgumentException("size or number");
            this.name = name;
            this.size = size;
            this.number = number;
        }
    }

    private SongIndex() {
    }

    /** songs.bin for {@code entries} (by slot); the other slots are zeros. */
    public static byte[] build(Map<Integer, Entry> entries, int slots) {
        if (slots < 0 || slots > MAX_SLOTS) throw new IllegalArgumentException("slots " + slots);
        ByteBuffer b = ByteBuffer.allocate(HEADER + slots * ENTRY).order(ByteOrder.LITTLE_ENDIAN);
        for (Map.Entry<Integer, Entry> e : entries.entrySet()) {
            int slot = e.getKey();
            if (slot < 0 || slot >= slots) throw new IllegalArgumentException("slot " + slot);
            int at = HEADER + slot * ENTRY;
            Entry song = e.getValue();
            b.put(at, (byte) USED).put(at + 1, (byte) song.name.length());
            for (int i = 0; i < song.name.length(); i++) b.putChar(at + 2 + 2 * i, song.name.charAt(i));
            b.putInt(at + 52, (int) song.size).putInt(at + 56, (int) song.number);
        }
        b.putInt(0, MAGIC).putShort(4, (short) VERSION).putShort(6, (short) HEADER).putShort(8, (short) ENTRY)
                .putShort(10, (short) slots).putInt(12, (int) crc(b.array(), HEADER));
        return b.array();
    }

    /**
     * The used slots of an index, or null for bytes the game would not take as one: the game's own rule, part by part
     * (Heavenfall's docs/music/custom_songs.md, "The rule for an index"). Longer entries of a later version of the tools
     * are read by their first fields; a name's length past its room is read as the room.
     */
    public static SortedMap<Integer, Entry> parse(byte[] data) {
        if (data == null || data.length < HEADER) return null;
        ByteBuffer b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        int header = b.getShort(6) & 0xFFFF, size = b.getShort(8) & 0xFFFF, slots = b.getShort(10) & 0xFFFF;
        if (b.getInt(0) != MAGIC || b.getShort(4) != VERSION || header != HEADER || size < ENTRY || slots > MAX_SLOTS
                || data.length != header + (long) slots * size || (b.getInt(12) & U32) != crc(data, header)) return null;
        SortedMap<Integer, Entry> found = new TreeMap<>();
        for (int slot = 0; slot < slots; slot++) {
            int at = header + slot * size;
            if ((b.get(at) & USED) == 0) continue;
            int units = Math.min(b.get(at + 1) & 0xFF, NAME_UNITS);
            found.put(slot, new Entry(new String(data, at + 2, 2 * units, StandardCharsets.UTF_16LE),
                    b.getInt(at + 52) & U32, b.getInt(at + 56) & U32));
        }
        return found;
    }

    private static long crc(byte[] data, int from) {
        CRC32 crc = new CRC32();
        crc.update(data, from, data.length - from);
        return crc.getValue();
    }
}
