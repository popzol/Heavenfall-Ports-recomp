package com.mh4u.port;

import android.content.Context;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import java.io.File;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** The game and the launcher read the same home.txt. Only app settings can be repaired on startup.
 * On Android 9 and 10 the home is private, even when saves come from the external folder. */
final class AppHome {
    private static final String TAG = "MH4U";
    private static final String MARK = "home.txt", MOVED = "home_moved.txt";
    // (what is never copied or repaired: what is made again)
    private static final String[] SKIP = {"cache", "shots"};

    private AppHome() {}

    /** The folder: the private one once ensure() moved there, else the external one (the private one with no external storage). */
    static File home(Context c) {
        // BEGIN heavenfall: Android 9 and 10, the private folder always
        if (privateOnly()) return c.getFilesDir();
        // END heavenfall
        File moved = chosen(c);
        if (moved != null) return moved;
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    /** The external files folder, where game files may have been put by hand (data/): null when there is none. */
    static File external(Context c) { return c.getExternalFilesDir(null); }

    private static File chosen(Context c) {
        File mark = new File(c.getFilesDir(), MARK);
        if (!mark.isFile()) return null;
        String path = read(mark);
        return path.isEmpty() ? null : new File(path);
    }

    /** At the start, before anything is written (GameFolderActivity, and GameActivity for a test run started with adb). */
    static synchronized void ensure(Context c) {
        File own = c.getFilesDir(), note = new File(own,"save_backups/auto/operation");
        try {
            if (read(note).startsWith("migration\n")) {
                // Don't retry a cut migration. Route both launchers to the surviving hunters.
                write(new File(own,MARK),own.getAbsolutePath());
                keepHunters(c);
            } else if (!note.exists() && !new File(home(c),"save_backups/auto/operation").exists()) ensureHome(c);
        } catch (IOException e) { Log.w(TAG, "Home: " + e); }
    }

    static void keepHunters(Context c) throws IOException {
        keepHunters(home(c),SaveFolder.active(c),external(c));
    }

    static void keepHunters(File home, File active, File ext) throws IOException {
        if (ext == null || SaveFolder.describe(active).hunters != 0) return;
        File original = new File(ext,"user");
        if (SaveFolder.describe(original).hunters > 0) write(new File(home,"save_folder.txt"),original.getAbsolutePath());
    }

    private static void ensureHome(Context c) throws IOException {
        File chosen = chosen(c);
        if (chosen != null && (!privateOnly() || chosen.equals(c.getFilesDir()))) return;
        File ext = c.getExternalFilesDir(null);
        if (ext == null) return;  // (no external storage at this moment: the private folder for this run, nothing decided)
        int err = privateOnly() ? OsConstants.EACCES : probe(ext);
        if (err == 0) {
            for (String name : SETTINGS) {
                File file = new File(ext,name);
                if (file.isFile() && !file.canWrite() && file.canRead()) SaveFolder.copyChecked(file,file);
            }
            return;
        }
        if (err != OsConstants.EACCES && err != OsConstants.EPERM) {
            Log.w(TAG, "home: " + ext + " can't be written (" + OsConstants.errnoName(err) + "): left as it is");
            return;
        }
        File own = c.getFilesDir();
        int[] count = {0};
        if (SaveFolder.describe(new File(own,"user")).hunters>0) {
            write(new File(own,MARK),own.getAbsolutePath());
            return;
        }
        Snapshots.apply("migration",new File(own,"user"),own,null);
        File[] kids = ext.listFiles();
        if (kids == null) throw new IOException("Cannot list " + ext);
        for (File k : kids) {
            if (skipped(k.getName())) continue;
            if (k.isDirectory() ? OWNED.contains(k.getName()) : k.isFile() && k.length() <= (4L << 20))
                copyTree(k, new File(own,k.getName()),count);
        }
        if (!privateOnly()) writeText(new File(own,MOVED),ext.getAbsolutePath());
        write(new File(own,MARK),own.getAbsolutePath());
        Snapshots.apply("done",new File(own,"user"),own,null);
        Log.i(TAG, "home: " + count[0] + " file(s) copied from " + ext);
    }

    // Before Android 11 keep the home private and never import executable mods.
    static boolean privateOnly() { return android.os.Build.VERSION.SDK_INT < 30; }

    /** Once after a move: the old folder (shown to the player), else null. The note is gone afterwards. */
    static String movedNotice(Context c) {
        File f = new File(c.getFilesDir(), MOVED);
        if (!f.isFile()) return null;
        String old = read(f);
        f.delete();
        return old.isEmpty() ? "Android/data/" + c.getPackageName() : old;
    }

    private static boolean skipped(String name) {
        for (String s : SKIP) if (s.equals(name)) return true;
        return name.startsWith(".") || name.endsWith(".tmp");
    }

    /** 0: a new file can be made and deleted in dir; else the errno that stopped it. */
    static int probe(File dir) {
        File p = new File(dir, ".mh4u-probe-" + android.os.Process.myPid());
        try {
            FileDescriptor fd = Os.open(p.getAbsolutePath(), OsConstants.O_CREAT | OsConstants.O_EXCL | OsConstants.O_WRONLY, 0600);
            Os.close(fd);
            Os.remove(p.getAbsolutePath());
            return 0;
        } catch (ErrnoException e) {
            return e.errno;
        }
    }

    private static final java.util.List<String> OWNED = java.util.Arrays.asList("user", "save_import", "save_backups");
    private static final String[] SETTINGS = {"game_folder.txt","launch.txt","save_folder.txt"};

    private static void copyTree(File from, File to, int[] count) throws IOException {
        if (Files.isSymbolicLink(from.toPath()) || Files.isSymbolicLink(to.toPath())) throw new IOException("Link in " + from);
        if (from.isDirectory() && (from.getName().equals("cache") ||
                privateOnly() && from.toPath().endsWith("user/load/mods"))) return;
        if (from.isDirectory()) {
            to.mkdirs();
            File[] list = from.listFiles();
            if (list == null) throw new IOException("Cannot list " + from);
            for (File f : list) copyTree(f, new File(to, f.getName()), count);
            return;
        }
        if (to.exists()) return;
        SaveFolder.copyChecked(from,to);
        count[0]++;
    }

    static void copy(File from, File to) throws IOException {
        try (FileInputStream in = new FileInputStream(from); FileOutputStream out = new FileOutputStream(to)) {
            byte[] buf = new byte[1 << 16];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            out.getFD().sync();
        }
        if (to.length() != from.length()) throw new IOException("short copy");
    }

    /** Replace a setting only once the temporary file is whole. */
    static void write(File f, String text) throws IOException {
        File tmp = File.createTempFile("write-", ".tmp",f.getParentFile());
        try {
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(text.getBytes(StandardCharsets.UTF_8));
                out.getFD().sync();
            }
            Files.move(tmp.toPath(),f.toPath(),StandardCopyOption.ATOMIC_MOVE);
        } finally { tmp.delete(); }
    }

    /** write(), with no exception: false when it couldn't. */
    static boolean writeText(File f, String text) {
        try {
            write(f, text);
            return true;
        } catch (IOException e) {
            Log.e(TAG, "writing " + f + ": " + e);
            return false;
        }
    }

    /** A small text file, trimmed: "" when it can't be read. */
    static String read(File f) {
        String text = io.github.popzol.heavenfall.Records.read(f);
        return text == null ? "" : text.trim();
    }
}
