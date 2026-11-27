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
     * Starts the update job for {@code choice}: the game, its update and (when wanted) MH XX are the files found in the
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
        JobPaths paths = Locations.paths(a, found.gameFile, found.updateFile, choice.xx ? found.xxFile : null);
        try {
            return UpdateService.start(a, new UpdateRequest(edition.id, paths, facts.appVersion, choice.xx, choice.forceMod,
                    choice.forceBuild, 0, facts.options.variant()));   // heavenfall (A16): the options' variant
        } catch (IllegalArgumentException e) {
            // the request is not valid (the app's version could not be read): nothing starts
            Toast.makeText(a, Texts.resolve(a, "hf_fail_unexpected"), Toast.LENGTH_LONG).show();
            return false;
        }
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
        DumpScan.Found found = facts.found;
        if (GameOpen.isOpen()) {   // the game screen is open (Home came over it): back to it. A game that started and closed is not (A14)
            a.finish();
            return;
        }
        Thread t = new Thread(() -> {
            Locations.recoverMod(a);   // the game reads the mod: a swap cut short is put right first
            String problem = found.gameFile != null && found.updateFile != null
                    ? HeavenfallScreens.prepareGame(a, found.gameFile, found.updateFile) : null;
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
     * options, so the one place that opens them is this function: today it says how to get there and offers Android's
     * Bluetooth settings; the options-only start (Home's Options, A15 / A16) points it at the options' Controller page.
     */
    static void openControllerOptions(Activity a) {
        java.util.List<String> names = ConnectedPads.names();
        io.github.popzol.heavenfall.Text connected = io.github.popzol.heavenfall.PadDevices.connectedLine(names);
        String body = Texts.resolve(a, ScreenTexts.PAD_TEXT) + "\n\n"
                + Texts.resolve(a, connected == null ? ScreenTexts.PAD_NONE : connected);
        HeavenfallScreens.notice(a, Texts.resolve(a, ScreenTexts.PAD_TITLE), body,
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.BLUETOOTH), true, () -> openBluetoothSettings(a)),
                new HeavenfallScreens.Choice(Texts.resolve(a, ScreenTexts.CLOSE), false, null));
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
