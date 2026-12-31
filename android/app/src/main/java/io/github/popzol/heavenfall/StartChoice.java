package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.List;

/**
 * What a tap that starts the update job asks for: which optional games are wanted and whether the mod or the
 * library is made again even when they are current, and which versions the player agreed to.
 */
public final class StartChoice {
    public final boolean xx, mh4g;
    public final boolean forceMod;
    public final boolean forceBuild;
    public final String modTarget, appTarget;

    private StartChoice(boolean xx, boolean mh4g, boolean forceMod, boolean forceBuild, String modTarget, String appTarget) {
        this.modTarget = modTarget;
        this.appTarget = appTarget;
        this.mh4g = mh4g;
        this.xx = xx;
        this.forceMod = forceMod;
        this.forceBuild = forceBuild;
    }

    /** Install, Update to X, Build and Reinstall (a mod changed outside the app), from the big button. */
    public static StartChoice forAction(HomeModel.Action action, HomeModel.Input in) {
        if (action == HomeModel.Action.BUILD || action == HomeModel.Action.APPLY_OPTIONS) {   // (A16: the options keep MH XX as it is)
            // (options are applied from a release: an edition without MH4G's sets has none to keep it with)
            boolean mh4g = keepsMh4g(in) && (action == HomeModel.Action.BUILD || in.mh4gOffered);
            return new StartChoice(keepsXx(in), mh4g, false, false,
                    action == HomeModel.Action.APPLY_OPTIONS ? in.latestMod : "", "");
        }
        if (action == HomeModel.Action.REINSTALL) return reinstall(in);
        boolean addsXx = in.targetXx() && !keepsXx(in);
        boolean appOnly = action == HomeModel.Action.UPDATE
                && (in.modProblem() != null || (!modChanges(in) && !in.mh4gChanges() && !addsXx));
        return forMod(in, appOnly, false);
    }

    /** More > Reinstall: the mod made again from the latest release, with MH XX when its dump is good. */
    public static StartChoice reinstall(HomeModel.Input in) {
        return forMod(in, false, true);
    }

    private static StartChoice forMod(HomeModel.Input in, boolean appOnly, boolean reinstall) {
        boolean xx = in.xx == HomeModel.Source.GOOD;
        boolean mh4g = in.mh4g == HomeModel.Source.GOOD;
        // A request to keep installed content must not silently fall back if the release changes after the tap.
        if (keepsXx(in)) xx = appOnly || in.targetXx();
        if (keepsMh4g(in)) mh4g = appOnly || in.latestMod == null || in.targetMh4g();
        return new StartChoice(xx, mh4g, reinstall, false,
                appOnly ? "" : in.latestMod, Version.newer(in.latestApp, in.appVersion) == 1 ? in.latestApp : "");
    }

    /** Shown on Home or in More's confirmation, before agreeing to replace the mod. */
    public List<Text> removals(HomeModel.Input in) {
        List<Text> notes = new ArrayList<>();
        if (keepsXx(in) && !xx) {
            notes.add(new Text(in.xx == HomeModel.Source.GOOD ? "hf_note_xx_missing" : "hf_note_remove_xx"));
        }
        if (keepsMh4g(in) && !mh4g) {
            notes.add(new Text(in.mh4g == HomeModel.Source.GOOD || !in.mh4gOffered ? "hf_note_mh4g_missing" : "hf_note_remove_mh4g"));
        }
        return notes;
    }

    /** More > Build the game's code again: the mod stays as it is. */
    public static StartChoice rebuild(HomeModel.Input in) {
        return new StartChoice(keepsXx(in), keepsMh4g(in), false, true, "", "");
    }

    private static boolean keepsMh4g(HomeModel.Input in) {
        return in.installed != null && in.installed.withMh4g;
    }

    private static boolean keepsXx(HomeModel.Input in) {
        return in.installed != null && in.installed.withXx;
    }

    private static boolean modChanges(HomeModel.Input in) {
        return in.installed == null || (in.latestMod != null && Version.updateTo(in.latestMod, in.installed.modVersion));
    }
}
