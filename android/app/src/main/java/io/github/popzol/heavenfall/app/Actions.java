package io.github.popzol.heavenfall.app;

import android.Manifest;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.PowerManager;
import android.provider.Settings;
import android.widget.Toast;

import com.mh4u.port.HeavenfallBridge;
import com.mh4u.port.HeavenfallScreens;

import io.github.popzol.heavenfall.BatteryAsk;
import io.github.popzol.heavenfall.DumpScan;
import io.github.popzol.heavenfall.Editions;
import io.github.popzol.heavenfall.GameOpen;
import io.github.popzol.heavenfall.JobPaths;
import io.github.popzol.heavenfall.NotificationAsk;
import io.github.popzol.heavenfall.PhoneFacts;
import io.github.popzol.heavenfall.ScreenTexts;
import io.github.popzol.heavenfall.StartChoice;
import io.github.popzol.heavenfall.UpdateRequest;

/** What the buttons of the screens do outside the screens: start the job, ask for the install permission, play. */
final class Actions {
    private Actions() {
    }

    /**
     * Starts the update job for {@code choice}: the game, its update and any optional games are the files found in the
     * game folder, and the library is built in that folder. False when the files are not there or the job did not start
     * (the progress then says why). With the app in front, as Android needs for a foreground service.
     */
    static boolean start(Activity a, PhoneFacts facts, StartChoice choice) {
        DumpScan.Found found = facts.found;
        if (facts.folder == null || found.gameFile == null || found.updateFile == null) {
            Toast.makeText(a, Texts.resolve(a, "hf_fail_build_game_files") + " " + Texts.resolve(a, "hf_advice_game_files"),
                    Toast.LENGTH_LONG).show();
            return false;
        }
        Editions.Edition edition = Config.editions(a).first();
        JobPaths paths = Locations.paths(a, found.gameFile, found.updateFile, !choice.forceBuild && choice.xx ? found.xxFile : null,
                !choice.forceBuild && choice.mh4g ? found.mh4gFile : null);
        try {
            return UpdateService.start(a, new UpdateRequest(edition.id, paths, facts.appVersion, choice.xx, choice.mh4g,
                    choice.forceMod, choice.forceBuild, 0, facts.options.variant(),
                    found.regionOrUsa()));   // heavenfall (A16): the options' variant; (E3) the game's region
        } catch (IllegalArgumentException e) {
            // the request is not valid (the app's version could not be read): nothing starts
            Toast.makeText(a, Texts.resolve(a, "hf_fail_unexpected"), Toast.LENGTH_LONG).show();
            return false;
        }
    }

    /** When Home handed the APK to Android's installer (0: it did not, or the return was logged). */
    private static volatile long byHandAt;

    /**
     * Home's Install the new version (B367, after the phone refused the app's silent install, or on a brand that never
     * allows it): writes the job's resume note (the new app goes on with the job from it, as after the silent install)
     * and hands the downloaded APK to Android's own installer, with Home on the screen: {@code ACTION_VIEW} of the APK
     * through {@link ApkProvider}. The checks of the silent path run first (this app, newer, the same signers). The APK
     * is read off the main thread. When the player cancels in Android's installer Home is shown again with the button
     * ({@link #backFromTheInstaller}); when the app is replaced, {@code PackageReplacedReceiver} goes on with the job.
     */
    static void installByHand(Activity a, String runningVersion) {
        if (SongGate.refuses(a)) return;   // (Android ends the app when it is replaced)
        Context app = a.getApplicationContext();
        new Thread(() -> {
            io.github.popzol.heavenfall.JobPaths.Places places = Locations.places(app);
            java.io.File apk = new java.io.File(places.downloads, Config.editions(app).app().apk);
            String problem = null;
            try {
                SelfUpdate.verify(app, apk);
                if (!io.github.popzol.heavenfall.ByHandInstall.prepare(places, apk, runningVersion)) {
                    problem = "nothing is pending (the APK or the kept note is gone, or the app is already the new one)";
                }
            } catch (io.github.popzol.heavenfall.UpdateException e) {
                problem = "the APK is not usable: " + e.getMessage();
            } catch (java.io.IOException | RuntimeException e) {
                problem = "the resume note could not be written: " + e;
            }
            String stop = problem;
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                if (stop != null) {
                    android.util.Log.w(UpdateService.TAG, "app install by hand: not started, " + stop);
                    Toast.makeText(a, Texts.resolve(a, "hf_fail_self_unreadable") + " " + Texts.resolve(a, "hf_advice_download_again"),
                            Toast.LENGTH_LONG).show();
                    return;
                }
                Intent view = new Intent(Intent.ACTION_VIEW).setDataAndType(ApkProvider.uri(a, apk.getName()), ApkProvider.MIME)
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                try {
                    android.util.Log.w(UpdateService.TAG, "app install by hand: the APK goes to Android's installer ("
                            + apk.length() + " bytes; " + SelfUpdate.phoneFacts(a) + ")");
                    byHandAt = System.currentTimeMillis();
                    a.startActivity(view);
                } catch (RuntimeException e) {
                    byHandAt = 0;
                    android.util.Log.w(UpdateService.TAG, "app install by hand: Android's installer did not open: " + e);
                    Toast.makeText(a, Texts.resolve(a, "hf_fail_self_failed") + " " + Texts.resolve(a, "hf_advice_resume"),
                            Toast.LENGTH_LONG).show();
                }
            });
        }, "heavenfall-install-by-hand").start();
    }

    /**
     * Home is on the screen again after {@link #installByHand}: the app was not replaced (the player cancelled in
     * Android's installer, or it did not install), so the log says so; Home shows the button again by itself.
     */
    static void backFromTheInstaller(String runningVersion) {
        long at = byHandAt;
        if (at == 0) return;
        byHandAt = 0;
        android.util.Log.w(UpdateService.TAG, "app install by hand: back on Home after " + (System.currentTimeMillis() - at) / 1000
                + " s, the app was not replaced (still " + runningVersion + "): the button is offered again");
    }

    /** Resume's Discard: asks first (the unfinished update is deleted, the installed game stays); {@code go} on yes. */
    static void askDiscard(Activity a, Runnable go) {
        HeavenfallScreens.notice(a, Texts.resolve(a, ScreenTexts.DISCARD_TITLE), Texts.resolve(a, ScreenTexts.DISCARD_TEXT),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.DISCARD), true, go),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.CANCEL), false, null));
    }

    /** Asks the player to allow installs, with the sentence that says why; the settings open on "Open settings". */
    static void askAllowInstalls(Activity a) {
        HeavenfallScreens.notice(a, Texts.resolve(a, ScreenTexts.ALLOW_TITLE), Texts.resolve(a, ScreenTexts.ALLOW_TEXT),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.ALLOW), true,
                        () -> a.startActivity(SelfUpdate.allowInstallsIntent(a))),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.NOT_NOW), false, null));
    }

    private static final String NOTIFY_PREFS = "heavenfall_notify";
    private static final String NOTIFY_ASKED = "asked";
    private static final int NOTIFY_REQUEST = 4711;

    /**
     * Android 13 and later: when the first job runs, says why the job's notification is useful and asks Android to
     * show notifications ({@link NotificationAsk}); once, whatever the answer. The job runs the same without it.
     */
    static void askNotifications(Activity a) {
        if (Build.VERSION.SDK_INT < NotificationAsk.FIRST_SDK) return;
        boolean granted = a.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED;
        boolean asked = a.getSharedPreferences(NOTIFY_PREFS, Context.MODE_PRIVATE).getBoolean(NOTIFY_ASKED, false);
        if (!NotificationAsk.shouldAsk(Build.VERSION.SDK_INT, granted, asked)) return;
        a.getSharedPreferences(NOTIFY_PREFS, Context.MODE_PRIVATE).edit().putBoolean(NOTIFY_ASKED, true).apply();
        HeavenfallScreens.notice(a, Texts.resolve(a, ScreenTexts.NOTIFY_TITLE), Texts.resolve(a, ScreenTexts.NOTIFY_TEXT),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.ALLOW_NOTIFICATIONS), true,
                        () -> a.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, NOTIFY_REQUEST)),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.NOT_NOW), false, null));
    }

    /**
     * Before a job that builds: once, with the reason, asks Android to leave the app out of battery optimisation (a
     * phone's battery manager may end an app that works long in the background). {@code go} starts the job and says
     * whether it started; it runs whatever the answer, and the request follows it (the app is in front for the start).
     * Without the question ({@link BatteryAsk}: not a build, the app is left out already, asked before) {@code go} runs
     * at once.
     */
    static void askBatteryThen(Activity a, boolean jobBuilds, java.util.function.BooleanSupplier go) {
        PowerManager pm = (PowerManager) a.getSystemService(Context.POWER_SERVICE);
        boolean ignoring = pm != null && pm.isIgnoringBatteryOptimizations(a.getPackageName());
        if (!BatteryAsk.ask(Build.VERSION.SDK_INT, ignoring, jobBuilds, KeepAliveState.batteryMemory(a))) {
            go.getAsBoolean();
            return;
        }
        HeavenfallScreens.notice(a, Texts.resolve(a, ScreenTexts.BATTERY_TITLE), Texts.resolve(a, ScreenTexts.BATTERY_TEXT),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.ALLOW_BATTERY), true, () -> {
                    if (go.getAsBoolean()) requestLeaveOutOfBatteryOptimisation(a);
                }),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.NOT_NOW), false, go::getAsBoolean));
    }

    /** Android's own request (a small dialog); a phone without it opens the battery settings list; else nothing. */
    private static void requestLeaveOutOfBatteryOptimisation(Activity a) {
        try {
            a.startActivity(new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                    Uri.parse("package:" + a.getPackageName())));
        } catch (RuntimeException e) {
            try {
                a.startActivity(new Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS));
            } catch (RuntimeException ignored) {
                // (no such screen on this phone: the build runs the same)
            }
        }
    }

    /**
     * Plays: the game's small files are made from the two dumps when they are not current, then the entry flow of the
     * game folder runs its own checks and starts the game (it shows its page when something is wrong).
     */
    static void play(Activity a, PhoneFacts facts) {
        if (SongGate.refuses(a)) return;
        DumpScan.Found found = facts.found;
        if (GameOpen.isOpen()) {   // the game screen is open (Home came over it): back to it. A game that started and closed is not (A14)
            a.finish();
            return;
        }
        Thread t = new Thread(() -> {
            Locations.recoverMod(a);   // the game reads the mod: a swap cut short is put right first
            String problem = found.gameFile != null && found.updateFile != null
                    ? HeavenfallScreens.prepareGame(a, found.gameFile, found.updateFile) : null;
            // (B563) the game folder's log: which files the game was made from, and how it went
            FolderLogs.note(a, "Play", java.util.Arrays.asList(
                    "game " + found.game + (found.gameFile == null ? "" : " (" + found.gameFile.getName() + ")")
                            + ", update " + found.update + (found.updateFile == null ? "" : " (" + found.updateFile.getName() + ")"),
                    found.gameFile == null || found.updateFile == null ? "the game's files were not prepared: one is missing"
                            : problem == null ? "the game's files were prepared from them" : "preparing them failed: " + problem));
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                if (problem != null) Toast.makeText(a, problem, Toast.LENGTH_LONG).show();
                else a.startActivity(HeavenfallScreens.playIntent(a));
            });
        }, "heavenfall-play");
        t.setDaemon(true);
        t.start();
    }

    /**
     * Options (Home and More): with the game open, its own settings panel comes up over it (Home steps aside, as Play
     * does); otherwise the options open in a process of their own with no game, and Home reads them again when it is back
     * (its onResume).
     */
    static void options(Activity a) {
        if (GameOpen.isOpen()) {   // the game screen is open: back to it, with its panel
            HeavenfallBridge.openOptionsInGame();
            a.finish();
            return;
        }
        a.startActivity(HeavenfallScreens.optionsIntent(a));
    }

    // BEGIN heavenfall (A22): controllers
    /**
     * More > Controllers. The controllers' own options (Controls > Controller: the buttons, the map) live in the game's
     * options, so the one place that opens them is this function: it opens the options (the options-only start of Home's
     * Options, or the game's own panel when the game is open) on the Controller page (A16).
     */
    static void openControllerOptions(Activity a) {
        // (A16) the options' own Controller page: the controllers connected, Connect a controller (Android's Bluetooth
        // settings), the buttons and the map. With the game open, its own panel comes up on that page.
        String page = io.github.popzol.heavenfall.OptionsLaunch.CONTROLLER_PAGE;
        String row = io.github.popzol.heavenfall.OptionsLaunch.CONTROLLER_ROW;
        if (GameOpen.isOpen() && HeavenfallScreens.openOptionsInGameAt(page, row)) {
            a.finish();
            return;
        }
        a.startActivity(HeavenfallScreens.optionsIntent(a, page, row));
    }

    /** Android's Bluetooth settings, where a controller is paired (no permission is needed to open them). */
    static void openBluetoothSettings(Context c) {
        try {
            c.startActivity(new Intent(Settings.ACTION_BLUETOOTH_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Toast.makeText(c, Texts.resolve(c, ScreenTexts.BLUETOOTH), Toast.LENGTH_SHORT).show();
        }
    }
    // END heavenfall

    /** The game folder chooser: the choice is kept, then {@code done} runs on the main thread. */
    static void chooseFolder(Activity a, Runnable done) {
        HeavenfallScreens.chooseFolder(a, Texts.resolve(a, ScreenTexts.FOLDER_TITLE), Texts.resolve(a, ScreenTexts.FOLDER_HERE),
                Texts.resolve(a, ScreenTexts.FOLDER_LOOK), dir -> {
                    Thread t = new Thread(() -> {
                        boolean saved = HeavenfallScreens.saveFolder(a, dir);
                        a.runOnUiThread(() -> {
                            if (!saved) Toast.makeText(a, Texts.resolve(a, ScreenTexts.FOLDER_FAILED), Toast.LENGTH_LONG).show();
                            done.run();
                        });
                    }, "heavenfall-folder");
                    t.setDaemon(true);
                    t.start();
                });
    }
}
