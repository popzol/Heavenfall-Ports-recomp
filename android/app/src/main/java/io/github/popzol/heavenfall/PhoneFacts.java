package io.github.popzol.heavenfall;

import java.io.File;

/**
 * What the phone says, read off the main thread by the Android side, in plain values: the permission, the game
 * folder and what is in it, {@code installed.json}, the installed mod's code, the code library, free space, memory,
 * battery, the job and the app's version. {@link #applyTo} puts them into the home model's input; the latest versions
 * and the check's state (filled by the check at open) are never touched.
 */
public final class PhoneFacts {
    public boolean permission;
    /** The game folder the player chose; null when none (or it is gone). */
    public File folder;
    public DumpScan.Found found = DumpScan.Found.NONE;
    /** What installed.json says, null when nothing is installed. */
    public Installed installed;
    /** The installed mod's code digest ({@link ModCode#digest}), null when the mod or its code is not there. */
    public String modCodeOnDisk;
    /** The code library in the app's private storage, as the builder sees it. */
    public LibraryBuilder.State library = new LibraryBuilder.State(false, "", null);
    /** The id of the tools this app builds with. */
    public String wantedId = "";
    public long freeBytes = -1;
    public long memoryInAllMb = -1;
    public long builderWorkBytes;
    public long objectCacheBytes;
    public int batteryPercent = -1;
    public boolean charging;
    public HomeModel.Job job = HomeModel.Job.NONE;
    public String appVersion = "";
    /** The game is open in its own task ({@link GameOpen}). */
    public boolean gameOpen;
    /** One of the player's songs is being made in this process. */
    public boolean songBusy;
    /**
     * How the builder's last run ended ({@link AutoResume#classify}) and what its record of a failure says ("compile 8");
     * read with the rest, off the main thread.
     */
    public AutoResume.Stop buildStop = AutoResume.Stop.NONE;
    public String lastBuildFailure = "";
    /** The update the player skipped ({@link Skipped}), null when none. */
    public Skipped skipped;
    /** (A16) Heavenfall's own options (heavenfall_options.json): the defaults when the player never set them. */
    public HeavenfallOptions options = HeavenfallOptions.defaults();
    /** The save the last import replaced is kept, not given back yet (More's Undo the import: {@link SaveTransfer}). */
    public boolean undoImport;
    /** (E3) The string resource of the notice about the save of a game that changed region, null when there is none. */
    public String regionNotice;
    /** B367: the app's own install is left to the player's button ({@link ByHandInstall#pending}); read off the main thread. */
    public boolean installByHand;

    public HomeModel.Storage storage() {
        if (!permission) return HomeModel.Storage.NO_PERMISSION;
        return folder == null ? HomeModel.Storage.NO_FOLDER : HomeModel.Storage.READY;
    }

    public HomeModel.Library library() {
        return installed != null
                ? installed.libraryState(library.present, library.id, wantedId, library.matches(installed))
                : Installed.libraryStateWithoutRecord(library.present);
    }

    /** The installed mod's code against the record (GOOD when nothing is installed: there is nothing to compare). */
    public HomeModel.ModCode modCode() {
        return modCode(installed, modCodeOnDisk);
    }

    public static HomeModel.ModCode modCode(Installed installed, String onDisk) {
        if (installed == null) return HomeModel.ModCode.GOOD;
        if (onDisk == null) return HomeModel.ModCode.MISSING;
        return onDisk.equals(installed.modCodeSha256) ? HomeModel.ModCode.GOOD : HomeModel.ModCode.CHANGED;
    }

    public void applyTo(HomeModel.Input in) {
        applyTo(in, true);
    }

    /** {@code mh4gOffered}: the edition has sets with MH4G ({@link Editions.Edition#offersMh4g}); without them its file counts as none. */
    public void applyTo(HomeModel.Input in, boolean mh4gOffered) {
        in.mh4gOffered = mh4gOffered;
        in.storage = storage();
        boolean ready = in.storage == HomeModel.Storage.READY;
        in.game = ready ? found.game : HomeModel.Source.MISSING;
        in.update = ready ? found.update : HomeModel.Source.MISSING;
        in.mh4g = ready && mh4gOffered ? found.mh4g : HomeModel.Source.MISSING;
        in.mh4gFile = ready && mh4gOffered && found.mh4gFile != null ? found.mh4gFile.getName() : null;
        in.xx = ready ? found.xx : HomeModel.Source.MISSING;
        in.gameFile = ready && found.gameFile != null ? found.gameFile.getName() : null;
        in.updateFile = ready && found.updateFile != null ? found.updateFile.getName() : null;
        in.xxFile = ready && found.xxFile != null ? found.xxFile.getName() : null;
        in.installed = installed;
        // (E3) the region of the files in the folder; with none known, the installed mod's (never a change the files do not say)
        in.region = found.region != null ? found.region : installed != null ? installed.region : Regions.USA;
        in.modCode = modCode();
        in.library = library();
        in.libraryId = library.id;
        in.appVersion = appVersion;
        in.freeBytes = freeBytes;
        in.memoryInAllMb = memoryInAllMb;
        in.builderWorkBytes = builderWorkBytes;
        in.objectCacheBytes = objectCacheBytes;
        in.batteryPercent = batteryPercent;
        in.charging = charging;
        in.job = job;
        in.gameOpen = gameOpen;
        in.songBusy = songBusy;
        in.lastBuildFailure = lastBuildFailure;
        in.skipped = skipped;
        in.chosenVariant = options.variant();   // (A16)
        in.undoImport = undoImport;
        in.installByHand = installByHand;
    }

    /**
     * The job as the home screen sees it: a running one; else what the last job left on disk ({@link JobState#left}).
     * A job that failed or was cancelled before it touched anything (a download, a declined APK install) leaves no
     * half-done job: the home screen shows its failure under the usual button, which goes on from the bytes there.
     */
    public static HomeModel.Job effectiveJob(HomeModel.Job fromService, HomeModel.Job leftOnDisk) {
        if (fromService != HomeModel.Job.NONE) return fromService;
        return leftOnDisk == null ? HomeModel.Job.NONE : leftOnDisk;
    }
}
