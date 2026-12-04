package com.mh4u.port;

import android.content.Context;
import android.util.Log;

import java.io.File;

import io.github.popzol.heavenfall.OwnSave;
import io.github.popzol.heavenfall.SavesText;
import io.github.popzol.heavenfall.app.HeavenfallNative;
import io.github.popzol.heavenfall.app.Locations;

/**
 * heavenfall: the save's operations through the native saves layer (heavenfall/jni/hf_saves.h), on the save the game uses
 * (Settings, Save folder: the app's own or the chosen folder): the page's Bring, Take to MH4U and Restore
 * (HuntersActivity), and the move the update owes (OwnSave's mark). Never while the game runs: the callers are the start
 * gate (before the game opens), the update's end (the game is closed for an update) and the page (More waits for the
 * game to close).
 */
public final class SaveMove {
    private static final String TAG = "MH4U";
    /** The move's answer, kept for the next start to tell when the update made it (it has no screen of its own). */
    private static final String NOTICE = "move_notice.txt";

    private SaveMove() {
    }

    static File state(Context c) {
        return new File(AppHome.home(c), "save_state");
    }

    static File backups(Context c) {
        return new File(SaveFolder.backups(c), "hunters");
    }

    /** An operation on the active save with the installed mod's own extdata (or `own`, the mark's). */
    static synchronized SavesText run(Context c, int op, long own, int slot, boolean yes) {
        File root = SaveFolder.active(c);
        String answer;
        try {
            answer = HeavenfallNative.saves(op, SaveFolder.sdmc(root), SaveFolder.gameTitle(c), own, backups(c), state(c),
                    slot, yes);
        } catch (UnsatisfiedLinkError e) {
            answer = "code=-100\n";
        }
        Log.i(TAG, "saves " + op + " slot " + slot + (yes ? " (yes)" : "") + ": " + answer.replace('\n', ' '));
        return SavesText.parse(answer);
    }

    static SavesText run(Context c, int op, int slot, boolean yes) {
        return run(c, op, SaveFolder.installedOwnId(c), slot, yes);
    }

    /**
     * The move the update owes, made now when its mark is there: the mark goes once it is made or has nothing left to do.
     * {title, text} for the player, or null when there was nothing to move.
     */
    public static synchronized String[] runIfOwed(Context c) {
        File installed = Locations.installedFile(c);
        long own = OwnSave.pending(installed);
        if (own < 0) return null;
        if (SaveFolder.check(c, true) != null) return null;   // (the folder is not there now: the gate says so; tried again)
        SavesText t = run(c, HeavenfallNative.SAVES_MOVE, own, 0, false);
        if (t.number("done", 0) == 1) OwnSave.clear(installed);
        return t.moveNotice(Look.es());
    }

    /** At the update's end: the move made at once (the update's own moment); what it said waits for the next start. */
    public static void afterUpdate(Context c) {
        try {
            String[] said = runIfOwed(c);
            //noinspection ResultOfMethodCallIgnored
            state(c).mkdirs();
            if (said != null) AppHome.writeText(new File(state(c), NOTICE), said[0] + "\n" + said[1]);
        } catch (RuntimeException e) {
            Log.w(TAG, "the move after the update: " + e + " (tried again at the next start)");
        }
    }

    /** What a move made at the update's end said, once ({title, text}), or null. */
    static String[] takeNotice(Context c) {
        File f = new File(state(c), NOTICE);
        String text = AppHome.read(f);
        //noinspection ResultOfMethodCallIgnored
        f.delete();
        int cut = text.indexOf('\n');
        return cut <= 0 ? null : new String[] {text.substring(0, cut), text.substring(cut + 1)};
    }
}
