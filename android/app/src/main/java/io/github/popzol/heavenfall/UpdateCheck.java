package io.github.popzol.heavenfall;

import java.io.File;

/**
 * Asks for the app's latest release and the edition's, and turns the answers into what the home screen
 * ({@link HomeModel.Input}) and the update plan ({@link UpdatePlan.Input}) need. A release that cannot be had or
 * does not pass the rules is simply "not known" here (with the reason kept); a job that needs it says why.
 */
public final class UpdateCheck {
    /** The region the app played before the European game: what a caller that does not say is of. */
    public static final String REGION = Regions.USA;

    private UpdateCheck() {
    }

    /** The two releases as found. */
    public static final class Latest {
        public final Editions.Edition edition;
        public final ReleaseClient.Answer app;   // the APK's release
        public final ReleaseClient.Answer mod;   // the edition's release
        /** The app release's build file ({@link BuildInfo}); null when it has none or it was not right. */
        public final BuildInfo appBuild;

        Latest(Editions.Edition edition, ReleaseClient.Answer app, ReleaseClient.Answer mod, BuildInfo appBuild) {
            this.edition = edition;
            this.app = app;
            this.mod = mod;
            this.appBuild = appBuild;
        }

        /** The APK of the app's latest release, or null. */
        public ReleaseRules.Asset apk(Editions.App appInfo) {
            return app.ok() ? app.release.asset(appInfo.apk) : null;
        }

        /** Whether the mod's release carries the set with MH XX (of the American game's region). */
        public boolean modHasXxSet() {
            return modHasXxSet(REGION);
        }

        /** (E3) The same for the set of {@code region}'s game. */
        public boolean modHasXxSet(String region) {
            return mod.ok() && edition.setName(region, true) != null && mod.release.has(edition.setName(region, true));
        }
    }

    /** Asks for both releases (never throws: a failed one is in its answer). */
    public static Latest fetch(ReleaseClient client, Editions editions, Editions.Edition edition) {
        ReleaseClient.Answer app = client.latestApp(editions.app());
        return new Latest(edition, app, client.latestEdition(edition), client.buildInfo(app));
    }

    /**
     * Fills {@code latestApp}, {@code latestMod} and {@code releaseHasXxSet} of the home screen's input. A release
     * that was not had leaves its field null (not known): the home screen never loses Play for that.
     */
    public static void fill(Latest latest, Editions editions, HomeModel.Input in) {
        in.latestApp = latest.apk(editions.app()) != null ? latest.app.release.tag : null;
        in.latestMod = latest.mod.ok() ? latest.mod.release.tag : null;
        in.releaseHasXxSet = latest.modHasXxSet(in.region);   // (E3) the sets of the region of the player's game
        // BEGIN heavenfall: what the update costs, known before it is downloaded (UpdateCost)
        ReleaseRules.Asset apk = latest.apk(editions.app());
        in.latestAppBuild = apk != null ? latest.appBuild : null;
        in.appBytes = apk != null ? apk.size : -1;
        in.setBytes = in.setXxBytes = in.sharedBytes = -1;
        in.variantBytes = in.variantXxBytes = null;   // (A16: not known until the mod's release is)
        if (latest.mod.ok()) {
            in.variantBytes = new java.util.HashMap<>();
            in.variantXxBytes = new java.util.HashMap<>();
            for (String v : Variants.others()) {
                long plain = sizeOf(latest.mod.release, latest.edition.setName(in.region, false, v));
                long xx = sizeOf(latest.mod.release, latest.edition.setName(in.region, true, v));
                if (plain > 0) in.variantBytes.put(v, plain);
                if (xx > 0) in.variantXxBytes.put(v, xx);
            }
            Editions.Edition edition = latest.edition;
            in.setBytes = sizeOf(latest.mod.release, edition.setName(in.region, false));
            in.setXxBytes = sizeOf(latest.mod.release, edition.setName(in.region, true));
            in.sharedBytes = sizeOf(latest.mod.release, edition.sharedFile);
        }
        // END heavenfall
    }

    private static long sizeOf(ReleaseRules.Release release, String name) {
        ReleaseRules.Asset asset = name == null ? null : release.asset(name);
        return asset == null ? -1 : asset.size;
    }

    /**
     * The plan's input from what is found, what is installed and what the player asked for. {@code xx} is whether
     * the player wants the set with MH XX; it is used only when the release carries that set.
     */
    public static UpdatePlan.Input planInput(Latest latest, Editions editions, UpdateRequest request,
                                             Installed installed, HomeModel.Library library) {
        UpdatePlan.Input in = new UpdatePlan.Input();
        in.appVersion = request.appVersion;
        ReleaseRules.Asset apk = latest.apk(editions.app());
        if (apk != null) {
            in.latestApp = latest.app.release.tag;
            in.appAsset = apk;
        }
        in.installed = installed;
        in.region = request.region;   // (E3)
        in.library = library;
        in.forceMod = request.forceMod;
        in.forceBuild = request.forceBuild;
        in.basePermille = request.basePermille;
        if (latest.mod.ok()) {
            ReleaseRules.Release release = latest.mod.release;
            Editions.Edition edition = latest.edition;
            in.latestMod = release.tag;
            in.xx = request.xx && latest.modHasXxSet(request.region);
            String setName = edition.setName(request.region, in.xx);
            in.setAsset = setName == null ? null : release.asset(setName);
            // BEGIN heavenfall (A16): the variant of the player's options, when the release carries its set
            in.variant = request.variant;
            String variantName = request.variant.isEmpty() ? null : edition.setName(request.region, in.xx, request.variant);
            in.variantAsset = variantName == null ? null : release.asset(variantName);
            // END heavenfall
            in.setNamesShared = edition.sharedFile != null;
            in.sharedAsset = edition.sharedFile == null ? null : release.asset(edition.sharedFile);
        } else {
            // the mod's release is not known: nothing about the mod is asked for beyond what is installed
            in.xx = installed != null ? installed.withXx : request.xx;
        }
        return in;
    }

    /** {@code installed.json} at {@code file}, or null when it is missing or cannot be read. */
    public static Installed readInstalled(File file) {
        return Installed.tryParse(readText(file));
    }

    static String readText(File file) {
        return Records.read(file);
    }
}
