package com.mh4u.port;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

import io.github.popzol.heavenfall.AutoResume;
import io.github.popzol.heavenfall.ProcessExit;
import io.github.popzol.heavenfall.RunLogs;
import io.github.popzol.heavenfall.app.Config;

/**
 * What the builder keeps so a build the phone cut can go on and be understood: the record that the phone (not the
 * player) ended a run, the logs of the last runs, how the app's processes ended, and what Home reads of them
 * ({@link AutoResume}). The rules are the pure classes'; this reads and writes the builder's files, which only this
 * package can reach. Heavenfall's own file.
 */
public final class KeepAlive {
    static final String LOG = "builder_log.txt";
    private static final String STOPPED_BY = "stopped_by.txt";
    private static final String EXITS_NOTED = "exits_noted.txt";
    private static final int EXITS_READ = 8;

    private KeepAlive() {}

    private static File stopFile(Context c) { return new File(BuilderTools.root(c), STOPPED_BY); }

    /** The run is starting: its log takes the place of the newest, and what the last run said about its end is forgotten. */
    static void beginRun(Context c) {
        RunLogs.rotate(AppHome.home(c), LOG, Config.tuning(c).keepAlive.logRuns);
        clearStop(c);
    }

    /** The phone ended this run (a time limit, a process closed by Android): Home may go on with it by itself. */
    static void markSystemStop(Context c, String why) {
        try {
            BuilderTools.writeText(stopFile(c), why);
        } catch (IOException ignored) {
        }
    }

    /** Forgets the record of how the last run ended (a new run, Start over, Discard). */
    static void clearStop(Context c) {
        stopFile(c).delete();
        new File(BuilderTools.root(c), EXITS_NOTED).delete();
    }

    /** How the builder's last run ended, for Home: what its records and the app's process exits say. */
    static AutoResume.Stop lastStop(Context c) {
        File state = BuilderService.stateFile(c);
        return AutoResume.classify(BuilderTools.readText(state), stopFile(c).isFile(), exits(c),
                state.lastModified(), Config.tuning(c).keepAlive.cleanerWords);
    }

    /** The builder's own record of a failure (last_failure.txt) while the last run ended in one; "" otherwise. */
    static String lastFailure(Context c) {
        if (!BuilderTools.readText(BuilderService.stateFile(c)).startsWith("failed")) return "";
        return BuilderTools.readText(new File(BuilderTools.root(c), "last_failure.txt"));
    }

    /** How the app's last processes ended, newest first (Android 11 and later; none before). */
    static List<ProcessExit> exits(Context c) {
        if (Build.VERSION.SDK_INT < 30) return Collections.emptyList();
        try {
            ActivityManager am = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
            List<ApplicationExitInfo> list = am.getHistoricalProcessExitReasons(c.getPackageName(), 0, EXITS_READ);
            List<ProcessExit> out = new ArrayList<>();
            for (ApplicationExitInfo e : list) {
                String desc = e.getDescription();
                out.add(new ProcessExit(e.getReason(), desc == null ? "" : Diag.mask(desc), e.getImportance(), e.getTimestamp(),
                        e.getProcessName()));
            }
            return out;
        } catch (RuntimeException e) {
            return Collections.emptyList();
        }
    }

    /**
     * The first start after a build was cut (state.txt still says "running", and no run is going on): how the app's
     * processes ended is written at the end of that run's log, once, so a shared log says what ended the build.
     */
    static void noteKilledBuild(Context c) {
        if (BuilderService.busy()) return;
        File state = BuilderService.stateFile(c);
        if (!BuilderTools.readText(state).startsWith("running")) return;
        File noted = new File(BuilderTools.root(c), EXITS_NOTED);
        String since = String.valueOf(state.lastModified());
        if (BuilderTools.readText(noted).equals(since)) return;
        try (FileOutputStream log = new FileOutputStream(BuilderService.logFile(c), true)) {
            List<ProcessExit> exits = exits(c);
            StringBuilder s = new StringBuilder("\nthe app was started again; this run never wrote its end. How the app's processes ended:\n");
            if (exits.isEmpty()) s.append("(Android did not say)\n");
            for (ProcessExit e : exits) s.append(e.line()).append('\n');
            s.append("the run's verdict from these: ").append(lastStop(c)).append('\n');
            log.write(s.toString().getBytes(StandardCharsets.UTF_8));
            BuilderTools.writeText(noted, since);
        } catch (IOException ignored) {
        }
    }
}
