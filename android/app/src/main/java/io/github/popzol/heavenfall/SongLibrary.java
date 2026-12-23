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
import java.util.Collections;
import java.util.List;
import java.util.Map;
import java.util.SortedMap;
import java.util.TreeMap;

/**
 * The player's own songs on disk, in a mod folder of their own ({@link LauncherMod#SONGS}): each slot's {@code cNNN.mca}
 * and the index {@code songs.bin} under its {@code romfs/}, where the game finds them, and {@link #RECORD} at its root,
 * the app's own: the titles as typed, the slots that were freed (the one freed longest ago first) and the next song's
 * number.
 *
 * <p>Every file is written under a temporary name and renamed. A new song's file comes first, then the record, then the
 * index; a removal takes the song out of the index first. So whatever cuts the work short, every song in the index has
 * its file. The index decides which slots are in use; without a readable one the record does.
 *
 * <p>A saved playlist keeps a slot's number, not the song: a new song takes a slot that was never used, and a freed one
 * only when none is left. A slot with any trace of a song (a record, a file, a song in a later slot) was used.
 */
public final class SongLibrary {
    public static final String RECORD = "library.json";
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
        /** The slot's file is not there, or not the one the index names: the game does not play it. */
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

    private final File folder;
    private final SongSettings settings;
    private final SongFont font;

    private final TreeMap<Integer, Song> songs = new TreeMap<>();
    private final List<Integer> freed = new ArrayList<>();
    private long nextNumber;

    public SongLibrary(File folder, SongSettings settings, SongFont font) {
        this.folder = folder;
        this.settings = settings;
        this.font = font;
    }

    /** The songs, by slot. */
    public List<Song> list() {
        synchronized (LOCK) {
            load();
            return Collections.unmodifiableList(new ArrayList<>(songs.values()));
        }
    }

    /** The song made in {@code made} (a checked .mca, copied) into the next slot. */
    public Song add(File made, String title) throws IOException {
        synchronized (LOCK) {
            load();
            int slot = nextSlot();
            if (slot < 0) throw new FullException();
            File target = slotFile(slot);
            File dir = target.getParentFile();
            if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) throw new IOException("no folder " + dir);
            try (InputStream in = new FileInputStream(made)) {
                replace(target, in);
            }
            if (target.length() != made.length()) throw new IOException("cut short: " + target);
            Song song = song(slot, title, made.length(), nextNumber);
            songs.put(slot, song);
            freed.remove((Integer) slot);
            nextNumber++;
            writeRecord();
            writeIndex();
            return song;
        }
    }

    /** Another title for a slot's song; null when the slot has none. */
    public Song rename(int slot, String title) throws IOException {
        synchronized (LOCK) {
            load();
            Song old = songs.get(slot);
            if (old == null) return null;
            Song song = song(slot, title, old.size, old.number);
            songs.put(slot, song);
            writeRecord();
            writeIndex();
            return song;
        }
    }

    public void remove(int slot) throws IOException {
        synchronized (LOCK) {
            load();
            if (songs.remove(slot) == null) return;
            freed.add(slot);
            writeIndex();
            writeRecord();
            Files.deleteIfExists(slotFile(slot).toPath());
        }
    }

    // ---- the slots

    /** The first slot that was never used, else the one freed longest ago; -1 when every slot has a song. */
    private int nextSlot() {
        for (int slot = 0; slot < settings.slots; slot++) {
            if (!songs.containsKey(slot) && !freed.contains(slot)) return slot;
        }
        return freed.isEmpty() ? -1 : freed.get(0);
    }

    private Song song(int slot, String title, long size, long number) {
        return new Song(slot, SongNames.shortened(title), SongNames.gameName(title, slot, font, settings), size, number, false);
    }

    // ---- the files

    private File slotFile(int slot) {
        return new File(folder, "romfs/" + settings.slotPath(slot));
    }

    private File indexFile() {
        return new File(folder, "romfs/" + settings.indexPath());
    }

    private void load() {
        songs.clear();
        freed.clear();
        nextNumber = 1;
        TreeMap<Integer, String> titles = new TreeMap<>();
        TreeMap<Integer, Long> numbers = new TreeMap<>();
        readRecord(titles, numbers);
        SortedMap<Integer, SongIndex.Entry> index = SongIndex.parse(bytes(indexFile()));
        if (index != null) {
            for (Map.Entry<Integer, SongIndex.Entry> e : index.entrySet()) {
                int slot = e.getKey();
                SongIndex.Entry s = e.getValue();
                if (slot >= settings.slots) continue;
                boolean known = titles.containsKey(slot) && numbers.get(slot) == s.number;
                songs.put(slot, new Song(slot, known ? titles.get(slot) : s.name, s.name, s.size, s.number,
                        slotFile(slot).length() != s.size));
            }
        } else {
            for (int slot : titles.keySet()) {
                long size = slotFile(slot).length();
                if (size > 0) songs.put(slot, song(slot, titles.get(slot), size, numbers.get(slot)));
            }
        }
        freed.removeAll(songs.keySet());
        int last = songs.isEmpty() ? -1 : songs.lastKey();
        for (int slot = 0; slot < settings.slots; slot++) {
            if (songs.containsKey(slot) || freed.contains(slot)) continue;
            if (slot < last || titles.containsKey(slot) || slotFile(slot).exists()) freed.add(slot);
        }
        for (Song s : songs.values()) nextNumber = Math.max(nextNumber, s.number + 1);
    }

    private void readRecord(Map<Integer, String> titles, Map<Integer, Long> numbers) {
        String text = Records.read(new File(folder, RECORD));
        JSONObject o = text == null ? null : Json.object(text);
        Long format = o == null ? null : Json.integer(o, "format");
        if (format == null || format != FORMAT) return;
        Long next = Json.integer(o, "next_number");
        if (next != null && next > 0) nextNumber = next;
        JSONArray gone = Json.array(o, "freed"), list = Json.array(o, "songs");
        for (int i = 0; gone != null && i < gone.length(); i++) {
            int slot = gone.optInt(i, -1);
            if (slot >= 0 && slot < settings.slots && !freed.contains(slot)) freed.add(slot);
        }
        for (int i = 0; list != null && i < list.length(); i++) {
            JSONObject s = list.optJSONObject(i);
            Long slot = s == null ? null : Json.integer(s, "slot"), number = s == null ? null : Json.integer(s, "number");
            String title = s == null ? null : Json.string(s, "title");
            if (slot == null || number == null || title == null || slot < 0 || slot >= settings.slots) continue;
            titles.put(slot.intValue(), title);
            numbers.put(slot.intValue(), number);
            nextNumber = Math.max(nextNumber, number + 1);
        }
    }

    private void writeRecord() throws IOException {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, "next_number", nextNumber);
        Json.put(o, "freed", new JSONArray(freed));
        JSONArray list = new JSONArray();
        for (Song s : songs.values()) {
            JSONObject one = new JSONObject();
            Json.put(one, "slot", s.slot);
            Json.put(one, "number", s.number);
            Json.put(one, "title", s.title);
            list.put(one);
        }
        Json.put(o, "songs", list);
        Records.write(new File(folder, RECORD), o.toString());
    }

    private void writeIndex() throws IOException {
        TreeMap<Integer, SongIndex.Entry> entries = new TreeMap<>();
        for (Song s : songs.values()) entries.put(s.slot, new SongIndex.Entry(s.name, s.size, s.number));
        replace(indexFile(), new ByteArrayInputStream(SongIndex.build(entries, settings.slots)));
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
            temp.delete();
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
