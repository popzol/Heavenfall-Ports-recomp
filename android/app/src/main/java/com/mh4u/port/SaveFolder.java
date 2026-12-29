package com.mh4u.port;

import io.github.popzol.heavenfall.SaveIO;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.security.SecureRandom;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Date;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.CRC32;

/**
 * Settings -> Save folder: where the save is kept. By default the game's own folder (the user folder's sdmc/, in the
 * app's folder); or a folder the player chooses, for example one a sync app shares with their other devices. The same
 * screens, texts and rules as MHGU for Android's (and its PC version's):
 *
 *   save_folder.txt          the chosen folder: the one that holds sdmc/ (the save, the guild cards, the event quests
 *                            and the Palico, in Azahar's layout, as Export save makes it); none: the game's own.
 *                            app_native/android_main.cpp gives the runtime its sdmc/ (--saves)
 *   save_folder_pending.txt  folder=<path or nothing: the game's own>, keep=folder|device: a change chosen while the
 *                            game ran, applied before it starts again (applyPending), as an imported save is
 *   save_folder_state.txt    the folder's save as last seen: an empty folder that had one is a problem
 *   device.txt               id=, name=: this device, for the in-use marker
 *   <folder>/.mh4u-in-use    id=, name=, time=: a device has the game open with that save (android_main.cpp keeps it
 *                            fresh every few minutes and closes it at a clean exit)
 *
 * The console's config (its unique ID, the MAC address), mods and mh4u.ini stay in the user folder: two devices that
 * share a save keep their own. While the folder can't be reached the runtime opens no save there and makes no new one
 * (mh4n's --saves): the game says it can't read it. Nothing is overwritten without asking; the save not chosen goes to
 * the app's own save_backups/<date>, never into the shared folder.
 *
 * 1.2, khorne-ports: one folder for the saves of every port (MHGU, MHXX, MH4U, MH3U, NFSC), a folder of its own for each
 * game, which a sync app carries between the player's phones and PCs. "Use khorne-ports" makes <storage>/khorne-ports/MH4U
 * (and its README) and moves the save there as Choose folder would: copied, checked, backed up, then used. The start's
 * card offers it when another port made the folder. Also, at the start:
 *   save_folder_seen.txt     folder=, sum=: the folder's save as this device last left it (each time the game goes to the
 *                            background, and at the start): changed since, and not by this device's own last run (its
 *                            in-use mark still there), the game says it came from another device (start_notice.txt,
 *                            which android_main.cpp shows over the game)
 *   khorne_offer.txt         answer=yes|no, ports=: the start's card answered (1.2: asked once, whatever the answer;
 *                            1.1's "never" reads the same)
 *   khorne_lift.txt          answer=auto|yes|cancel, folder=: 1.1's <SUB> in khorne-ports/<PORT> moved up by itself (no
 *                            save in it), or asked once and answered
 *   sync_copies_seen.txt     the sync app's copies of the save's folders (sdmc (1), ... conflicted copy) already shown:
 *                            told once each, never deleted
 * khorne_root_test.txt (a debuggable build's only) names another khorne-ports folder, for tests.
 */
final class SaveFolder {
    private static final String TAG = "MH4U";
    static final String SUB = "MH4U save", MARKER = ".mh4u-in-use";

    // (1.2) The in-use mark under a visible name too: a sync app's default (Autosync: "exclude hidden files") leaves the
    // dot one out, so the other devices never saw it. Both are written and taken out (1.1's devices read the dot one);
    // the newer one is read.
    static final String MARK_FILE = "mh4u-in-use.txt";
    static Map<String, String> markOf(File folder) {
        Map<String, String> a = keys(new File(folder, MARK_FILE)), b = keys(new File(folder, MARKER));
        return parse(b.get("time")) > parse(a.get("time")) ? b : a;
    }
    static void writeMark(Context c, File folder, long time) {
        String t = "id=" + deviceId(c) + "\nname=" + deviceName(c) + "\ntime=" + time + "\n";
        AppHome.writeText(new File(folder, MARK_FILE), t);
        AppHome.writeText(new File(folder, MARKER), t);
    }
    /** (1.2) closed= (as new as its time= or newer): the mark rewritten at a clean exit or for the background (unmark, the
     *  game's own at its exit): nobody has the game open there. */
    static boolean closed(Map<String, String> m) {
        long shut = parse(m.get("closed"));
        return shut > 0 && shut >= parse(m.get("time"));
    }
    static final String ZEROS = "00000000000000000000000000000000";
    static final String[] TITLES = {"00126300", "00126100"};
    static final String[] FILES = {"system", "user1", "user2", "user3"};
    static final long FRESH_S = 15 * 60;  // (the marker is renewed every 5 minutes: older than this, nobody has it open)

    private SaveFolder() {}

    static File home(Context c) { return AppHome.home(c); }
    /** The game's own: the user folder (it holds sdmc/). */
    static File local(Context c) { return new File(home(c), "user"); }
    static File backups(Context c) { return new File(home(c), "save_backups"); }
    private static File file(Context c, String name) { return new File(home(c), name); }

    static File sdmc(File root) { return new File(root, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS); }
    static File dataDir(File root, String t) { return new File(sdmc(root), "title/00040000/" + t + "/data/00000001"); }
    static File metaFile(File root, String t) { return new File(sdmc(root), "title/00040000/" + t + "/data/00000001.metadata"); }
    static File extDir(File root, String t) {
        return new File(sdmc(root), "extdata/00000000/" + (t.equals("00126100") ? "00001261" : "00001263"));
    }

    /**
     * The game the app runs, as its save's title folder is named (USA 00126300, Europe 00126100). heavenfall: the region
     * of the mod installed, else of the game in the game folder (io.github.popzol.heavenfall.Regions.saveTitleFor: Play
     * alone makes exheader.bin); then the program id of the game folder's exheader.bin (an update's counts as the
     * game's), else the one with a save in the save folder, else the USA one. A save goes there whatever region its own
     * place names (an import checks that first).
     */
    static String gameTitle(Context c) {
        io.github.popzol.heavenfall.Installed installed = io.github.popzol.heavenfall.UpdateCheck
                .readInstalled(io.github.popzol.heavenfall.app.Locations.installedFile(c));
        String withSave = null;
        for (String t : TITLES) if (withSave == null && new File(dataDir(active(c), t), "system").isFile()) withSave = t;
        return io.github.popzol.heavenfall.Regions.saveTitleFor(installed == null ? null : installed.region,
                installed == null ? HeavenfallScreens.folderRegion(c) : null, lastPlayed(c), withSave);
    }

    /** The title of the game folder's exheader.bin (the game last prepared to play), or null. */
    private static String lastPlayed(Context c) {
        try (java.io.FileInputStream in = new java.io.FileInputStream(new File(c.getFilesDir(), "game/exheader.bin"))) {
            byte[] e = new byte[0x208];
            int n = 0;
            for (int k; n < e.length && (k = in.read(e, n, e.length - n)) > 0; ) n += k;
            if (n == e.length) {
                long id = 0;
                for (int i = 7; i >= 0; i--) id = (id << 8) | (e[0x200 + i] & 0xff);
                String t = String.format(Locale.ROOT, "%08x", id & 0xffffffffL);
                if (((id >>> 32) & ~0xEL) == 0x00040000L && Arrays.asList(TITLES).contains(t)) return t;
            }
        } catch (IOException ignored) {
        }
        return null;
    }

    static File chosen(Context c) {
        String p = AppHome.read(file(c, "save_folder.txt"));
        return p.isEmpty() ? null : new File(p);
    }
    static File active(Context c) {
        File f = chosen(c);
        return f != null ? f : local(c);
    }

    // ---- a save and what is in it
    static final class Info {
        boolean valid;
        long time, size;      // (size: every file of the save's title folders and extra data)
        int hunters;
        String names = "";    // (the hunters' names where they can be read as plain text: none in MH4U's ciphered slots)
    }

    static Info describe(File root) {
        Info i = new Info();
        for (String t : TITLES) {
            File d = dataDir(root, t), system = new File(d, "system");
            if (system.length() != 512) continue;
            int hunters = 0;
            long time = system.lastModified();
            for (int u = 1; u <= 3; u++) {
                File f = new File(d, "user" + u);
                if (f.length() > 0) { hunters++; time = Math.max(time, f.lastModified()); }
            }
            i.valid = true;
            i.hunters += hunters;
            i.time = Math.max(i.time, time);
            i.size += treeSize(d) + metaFile(root, t).length() + treeSize(extDir(root, t));
        }
        return i;
    }

    static long treeSize(File f) {
        if (f.isFile()) return f.length();
        long n = 0;
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) n += treeSize(k);
        return n;
    }

    static String size(long b) {
        return b >= 1 << 20 ? String.format(Locale.ROOT, "%.1f MB", b / 1048576.0) : Math.max(1, (b + 1023) / 1024) + " KB";
    }

    static String when(long time) {
        return new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.ROOT).format(new Date(time));
    }

    /** "2 hunters · saved 2026-11-09 18:30 · 160 KB", or "no save". */
    static String line(Info i, boolean es) {
        if (!i.valid) return es ? "sin partida" : "no save";
        String who = !i.names.isEmpty() ? i.names
                : es ? (i.hunters == 1 ? "1 cazador" : i.hunters + " cazadores") : (i.hunters == 1 ? "1 hunter" : i.hunters + " hunters");
        return who + (es ? " · guardada el " : " · saved ") + when(i.time) + " · " + size(i.size);
    }

    // ---- choosing a folder
    /** A folder with the save in it as it is (an Export folder, another device's); else its "MH4U save" folder. */
    static File resolve(File picked) {
        if (describe(picked).valid) return picked;
        File sub = new File(picked, SUB);
        if (sub.isDirectory()) return sub;
        if (picked.getName().equals(SUB)) return picked;
        return sub;
    }

    static boolean holdsSave(File dir) {
        return describe(dir).valid || describe(new File(dir, SUB)).valid;
    }

    static String refusal(Context c, File picked, boolean es) {
        String p = picked.getAbsolutePath();
        if (p.contains("/Android/data/") || p.endsWith("/Android/data") || p.contains("/Android/obb"))
            return es ? "Esa carpeta es de una app y Android la mantiene cerrada. Elige otra."
                      : "That folder belongs to an app, and Android keeps it closed. Choose another one.";
        String own = home(c).getAbsolutePath();
        if (p.equals(own) || p.startsWith(own + "/"))
            return es ? "Esa es la carpeta propia del juego. Elige otra, o usa \"Usar la carpeta propia del juego\"."
                      : "That is the game's own folder. Choose another one, or use \"Use the game's own folder\".";
        if (!picked.isDirectory() || AppHome.probe(picked) != 0)
            return es ? "El juego no puede escribir en esa carpeta. Elige una en la memoria del teléfono."
                      : "The game can't write in that folder. Choose one in the phone's storage.";
        return null;
    }

    static boolean hasAccess(Context c) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED
            && c.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    static boolean setPending(Context c, File folder, boolean keepFolder) {
        boolean expected = describe(folder == null && !keepFolder ? local(c) : active(c)).valid;
        return AppHome.writeText(file(c, "save_folder_pending.txt"),
                "folder=" + (folder == null ? "" : folder.getAbsolutePath()) + "\nkeep=" + (keepFolder ? "folder" : "device") + "\nexpected=" + expected + "\n");
    }

    private static Map<String, String> keys(File f) {
        Map<String, String> m = new LinkedHashMap<>();
        for (String l : AppHome.read(f).split("\n")) {
            int eq = l.indexOf('=');
            if (eq > 0) m.put(l.substring(0, eq).trim(), l.substring(eq + 1).trim());
        }
        return m;
    }

    /** As MHGU's: the change chosen last time, before the game runs. null: done or nothing to do; else why not. */
    static void recover(File root) throws IOException {
        SaveIO.recover(root);
        SaveIO.recover(new File(root, "sdmc"));
        // 1.3.0 could leave the only old copy here. Restore it before
        // clearing incoming, including parts already replaced.
        File legacy = new File(root, ".mh4u-old");
        if (!SaveIO.present(legacy)) return;
        SaveIO.Transfer transfer = new SaveIO.Transfer(root);
        boolean any = false;
        for (String t : TITLES) {
            for (String name : new String[]{"data", "meta", "extdata"}) {
                File old = new File(legacy, t + "/" + name);
                if (!SaveIO.present(old)) continue;
                File live = name.equals("data") ? dataDir(root, t) : name.equals("meta") ? metaFile(root, t) : extDir(root, t);
                transfer.add(old, live, SaveIO.unique(new File(root, ".mh4u-recovered/" + t + "/" + name)));
                any = true;
            }
        }
        if (any) transfer.install(() -> {});
    }

    static void markReady(Context c, File staged) throws IOException {
        SaveIO.write(new File(staged, "ready"), active(c).getAbsolutePath().getBytes(java.nio.charset.StandardCharsets.UTF_8));
    }

    static void checkTarget(File ready, File root, File selected) throws IOException {
        String target = io.github.popzol.heavenfall.Records.read(ready);
        if (target == null || (!target.isEmpty() && !target.equals(root.getAbsolutePath())))
            throw new IOException("Cannot confirm the target save folder");
        // An external folder already had an SD card at selection. Never
        // recreate it on a disconnected mount to satisfy a pending import.
        if (root.equals(selected) && !new File(root, "sdmc").isDirectory())
            throw new IOException("Selected save unavailable in " + root);
    }

    static void prepareStart(Context c) throws IOException {
        prepare(c, local(c));
        if (!local(c).equals(active(c))) prepare(c, active(c));
    }

    static void prepare(Context c, File root) throws IOException {
        for (File f : new File[]{file(c, "save_folder.txt"), new File(root, MARKER), new File(root, MARK_FILE)}) {
            if (SaveIO.present(f) && io.github.popzol.heavenfall.Records.read(f) == null)
                throw new IOException("can't read " + f);
        }
        Map<String, String> m = markOf(root);
        long age = System.currentTimeMillis() / 1000 - parse(m.get("time"));
        if (!closed(m) && age >= -60 && age < FRESH_S && m.containsKey("id") && !m.get("id").equals(deviceId(c)))
            throw new IOException("Save in use on " + m.get("name"));
        recover(root);
    }

    static synchronized String applyPending(Context c) {
        File pend = file(c, "save_folder_pending.txt");
        if (!pend.isFile()) return null;
        boolean es = Look.es();
        Map<String, String> k = keys(pend);
        String path = k.containsKey("folder") ? k.get("folder") : "";
        boolean keepFolder = "folder".equals(k.get("keep"));
        File now = chosen(c), from = active(c);
        String error = null;
        try {
            if (!k.containsKey("folder") || (!keepFolder && !"device".equals(k.get("keep"))))
                throw new IOException("incomplete folder change");
            prepare(c, from);
            if (!path.isEmpty()) {
                File to = new File(path);
                prepare(c, to);
                if (keepFolder && !describe(to).valid) throw new IOException("Selected save unavailable in " + to);
                if (!to.isDirectory() && !to.mkdirs()) throw new IOException(es ? "no se pudo crear " + to : "couldn't make " + to);
                if (AppHome.probe(to) != 0) throw new IOException(es ? "no se puede escribir en " + to : "can't write in " + to);
                Info there = describe(to), here = describe(from);
                if (!keepFolder && !here.valid && (there.valid || "true".equals(k.get("expected"))))
                    throw new IOException("Selected save unavailable in " + from);
                File sd = new File(to, "sdmc");
                if (!sd.isDirectory() && !sd.mkdirs()) throw new IOException("couldn't make " + sd);
                SaveIO.Finish select = () -> AppHome.write(file(c, "save_folder.txt"), to.getAbsolutePath());
                if (!to.equals(from) && !keepFolder && here.valid) {
                    backup(c, to, "folder");
                    backup(c, from, "moved");
                    copySave(from, to, () -> {});
                } else {
                    if (!to.equals(from) && here.valid) backup(c, from, "device");
                }
                select.run();
                if (now != null && !now.equals(to)) unmark(c, now);
                Log.i(TAG, "save folder: " + to + (keepFolder ? " (its save kept)" : " (this device's save copied there)"));
            } else if (now != null) {
                File own = local(c);
                SaveIO.Finish select = () -> {
                    SaveIO.consume(file(c, "save_folder.txt"));
                };
                prepare(c, own);
                if (!keepFolder && "true".equals(k.get("expected")) && !describe(own).valid)
                    throw new IOException("Selected save unavailable in " + own);
                if (keepFolder && !describe(now).valid) throw new IOException("Selected save unavailable in " + now);
                if (keepFolder) {
                    backup(c, own, "device");
                    copySave(now, own, () -> {});
                }
                select.run();
                unmark(c, now);
                Log.i(TAG, "save folder: back to the game's own" + (keepFolder ? " (the folder's save copied)" : ""));
            }
            file(c, "save_folder_state.txt").delete();
            SaveIO.consume(pend);
        } catch (IOException e) {
            Log.e(TAG, "save folder: " + e.getMessage());
            error = e.getMessage();
        }
        return error;
    }

    /**
     * The save of one root (the folder that holds sdmc/) into another, for each title it has: its save folder, its
     * format record and its extra data are copied first into <to>/.mh4u-incoming (each file checked), then each takes
     * the old one's place by renames, so the destination never holds a mix of two saves.
     */
    static void copySave(File from, File to, SaveIO.Finish finish) throws IOException {
        recover(from);
        recover(to);
        File incoming = new File(to, ".mh4u-incoming"), old = new File(to, ".mh4n-prior");
        clearStage(incoming);
        SaveIO.Transfer transfer = new SaveIO.Transfer(to);
        for (String t : TITLES) {
            if (!SaveIO.present(new File(dataDir(from, t), "system"))) continue;
            if (SaveIO.present(metaFile(from, t)))
                stage(transfer, metaFile(from, t), metaFile(to, t), incoming, old, t + "/meta");
            else transfer.add(null, metaFile(to, t), new File(old, t + "/meta"));
            if (SaveIO.present(extDir(from, t)))
                stage(transfer, extDir(from, t), extDir(to, t), incoming, old, t + "/extdata");
            else transfer.add(null, extDir(to, t), new File(old, t + "/extdata"));
            stage(transfer, dataDir(from, t), dataDir(to, t), incoming, old, t + "/data");
        }
        for (String t : TITLES) {
            if (!SaveIO.present(new File(dataDir(from, t), "system"))) continue;
            SaveIO.same(dataDir(from, t), new File(incoming, t + "/data"));
            SaveIO.same(extDir(from, t), new File(incoming, t + "/extdata"));
            SaveIO.same(metaFile(from, t), new File(incoming, t + "/meta"));
        }
        install(transfer, incoming, old, finish);
    }

    static void install(SaveIO.Transfer transfer, File incoming, File old, SaveIO.Finish finish) throws IOException {
        transfer.install(finish);
        deleteTree(incoming);
        deleteTree(old);
    }

    private static void stage(SaveIO.Transfer transfer, File src, File dst, File incoming, File old, String name)
            throws IOException {
        File staged = new File(incoming, name);
        copyTree(src, staged);
        SaveIO.same(src, staged);
        transfer.add(staged, dst, new File(old, name));
    }

    static void clearStage(File dir) throws IOException {
        deleteTree(dir);
        if (dir.exists()) throw new IOException("can't clear " + dir);
    }

    static long crc(File f) {
        CRC32 c = new CRC32();
        byte[] buf = new byte[1 << 16];
        try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
            for (int n; (n = in.read(buf)) > 0; ) c.update(buf, 0, n);
        } catch (IOException e) {
            return -1;
        }
        return c.getValue();
    }

    static void copyTree(File from, File to) throws IOException {
        SaveIO.copyTree(from, to);
    }

    static void copyChecked(File src, File dst) throws IOException {
        SaveIO.copy(src, dst);
    }

    static void deleteTree(File f) {
        File[] list = f.listFiles();
        if (list != null) for (File k : list) deleteTree(k);
        f.delete();
    }

    /** A copy of the save of root in the app's own save_backups/<date>-<what>/<title>/{data, extdata, metadata}. */
    static File backup(Context c, File root, String what) throws IOException {
        String stamp = new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
        File keep = SaveIO.unique(new File(backups(c), stamp + "-" + what));
        File partial = SaveIO.unique(new File(keep.getPath() + ".part"));
        try {
            prepare(c, root);
            try {
                if (!copySaveInto(root, partial)) return null;
            } catch (IOException changed) {
                clearStage(partial);
                if (!copySaveInto(root, partial)) throw changed;
            }
            SaveIO.move(partial, keep);
        } finally {
            deleteTree(partial);
        }
        Log.i(TAG, "save folder: the save of " + root + " kept in " + keep);
        return keep;
    }

    /**
     * heavenfall: the copy backup() makes, into a folder the caller names (an update keeps its own, see
     * io.github.popzol.heavenfall.UpdateBackups): per title the save folder, its format record and the extdata (the app's
     * and the mod's files in it, the sidecars hfxuNa/b and hfxcNa/b among them). False when root holds none of them.
     */
    static synchronized boolean copySaveInto(File root, File keep) throws IOException {
        recover(root);
        boolean any = false;
        for (String t : TITLES) {
            boolean data = SaveIO.present(dataDir(root, t)), meta = SaveIO.present(metaFile(root, t));
            boolean ext = SaveIO.present(extDir(root, t));
            if (!data && !meta && !ext) continue;
            if (data) copyTree(dataDir(root, t), new File(keep, t + "/data"));
            if (meta) copyChecked(metaFile(root, t), new File(keep, t + "/00000001.metadata"));
            if (ext) copyTree(extDir(root, t), new File(keep, t + "/extdata"));
            any = true;
        }
        for (String t : TITLES) {
            SaveIO.same(dataDir(root, t), new File(keep, t + "/data"));
            SaveIO.same(metaFile(root, t), new File(keep, t + "/00000001.metadata"));
            SaveIO.same(extDir(root, t), new File(keep, t + "/extdata"));
        }
        return any;
    }

    // ---- the start gate (as MHGU's; a save that went to this device can't happen here: the runtime opens none)
    static final int NOT_FOUND = 1, NO_PERMISSION = 2, EMPTY = 3, CONFLICT = 4, IN_USE = 6;

    static final class Problem {
        int kind;
        File folder;
        List<File> copies = new ArrayList<>();  // CONFLICT: the sync app's other versions of the save's files
        String device;
        long since;
    }

    static Problem check(Context c, boolean ignoreInUse) {
        File f = chosen(c);
        if (f == null) return null;
        Problem p = new Problem();
        p.folder = f;
        if (!f.isDirectory() || !f.canWrite()) {
            p.kind = hasAccess(c) ? NOT_FOUND : NO_PERMISSION;
            return p;
        }
        p.copies = conflicts(f);
        if (!p.copies.isEmpty()) {
            p.kind = CONFLICT;
            return p;
        }
        Info i = describe(f);
        if (!i.valid) {
            if (!AppHome.read(file(c, "save_folder_state.txt")).isEmpty()) {
                p.kind = EMPTY;
                return p;
            }
            return null;
        }
        if (!ignoreInUse) {
            Map<String, String> m = markOf(f);
            long time = parse(m.get("time"));
            long now = System.currentTimeMillis() / 1000;
            if (time > 0 && !closed(m) && now - time < FRESH_S && now >= time - 60 && m.containsKey("id") && !m.get("id").equals(deviceId(c))) {
                p.kind = IN_USE;
                p.device = m.containsKey("name") ? m.get("name") : "?";
                p.since = time * 1000;
                return p;
            }
        }
        return null;
    }

    private static long parse(String s) {
        try {
            return s == null ? 0 : Long.parseLong(s.trim());
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    /** The other versions of the save's files a sync app left beside them ("user1.sync-conflict-...", "system (1)"...). */
    static List<File> conflicts(File root) {
        List<File> out = new ArrayList<>();
        for (String t : TITLES) {
            File[] kids = dataDir(root, t).listFiles(File::isFile);
            if (kids == null) continue;
            Arrays.sort(kids, (a, b) -> a.getName().compareTo(b.getName()));
            for (File k : kids) if (base(k.getName()) != null) out.add(k);
        }
        return out;
    }

    /** The save file a conflict copy is a version of ("user1" for "user1 (1)"), or null for a save file itself. */
    static String base(String name) {
        if (name.endsWith(".mh4u-copy")) return null;
        for (String f : FILES) if (name.startsWith(f) && name.length() > f.length()) return f;
        return null;
    }

    /**
     * CONFLICT. other: each save file takes its newest other version; else the files stay as they are. Either way
     * everything replaced or left over is backed up here first, then the other versions are removed there.
     */
    static void settleConflict(Context c, File root, boolean other) throws IOException {
        String stamp = new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
        File keep = SaveIO.unique(new File(backups(c), stamp + "-conflict"));
        File incoming = new File(root, ".mh4u-conflicts"), old = new File(root, ".mh4u-conflicts-old");
        prepare(c, root);
        clearStage(incoming);
        SaveIO.Transfer transfer = new SaveIO.Transfer(root);
        List<File> conflicts = new ArrayList<>();
        for (String t : TITLES) {
            File d = dataDir(root, t);
            if (!d.exists()) continue;
            File[] kids = d.listFiles(File::isFile);
            if (kids == null) throw new IOException("can't read " + d);
            Map<String, File> newest = new LinkedHashMap<>();
            for (File k : kids) {
                String b = base(k.getName());
                if (b == null) continue;
                conflicts.add(k);
                copyChecked(k, new File(keep, t + "/" + k.getName()));
                File best = newest.get(b);
                if (best == null || k.lastModified() > best.lastModified()) newest.put(b, k);
            }
            if (other) for (Map.Entry<String, File> e : newest.entrySet()) {
                File place = new File(d, e.getKey());
                if (place.isFile()) copyChecked(place, new File(keep, t + "/" + e.getKey()));
                stage(transfer, e.getValue(), place, incoming, old, t + "/" + e.getKey());
            }
        }
        if (other && !conflicts.isEmpty()) install(transfer, incoming, old, () -> {});
        for (File k : conflicts) if (!k.delete()) Log.w(TAG, "save folder: couldn't remove " + k);
        Log.i(TAG, "save folder: " + (other ? "the other versions taken" : "the save kept as it was") + ", the rest in " + keep);
    }

    /** The newest time of the save's own files, and of the other versions. */
    static long[] conflictTimes(File root) {
        long mine = 0, other = 0;
        for (String t : TITLES) {
            File[] kids = dataDir(root, t).listFiles(File::isFile);
            if (kids == null) continue;
            for (File k : kids) {
                if (base(k.getName()) != null) other = Math.max(other, k.lastModified());
                else if (Arrays.asList(FILES).contains(k.getName())) mine = Math.max(mine, k.lastModified());
            }
        }
        return new long[] {mine, other};
    }

    /** This device's in-use mark in a folder it no longer uses, or left for the background (another device's stays). (1.2)
     *  The visible one rewritten with closed=, not taken out: a sync app (Autosync) uploads a change at once but a
     *  removal only at its next run, and meanwhile the other devices read the old mark as open. 1.1's taken out. */
    static void unmark(Context c, File folder) {
        File v = new File(folder, MARK_FILE), h = new File(folder, MARKER);
        Map<String, String> m = keys(v);
        if (deviceId(c).equals(m.get("id")) && !closed(m)) {
            long now = System.currentTimeMillis() / 1000;
            AppHome.writeText(v, "id=" + deviceId(c) + "\nname=" + deviceName(c) + "\ntime=" + now + "\nclosed=" + now + "\n");
        }
        if (deviceId(c).equals(keys(h).get("id"))) h.delete();
    }

    static void started(Context c) {
        File f = chosen(c);
        if (f == null) return;
        Info i = describe(f);
        if (i.valid) AppHome.writeText(file(c, "save_folder_state.txt"), "time=" + i.time + "\nhunters=" + i.hunters + "\n");
        writeMark(c, f, System.currentTimeMillis() / 1000);
    }

    static void forget(Context c) {
        file(c, "save_folder.txt").delete();
        file(c, "save_folder_state.txt").delete();
    }

    // ---- khorne-ports disabled in Heavenfall (B487: saves stay strictly isolated from upstream's khorne-ports/MH4U)
    static boolean usesKhorne(Context c) { return false; }

    static boolean offerDue(Context c) { return false; }

    static boolean inKhorne(File f) { return false; }

    static boolean legacyKhorne(Context c) { return false; }

    static boolean inKhorneSub(Context c) { return false; }

    // ---- 1.2: the save came from another device
    /**
     * The save in root as one number: every file of its sdmc/ (but this app's own work files, the dot ones), by path,
     * size and contents. 0: none.
     */
    static long fingerprint(File root) {
        List<File> files = new ArrayList<>();
        collect(new File(root, "sdmc"), files);
        if (files.isEmpty()) return 0;
        files.sort((a, b) -> a.getPath().compareTo(b.getPath()));
        CRC32 all = new CRC32();
        int from = root.getPath().length();  // (the paths inside root: two folders with the same save have the same number)
        for (File f : files) {
            all.update(f.getPath().substring(from).getBytes(java.nio.charset.StandardCharsets.UTF_8));
            long v = crc(f) ^ (f.length() << 32);
            for (int s = 0; s < 64; s += 8) all.update((int) (v >>> s));
        }
        return all.getValue() | ((long) files.size() << 32);
    }

    private static void collect(File f, List<File> out) {
        if (f.getName().startsWith(".") || f.getName().endsWith(".mh4u-copy")) return;
        if (f.isFile()) { out.add(f); return; }
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) collect(k, out);
    }

    /** This device's last look at the folder's save (at the start, and each time the game goes to the background). */
    static synchronized void remember(Context c) {
        File f = chosen(c);
        if (f == null || !f.isDirectory()) return;
        AppHome.writeText(file(c, "save_folder_seen.txt"), "folder=" + f.getAbsolutePath() + "\nsum=" + Long.toHexString(fingerprint(f)) + "\n");
    }

    /**
     * At the start, before this device marks the folder: the save there changed since this device last left it, and the
     * last run on it wasn't this device's (its in-use mark, left by a run Android ended, would still be there).
     */
    static boolean updatedElsewhere(Context c) {
        File f = chosen(c);
        if (f == null) return false;
        Map<String, String> seen = keys(file(c, "save_folder_seen.txt"));
        if (!f.getAbsolutePath().equals(seen.get("folder")) || seen.get("sum") == null) return false;
        Map<String, String> m = markOf(f);
        if (deviceId(c).equals(m.get("id")) && !closed(m)) return false;  // (1.2: closed=: that run ended, its save remembered)
        long now = fingerprint(f);
        return now != 0 && !Long.toHexString(now).equals(seen.get("sum"));
    }

    /** A short notice over the game, for its first pictures (android_main.cpp reads start_notice.txt once). */
    static void inGame(Context c, String en, String es) {
        AppHome.writeText(file(c, "start_notice.txt"), "en=" + en + "\nes=" + es + "\n");
    }

    /** A sync app's copy: "x (1)", "x (Name's conflicted copy 2026-12-12)", "x.sync-conflict-...", "x-conflict"... */
    static boolean syncCopy(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        if (n.contains("-in-use") || n.startsWith("readme") || n.startsWith("leeme")) return false;  // (a mark's, the README's)
        return n.contains("conflict") || n.contains("conflicto") || n.matches(".+ \\(\\d+\\)(\\.[^. ]+)?");
    }

    /**
     * The sync app's copies in the save folder the conflict screen doesn't take (that one: the save's own files): of its
     * folders (sdmc (1), 00000001 (1)...) or of the folder itself beside it (MH4U (1)), not shown before. Only told:
     * nothing is deleted, the game goes on with the save as it is.
     */
    static List<File> newSyncCopies(Context c) {
        File f = chosen(c);
        List<File> found = new ArrayList<>();
        if (f == null || !f.isDirectory()) return found;
        File parent = f.getParentFile();
        String[] beside = parent == null ? null : parent.list();
        if (beside != null)
            for (String n : beside) if (!n.equals(f.getName()) && n.startsWith(f.getName()) && syncCopy(n)) found.add(new File(parent, n));
        strays(f, found, 0);
        List<String> shown = Arrays.asList(AppHome.read(file(c, "sync_copies_seen.txt")).split("\n"));
        List<File> fresh = new ArrayList<>();
        StringBuilder all = new StringBuilder();
        for (File k : found) {
            all.append(k.getAbsolutePath()).append('\n');
            if (!shown.contains(k.getAbsolutePath())) fresh.add(k);
        }
        AppHome.writeText(file(c, "sync_copies_seen.txt"), all.toString());
        return fresh;
    }

    private static void strays(File dir, List<File> out, int depth) {
        File[] kids = dir.listFiles();
        if (kids == null || depth > 12) return;
        for (File k : kids) {
            if (k.getName().startsWith(".")) continue;
            boolean saveFile = k.isFile() && base(k.getName()) != null && k.getParentFile().getName().equals("00000001");
            if (syncCopy(k.getName()) && !saveFile) out.add(k);
            else if (k.isDirectory()) strays(k, out, depth + 1);
        }
    }

    // khorne-ports helpers removed above (Heavenfall saves stay isolated, B487)

    // ---- 1.2: the game in the background (GameActivity's onStop and onStart, in this order on one thread)
    static final java.util.concurrent.ExecutorService IO = java.util.concurrent.Executors.newSingleThreadExecutor();
    static final int BACK_FINE = 0, BACK_CHANGED = 1, BACK_OPEN = 2;
    static String otherDevice;  // (BACK_OPEN: which one)

    /** Gone to the background: the save as it is now, and this device's mark out of the folder (closed from there, none stays). */
    static void away(Context c) {
        File f = chosen(c);
        if (f == null) return;
        remember(c);
        unmark(c, f);
    }

    /** Back: another device's fresh mark there (BACK_OPEN: this one's not written over), the save changed meanwhile
     *  (BACK_CHANGED, said once), else this device's mark again. */
    static int back(Context c) {
        File f = chosen(c);
        if (f == null || !f.isDirectory()) return BACK_FINE;
        Map<String, String> m = markOf(f);
        long time = parse(m.get("time")), now = System.currentTimeMillis() / 1000;
        if (time > 0 && !closed(m) && now - time < FRESH_S && now >= time - 60 && m.containsKey("id") && !m.get("id").equals(deviceId(c))) {
            otherDevice = m.containsKey("name") ? m.get("name") : "?";
            return BACK_OPEN;
        }
        Map<String, String> seen = keys(file(c, "save_folder_seen.txt"));
        long sum = fingerprint(f);
        boolean changed = f.getAbsolutePath().equals(seen.get("folder")) && seen.get("sum") != null && sum != 0
                && !Long.toHexString(sum).equals(seen.get("sum"));
        writeMark(c, f, now);
        if (changed) remember(c);
        return changed ? BACK_CHANGED : BACK_FINE;
    }

    // ---- this device (device.txt, shared with app_native/android_main.cpp)
    private static Map<String, String> device(Context c) {
        File f = file(c, "device.txt");
        Map<String, String> m = keys(f);
        if (!m.containsKey("id") || m.get("id").isEmpty()) {
            byte[] b = new byte[8];
            new SecureRandom().nextBytes(b);
            StringBuilder hex = new StringBuilder();
            for (byte x : b) hex.append(String.format(Locale.ROOT, "%02x", x));
            m.put("id", hex.toString());
            m.put("name", Build.MODEL == null || Build.MODEL.isEmpty() ? "Android" : Build.MODEL);
            AppHome.writeText(f, "id=" + m.get("id") + "\nname=" + m.get("name") + "\n");
        }
        return m;
    }
    static String deviceId(Context c) { return device(c).get("id"); }
    static String deviceName(Context c) {
        String n = device(c).get("name");
        return n == null || n.isEmpty() ? Build.MODEL : n;
    }
}
