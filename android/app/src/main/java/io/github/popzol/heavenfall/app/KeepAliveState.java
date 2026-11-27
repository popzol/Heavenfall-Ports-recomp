package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.content.SharedPreferences;

import io.github.popzol.heavenfall.BatteryAsk;

/**
 * What the app remembers for keeping a build alive, in its own small preferences: that the battery question was put
 * to the player (once, whatever the answer), that the tip about the phone's cleaner went through a whole build, and how
 * many times in a row Home resumed a cut build by itself. Nothing here is the player's setting.
 */
final class KeepAliveState {
    private static final String PREFS = "heavenfall_keepalive";
    private static final String BATTERY_ASKED = "battery_asked";
    private static final String TIP_SHOWN = "tip_shown";
    private static final String AUTO_RESUMES = "auto_resumes";

    private KeepAliveState() {
    }

    private static SharedPreferences prefs(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /** The battery question's memory ({@link BatteryAsk#ask}). */
    static BatteryAsk.Memory batteryMemory(Context c) {
        SharedPreferences p = prefs(c);
        return new BatteryAsk.Memory() {
            @Override
            public boolean asked() {
                return p.getBoolean(BATTERY_ASKED, false);
            }

            @Override
            public void remember() {
                p.edit().putBoolean(BATTERY_ASKED, true).apply();
            }
        };
    }

    static boolean tipShown(Context c) {
        return prefs(c).getBoolean(TIP_SHOWN, false);
    }

    static void tipDone(Context c) {
        prefs(c).edit().putBoolean(TIP_SHOWN, true).apply();
    }

    static int autoResumes(Context c) {
        return prefs(c).getInt(AUTO_RESUMES, 0);
    }

    static void countAutoResume(Context c) {
        prefs(c).edit().putInt(AUTO_RESUMES, autoResumes(c) + 1).commit();   // (commit: the app may be ended at once)
    }

    /** A job ended well: the next cut build gets its resumes again. */
    static void resetAutoResumes(Context c) {
        prefs(c).edit().putInt(AUTO_RESUMES, 0).apply();
    }
}
