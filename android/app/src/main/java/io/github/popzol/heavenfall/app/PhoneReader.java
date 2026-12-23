package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Handler;
import android.os.Looper;

import com.mh4u.port.HeavenfallBridge;
import com.mh4u.port.HeavenfallScreens;

import java.io.File;

import io.github.popzol.heavenfall.DumpIdentifier;
import io.github.popzol.heavenfall.DumpScan;
import io.github.popzol.heavenfall.HomeModel;
import io.github.popzol.heavenfall.LauncherMod;
import io.github.popzol.heavenfall.ModCode;
import io.github.popzol.heavenfall.PhoneFacts;
import io.github.popzol.heavenfall.UpdateCheck;

/**
 * Reads the phone into {@link PhoneFacts}: the permission and the game folder as the entry flow decides them, the
 * three dumps in the folder, {@code installed.json}, the code library, free space, available memory, battery, the
 * job and the app's version. The files are read off the main thread ({@link #readAsync}); the check for the latest
 * versions is {@link UpdateChecker}'s.
 */
public final class PhoneReader {
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static volatile DumpIdentifier identifier;

    private PhoneReader() {
    }

    /** The reader of the three dumps ({@link Wiring} sets the native one once per process). */
    public static void setIdentifier(DumpIdentifier replacement) {
        identifier = replacement;
    }

    /**
     * The three dumps of {@code folder} as Home reads them (the same reader and the same choice of the best copy of
     * each), for the game folder's own screen; reads files, so never on the main thread (B563).
     */
    public static DumpScan.Found scanFolder(Context context, File folder) {
        Context c = context.getApplicationContext();
        Wiring.install(c);
        io.github.popzol.heavenfall.Installed installed = UpdateCheck.readInstalled(Locations.installedFile(c));
        String prefer = installed == null ? null : installed.region;
        DumpScan.Found found = DumpScan.scan(folder, identifier, prefer);
        FolderLogs.look(c, "the game folder screen's look", HeavenfallScreens.hasAccess(c), folder, found, prefer);
        return found;
    }

    /** Called on the main thread; {@code done} runs on the main thread with the facts. */
    public interface Done {
        void onRead(PhoneFacts facts);
    }

    public static void readAsync(Context context, Done done) {
        Context c = context.getApplicationContext();
        Thread t = new Thread(() -> {
            PhoneFacts facts = read(c);
            MAIN.post(() -> done.onRead(facts));
        }, "heavenfall-read");
        t.setDaemon(true);
        t.start();
    }

    /** Reads everything; reads files, so never on the main thread. */
    public static PhoneFacts read(Context c) {
        PhoneFacts f = new PhoneFacts();
        Wiring.install(c);
        HeavenfallScreens.ensureHome(c);
        Locations.recoverMod(c);   // before anything reads the mod: a swap cut short is put right
        f.appVersion = appVersion(c);
        f.permission = HeavenfallScreens.hasAccess(c);
        File saved = HeavenfallScreens.savedFolder(c);
        File folder = f.permission && saved != null && saved.isDirectory() ? saved : null;
        f.folder = folder;
        Locations.base(c).mkdirs();
        f.installed = UpdateCheck.readInstalled(Locations.installedFile(c));
        // (E3) a folder with both regions' files keeps the region of the installed mod
        if (folder != null) f.found = DumpScan.scan(folder, identifier, f.installed == null ? null : f.installed.region);
        // (B563) the game folder's log: at the app's start, then each time what Home finds there changes
        FolderLogs.look(c, "Home's look at the game folder", f.permission, saved, folder == null ? null : f.found,
                f.installed == null ? null : f.installed.region);
        // (about 25 MB hashed, a fraction of a second: the mod's code, against installed.json)
        if (f.installed != null) f.modCodeOnDisk = ModCode.digestOrNull(LauncherMod.modDir(Locations.home(c)));
        f.wantedId = HeavenfallBridge.wantedId(c);
        f.library = PhoneLibraryBuilder.stateOf(c);
        PhoneConditions conditions = new PhoneConditions(c);
        f.freeBytes = conditions.freeBytes();
        f.memoryInAllMb = conditions.memoryInAllMb();
        f.builderWorkBytes = HeavenfallBridge.workBytes(c);
        f.objectCacheBytes = HeavenfallBridge.cacheBytes(c);
        f.batteryPercent = conditions.batteryPercent();
        f.charging = conditions.charging();
        f.job = PhoneFacts.effectiveJob(UpdateService.running() ? HomeModel.Job.RUNNING : HomeModel.Job.NONE,
                UpdateService.jobState(c));
        f.gameOpen = io.github.popzol.heavenfall.GameOpen.isOpen();
        f.songBusy = io.github.popzol.heavenfall.SongWork.isBusy();
        // a build the phone cut: how the app's processes ended goes into the builder's log (once), and Home learns how the
        // last run ended (it goes on by itself when the phone cut it) and what the builder says of its last failure
        HeavenfallBridge.noteKilledBuild(c);
        f.buildStop = HeavenfallBridge.lastBuildStop(c);
        f.lastBuildFailure = HeavenfallBridge.lastBuildFailure(c);
        f.skipped = io.github.popzol.heavenfall.Skipped.read(Locations.skippedFile(c));
        f.options = io.github.popzol.heavenfall.HeavenfallOptions.read(Locations.optionsFile(c));   // (A16)
        String notice = io.github.popzol.heavenfall.Records.read(Locations.regionNoticeFile(c));   // (E3)
        f.regionNotice = notice != null && io.github.popzol.heavenfall.RegionSave.isNoticeKey(notice.trim()) ? notice.trim() : null;
        f.undoImport = HeavenfallScreens.undoImportAvailable(c);   // (More's Undo the import)
        // B367: the phone refused the app's own install (or this brand never allows it): the offer is on while its note and APK are there
        io.github.popzol.heavenfall.JobPaths.Places places = Locations.places(c);
        f.installByHand = io.github.popzol.heavenfall.ByHandInstall.pending(places,
                new File(places.downloads, Config.editions(c).app().apk), f.appVersion);
        return f;
    }

    private static String appVersion(Context c) {
        try {
            return c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException e) {
            return "";
        }
    }

}
