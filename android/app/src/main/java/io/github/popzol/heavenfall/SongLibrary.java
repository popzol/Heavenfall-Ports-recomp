package io.github.popzol.heavenfall;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.SortedMap;
import java.util.TreeMap;

/**
 * The player's own songs on disk, in two places:
 *
 * <ul>
 *   <li>the record ({@link #RECORD}), in the app's own storage: which song is in each slot and its title as typed, the
 *       slots that were freed and when (the one freed longest ago first) and the next song's number. It decides;</li>
 *   <li>a mod folder of their own ({@link LauncherMod#SONGS}), for the game: each slot's {@code cNNN.mca} and the index
 *       {@code songs.bin} under its {@code romfs/}. The index is made from the record.</li>
 * </ul>
 *
 * <p>A saved playlist or a fight's choice keeps a slot's number, not the song: a new song takes a slot that was never
 * used, and a freed one only when none is left. So the record is not in the mod folder, which the game's Mods page can
 * remove: after that its songs are gone and their slots are freed, not new. A record that cannot be read, or that a later
 * app wrote, stops every change ({@link DamagedException}): it is never written over.
 *
 * <p>Every file is written under a temporary name and renamed. A new song is noted in the record first, then its file is
 * put in place, then the record and the index take it: a stop at any moment leaves either the song whole or a note that is
 * dropped. {@link #repair} finishes what a stop left, before the page shows the songs and before the game starts.
 */
public final class SongLibrary {
    public static final String RECORD = "songs.json";
    /** Where the record was before: at the root of the songs' mod folder. */
    static final String OLD_RECORD = "library.json";
    private static final String TEMP = ".tmp";
    private static final int FORMAT = 1;
    private static final int MAX_INDEX_BYTES = 1 << 20;
    private static final Object LOCK = new Object();   // one change at a time in the whole app

    /** A song in its slot. */
    public static final class Song {
        public final int slot;
        /** The title as typed, or the file's. */
        public final String title;
        /** The name the game shows. */
        public final String name;
        public final long size, number;
        /** The slot's file is not there, or not the one that was made: the game does not play it. */
        public final boolean broken;

        Song(int slot, String title, String name, long size, long number, boolean broken) {
            this.slot = slot;
            this.title = title;
            this.name = name;
            this.size = size;
            this.number = number;
            this.broken = broken;
        }
    }

    /** There is no slot for one more song. */
    public static final class FullException extends IOException {
        FullException() {
            super("no slot left");
        }
    }

    /** The record is there and this app does not understand it: nothing is changed, and nothing may be. */
    public static final class DamagedException extends IOException {
        /** A later app wrote it: this one has to be updated. */
        public final boolean later;

        DamagedException(boolean later, String why) {
            super(why);
            this.later = later;
        }
    }

    /** A song as the record has it. */
    private static final class Saved {
        final int slot;
        final long number, size;
        final String title;

        Saved(int slot, long number, String title, long size) {
            this.slot = slot;
            this.number = number;
            this.title = title;
            this.size = size;
        }
    }

    private final File folder, record;
    private final SongSettings settings;
    private final SongFont font;

    private final TreeMap<Integer, Saved> songs = new TreeMap<>();
    private final Map<Integer, Long> freed = new LinkedHashMap<>();   // slot -> when, in seconds since 1970 (0: not known)
    private long nextNumber;
    private Saved coming;       // noted, its file not known to be in place
    private boolean known;      // there is a record, here or in the old place
    private boolean changed;    // what was read is not what the record says

    /** {@code folder}: the songs' mod folder; {@code record}: the record's file, outside any mod folder. */
    public SongLibrary(File folder, File record, SongSettings settings, SongFont font) {
        this.folder = folder;
        this.record = record;
        this.settings = settings;
        this.font = font;
    }

    /** The songs, by slot; nothing is written. */
    public List<Song> list() throws DamagedException {
        synchronized (LOCK) {
            load();
            return songs();
        }
    }

    /** The songs of the game's index alone, for a record that cannot be read: what the game still plays. */
    public List<Song> played() {
        synchronized (LOCK) {
            SortedMap<Integer, SongIndex.Entry> index = SongIndex.parse(bytes(indexFile()));
            List<Song> list = new ArrayList<>();
            if (index == null) return list;
            for (Map.Entry<Integer, SongIndex.Entry> e : index.entrySet()) {
                SongIndex.Entry s = e.getValue();
                if (e.getKey() < settings.slots) {
                    list.add(new Song(e.getKey(), s.name, s.name, s.size, s.number, slotFile(e.getKey()).length() != s.size));
                }
            }
            return list;
        }
    }

    /**
     * Puts right what a stop, a removed folder or a damaged index left, with the game closed: the record moved from its old
     * place, the half-written files and the files of freed slots taken out, and the index written again when it is not the
     * record's. A file nothing knows of stays. The songs, by slot.
     */
    public List<Song> repair() throws IOException {
        synchronized (LOCK) {
            load();
            if (!known && songs.isEmpty() && freed.isEmpty()) return songs();
            if (changed) writeRecord();
            Files.deleteIfExists(new File(folder, OLD_RECORD).toPath());
            File[] files = indexFile().getParentFile().listFiles();
            if (files == null && songs.isEmpty()) return songs();
            if (files != null) {
                for (File f : files) if (halfWritten(f.getName())) Files.deleteIfExists(f.toPath());
                for (int slot : freed.keySet()) Files.deleteIfExists(slotFile(slot).toPath());
            }
            writeIndex();
            return songs();
        }
    }

    /** The number the next song gets. */
    public long nextNumber() throws DamagedException {
        synchronized (LOCK) {
            load();
            return nextNumber;
        }
    }

    /** The song made in {@code made} (a checked .mca, copied) into the next slot. */
    public Song add(File made, String title) throws IOException {
        synchronized (LOCK) {
            load();
            int slot = nextSlot();
            if (slot < 0) throw new FullException();
            Saved song = new Saved(slot, nextNumber++, SongNames.shortened(title), made.length());
            File target = slotFile(slot);
            Files.deleteIfExists(target.toPath());   // (a freed slot's: the note below is judged by the file's size)
            coming = song;
            writeRecord();
            makeFolder(target.getParentFile());
            try (InputStream in = new FileInputStream(made)) {
                replace(target, in);
            }
            if (target.length() != song.size) throw new IOException("cut short: " + target);
            take(song);
            writeRecord();
            Files.deleteIfExists(new File(folder, OLD_RECORD).toPath());
            writeIndex();
            return song(song);
        }
    }

    /** Another title for a slot's song; null when the slot has none. */
    public Song rename(int slot, String title) throws IOException {
        synchronized (LOCK) {
            load();
            Saved old = songs.get(slot);
            if (old == null) return null;
            Saved song = new Saved(slot, old.number, SongNames.shortened(title), old.size);
            songs.put(slot, song);
            writeRecord();
            writeIndex();
            return song(song);
        }
    }

    public void remove(int slot) throws IOException {
        synchronized (LOCK) {
            load();
            if (songs.remove(slot) == null) return;
            freed.put(slot, now());
            writeRecord();
            writeIndex();
            Files.deleteIfExists(slotFile(slot).toPath());
        }
    }

    // ---- the slots

    /**
     * The first slot that was never used, else the one freed longest ago; -1 when every slot has a song. A slot with a file
     * nothing knows of is taken last.
     */
    private int nextSlot() {
        int strange = -1;
        for (int slot = 0; slot < settings.slots; slot++) {
            if (songs.containsKey(slot) || freed.containsKey(slot)) continue;
            if (!slotFile(slot).exists()) return slot;
            if (strange < 0) strange = slot;
        }
        return freed.isEmpty() ? strange : freed.keySet().iterator().next();
    }

    private void take(Saved song) {
        songs.put(song.slot, song);
        freed.remove(song.slot);
        coming = null;
    }

    private List<Song> songs() {
        List<Song> list = new ArrayList<>();
        for (Saved s : songs.values()) list.add(song(s));
        return Collections.unmodifiableList(list);
    }

    private Song song(Saved s) {
        return new Song(s.slot, s.title, SongNames.gameName(s.title, s.slot, font, settings), s.size, s.number, !whole(s));
    }

    private boolean whole(Saved s) {
        return s.size > 0 && slotFile(s.slot).length() == s.size;
    }

    private static long now() {
        return System.currentTimeMillis() / 1000;
    }

    // ---- the files

    private File slotFile(int slot) {
        return new File(folder, "romfs/" + settings.slotPath(slot));
    }

    private File indexFile() {
        return new File(folder, "romfs/" + settings.indexPath());
    }

    /** A temporary file of {@link #replace}: a slot's or the index's. */
    private boolean halfWritten(String name) {
        if (!name.endsWith(TEMP)) return false;
        String of = name.substring(0, name.length() - TEMP.length());
        if (of.equals(indexFile().getName())) return true;
        for (int slot = 0; slot < settings.slots; slot++) if (of.equals(slotFile(slot).getName())) return true;
        return false;
    }

    private void load() throws DamagedException {
        songs.clear();
        freed.clear();
        nextNumber = 1;
        coming = null;
        File old = new File(folder, OLD_RECORD), from = record.exists() ? record : old.exists() ? old : null;
        known = from != null;
        changed = from != record;
        SortedMap<Integer, SongIndex.Entry> index = SongIndex.parse(bytes(indexFile()));
        if (index == null) index = Collections.emptySortedMap();
        if (known) read(from, index);
        if (coming != null) {
            if (whole(coming)) take(coming);
            coming = null;
            changed = true;
        }
        // the folder was taken out (the Mods page's Remove) with the mods' own still there: its songs are gone, their slots used
        if (!songs.isEmpty() && !folder.exists() && folder.getParentFile().isDirectory()) {
            for (int slot : songs.keySet()) freed.put(slot, now());
            songs.clear();
            changed = true;
        }
        // the index knows a song the record does not (the record was lost): kept under its name, or its slot counted as used
        for (Map.Entry<Integer, SongIndex.Entry> e : index.entrySet()) {
            int slot = e.getKey();
            SongIndex.Entry s = e.getValue();
            if (slot >= settings.slots || songs.containsKey(slot) || freed.containsKey(slot)) continue;
            Saved song = new Saved(slot, s.number, s.name, s.size);
            if (whole(song)) songs.put(slot, song);
            else freed.put(slot, 0L);
            changed = true;
            nextNumber = Math.max(nextNumber, s.number + 1);
        }
        if (!known && !songs.isEmpty()) {   // (slots are given in order: one below a used one had a song)
            for (int slot = 0; slot < songs.lastKey(); slot++) if (!songs.containsKey(slot)) freed.putIfAbsent(slot, 0L);
        }
    }

    private void read(File file, SortedMap<Integer, SongIndex.Entry> index) throws DamagedException {
        String text = Records.read(file);
        JSONObject o = text == null ? null : Json.object(text);
        Long format = o == null ? null : Json.integer(o, "format");
        if (format != null && format > FORMAT) throw new DamagedException(true, file + ": format " + format);
        JSONArray list = o == null ? null : Json.array(o, "songs"), gone = o == null ? null : Json.array(o, "freed");
        Long next = o == null ? null : Json.integer(o, "next_number");
        if (format == null || format != FORMAT || list == null || gone == null || next == null || next < 1) {
            throw new DamagedException(false, file + " is not a record of songs");
        }
        nextNumber = next;
        for (int i = 0; i < list.length(); i++) {
            Saved s = saved(file, list.optJSONObject(i), index);
            if (songs.put(s.slot, s) != null) throw new DamagedException(false, file + ": slot " + s.slot + " twice");
        }
        for (int i = 0; i < gone.length(); i++) {
            JSONObject one = gone.optJSONObject(i);   // (the old place's list was of slots alone)
            Long slot = one == null ? null : Json.integer(one, "slot"), when = one == null ? null : Json.integer(one, "when");
            if (one == null && gone.opt(i) instanceof Integer) {
                slot = ((Integer) gone.opt(i)).longValue();
                when = 0L;
            }
            if (slot == null || when == null || slot < 0 || slot >= settings.slots || songs.containsKey(slot.intValue())
                    || freed.put(slot.intValue(), when) != null) {
                throw new DamagedException(false, file + ": freed slot " + slot);
            }
        }
        if (o.has("coming")) coming = saved(file, Json.child(o, "coming"), index);
        for (Saved s : songs.values()) nextNumber = Math.max(nextNumber, s.number + 1);
    }

    private Saved saved(File file, JSONObject o, SortedMap<Integer, SongIndex.Entry> index) throws DamagedException {
        Long slot = o == null ? null : Json.integer(o, "slot"), number = o == null ? null : Json.integer(o, "number");
        String title = o == null ? null : Json.string(o, "title");
        if (slot == null || number == null || title == null || slot < 0 || slot >= settings.slots || number < 1) {
            throw new DamagedException(false, file + ": a song without its slot, number or title");
        }
        Long size = Json.integer(o, "size");
        if (size == null) {   // (the old place's list had none: the index's, else the file's)
            SongIndex.Entry e = index.get(slot.intValue());
            size = e != null && e.number == number ? e.size : slotFile(slot.intValue()).length();
        }
        return new Saved(slot.intValue(), number, title, size);
    }

    private void writeRecord() throws IOException {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, "next_number", nextNumber);
        JSONArray list = new JSONArray(), gone = new JSONArray();
        for (Saved s : songs.values()) list.put(json(s));
        for (Map.Entry<Integer, Long> f : freed.entrySet()) {
            JSONObject one = new JSONObject();
            Json.put(one, "slot", f.getKey());
            Json.put(one, "when", f.getValue());
            gone.put(one);
        }
        Json.put(o, "songs", list);
        Json.put(o, "freed", gone);
        if (coming != null) Json.put(o, "coming", json(coming));
        Records.write(record, o.toString());
        changed = false;
    }

    private static JSONObject json(Saved s) {
        JSONObject one = new JSONObject();
        Json.put(one, "slot", s.slot);
        Json.put(one, "number", s.number);
        Json.put(one, "title", s.title);
        Json.put(one, "size", s.size);
        return one;
    }

    /** The index of the songs whose file is whole, written only when it is not the one there. */
    private void writeIndex() throws IOException {
        TreeMap<Integer, SongIndex.Entry> entries = new TreeMap<>();
        for (Song s : songs()) if (!s.broken) entries.put(s.slot, new SongIndex.Entry(s.name, s.size, s.number));
        byte[] index = SongIndex.build(entries, settings.slots);
        if (Arrays.equals(index, bytes(indexFile()))) return;
        makeFolder(indexFile().getParentFile());
        replace(indexFile(), new ByteArrayInputStream(index));
    }

    private static void makeFolder(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) throw new IOException("no folder " + dir);
    }

    /** {@code target} with the bytes of {@code in}, whole or as it was: a temporary file, synced, renamed over it. */
    private static void replace(File target, InputStream in) throws IOException {
        File temp = new File(target.getParentFile(), target.getName() + TEMP);
        try {
            try (FileOutputStream out = new FileOutputStream(temp)) {
                byte[] buffer = new byte[1 << 16];
                for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
                out.getFD().sync();
            }
            try {
                Files.move(temp.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            } catch (AtomicMoveNotSupportedException e) {
                Files.move(temp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
        } catch (IOException e) {
            Files.deleteIfExists(temp.toPath());
            throw e;
        }
        Records.syncFolder(target.getParentFile());
    }

    private static byte[] bytes(File file) {
        if (!file.isFile() || file.length() > MAX_INDEX_BYTES) return null;
        try {
            return Files.readAllBytes(file.toPath());
        } catch (IOException e) {
            return null;
        }
    }
}
