package com.mh4u.port;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

/** Daily and post-install copies in the public folder survive an uninstall. */
final class SaveBackup {
    private static final String TAG = "MH4U";
    static final int KEEP = 5;
    static final long DAY_MS = 20 * 60 * 60_000L;    // (a little less than a day: a player who starts at the same hour)
    private SaveBackup() {}

    /** Whether a folder is inside the app's own storage (Android/data/<package>, or its private folder). */
    static boolean insideApp(Context c, File f) {
        String p = f.getAbsolutePath() + File.separator;
        File ext = c.getExternalFilesDir(null);
        if (ext != null && p.startsWith(ext.getParentFile().getAbsolutePath() + File.separator)) return true;
        return p.startsWith(c.getFilesDir().getParentFile().getAbsolutePath() + File.separator);
    }

    /** At each start, before the game reads the save: a backup when one is due (above). Returns what it did, for the log. */
    static String run(Context c) {
        File root = SaveFolder.active(c), sdmc = new File(root, "sdmc");
        if (!sdmc.isDirectory()) return "no save";
        long installed = 0;
        String version = "?";
        try {
            PackageInfo info = c.getPackageManager().getPackageInfo(c.getPackageName(), 0);
            installed = info.lastUpdateTime;
            version = info.versionName;
        } catch (Exception ignored) {
        }
        File state = new File(AppHome.home(c), "save_backup_state.txt");
        long lastInstall = 0, lastDaily = 0;
        for (String line : AppHome.read(state).split("\n")) {
            try {
                if (line.startsWith("installed=")) lastInstall = Long.parseLong(line.substring(10).trim());
                if (line.startsWith("daily=")) lastDaily = Long.parseLong(line.substring(6).trim());
            } catch (NumberFormatException ignored) {
            }
        }
        long now = System.currentTimeMillis();
        boolean update = installed != 0 && installed != lastInstall, inside = insideApp(c, root);
        boolean daily = inside && (now - lastDaily >= DAY_MS || now < lastDaily);
        if (!update && !daily) return "none due";
        File base = PublicFolder.backups(c);
        if (base == null) base = SaveFolder.backups(c);
        String kind = update ? "update-" + version.replaceAll("[^0-9A-Za-z.]", "") : "daily";
        String name = new SimpleDateFormat("yyyy-MM-dd_HHmm", Locale.ROOT).format(new Date(now)) + "_" + kind;
        File dest = new File(base,name), tmp = new File(base,name+"."+java.util.UUID.randomUUID()+".part");
        try {
            File snapshot = new File(Snapshots.apply("export",root,AppHome.home(c),null));
            SaveFolder.copyTree(new File(snapshot,"sdmc"),new File(tmp,"sdmc"));
            if (dest.exists() || !new File(tmp,".heavenfall-backup").createNewFile() || !tmp.renameTo(dest))
                throw new IOException("Cannot publish " + dest);
            boolean sound = Snapshots.apply("sound",snapshot,AppHome.home(c),null) == null;
            if (sound) prune(base, update ? "_update-" : "_daily");
            AppHome.writeText(state, "installed=" + installed + "\ndaily=" + (inside ? now : lastDaily) + "\n");
            return "the save backed up to " + dest + (sound ? "" : ", with a damaged file");
        } catch (IOException e) {
            SaveFolder.deleteTree(tmp);
            Log.w(TAG, "save backup: " + e);
            return "failed: " + e;
        }
    }

    /** The last KEEP backups of a kind (their names end with it, after the date) kept; the older ones deleted. */
    static void prune(File base, String kind) {
        File[] all = base.listFiles((d, n) -> n.matches("\\d{4}-\\d{2}-\\d{2}_\\d{4}" + kind + ".*") && !n.endsWith(".part") && new File(new File(d,n),".heavenfall-backup").isFile());
        if (all == null || all.length <= KEEP) return;
        Arrays.sort(all, (a, b) -> a.getName().compareTo(b.getName()));
        for (int i = 0; i < all.length - KEEP; i++)
            if (io.github.popzol.heavenfall.UpdateBackups.covers(all[all.length-1],all[i])) SaveFolder.deleteTree(all[i]);
    }
}
