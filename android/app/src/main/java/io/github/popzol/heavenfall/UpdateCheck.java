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
        in.missingFile = null;
        in.variantBytes = in.variantXxBytes = in.mh4gBytes = in.mh4gXxBytes = null;   // (A16: not known until the mod's release is)
        if (latest.mod.ok()) {
            in.variantBytes = deltas(latest, in.region, false, false);
            in.variantXxBytes = deltas(latest, in.region, true, false);
            in.mh4gBytes = deltas(latest, in.region, false, true);
            in.mh4gXxBytes = deltas(latest, in.region, true, true);
            Editions.Edition edition = latest.edition;
            in.setBytes = sizeOf(latest.mod.release, edition.setName(in.region, false));
            in.setXxBytes = sizeOf(latest.mod.release, edition.setName(in.region, true));
            in.sharedBytes = sizeOf(latest.mod.release, edition.sharedFile);
            if (!in.targetXx() && in.setBytes < 0) in.missingFile = new Text("hf_refusal_no_set");
            else if (edition.sharedFile != null && in.sharedBytes < 0) in.missingFile = new Text("hf_refusal_no_shared");
        }
        // END heavenfall
    }

    private static java.util.Map<String, Long> deltas(Latest latest, String region, boolean xx, boolean mh4g) {
        java.util.Map<String, Long> sizes = new java.util.HashMap<>();
        java.util.List<String> variants = new java.util.ArrayList<>(Variants.others());
        if (mh4g) variants.add(Variants.DEFAULT);
        for (String v : variants) {
            long size = sizeOf(latest.mod.release, latest.edition.setName(region, xx, mh4g, v));
            if (size > 0) sizes.put(v, size);
        }
        return sizes;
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
        in.installed = installed;
        in.region = request.region;   // (E3)
        in.library = library;
        in.forceMod = request.forceMod;
        in.forceBuild = request.forceBuild;
        in.basePermille = request.basePermille;
        if (request.forceBuild) return in;   // Build again has no release lookup.
        ReleaseRules.Asset apk = latest.apk(editions.app());
        if (apk != null && !"".equals(request.appTarget)) {
            in.latestApp = latest.app.release.tag;
            in.appAsset = apk;
        }
        in.releaseChanged = changed(request.appTarget, in.latestApp);
        if ("".equals(request.modTarget)) {
            if (installed == null) {
                in.releaseChanged = true;
                return in;
            }
            in.variant = installed.variant;
            in.xx = installed.withXx;
            in.mh4g = installed.withMh4g;
            return in;
        }
        in.variant = request.variant;
        if (latest.mod.ok()) {
            ReleaseRules.Release release = latest.mod.release;
            Editions.Edition edition = latest.edition;
            in.latestMod = release.tag;
            in.releaseChanged |= changed(request.modTarget, in.latestMod);
            // Only a first install may fall back to a plain set. Keep the requested flags so a missing file
            // on the second lookup stops the plan before any download.
            in.xx = request.xx && (installed != null || latest.modHasXxSet(request.region));
            String setName = edition.setName(request.region, in.xx);
            in.setAsset = setName == null ? null : release.asset(setName);
            // BEGIN heavenfall (A16): the variant of the player's options, when the release carries its set
            // The MH4G delta already includes the variant. Never stack it on the ordinary variant.
            if (request.mh4g) {
                String name = edition.setName(request.region, in.xx, true, request.variant);
                in.variantAsset = name == null ? null : release.asset(name);
                in.mh4g = installed != null || in.variantAsset != null;
            }
            if (!in.mh4g && !request.variant.isEmpty()) {
                String name = edition.setName(request.region, in.xx, request.variant);
                in.variantAsset = name == null ? null : release.asset(name);
            }
            // END heavenfall
            in.setNamesShared = edition.sharedFile != null;
            in.sharedAsset = edition.sharedFile == null ? null : release.asset(edition.sharedFile);
        } else {
            if (request.modTarget != null) in.forceMod = true;  // the accepted mod still needs its release
            // Until the release answers, compare the saved choices to what is installed.
            in.xx = request.xx;
            in.mh4g = request.mh4g;
            // An update of the app alone goes on: a game the mod does not use yet waits for the mod's release.
            if (installed != null && in.latestApp != null && Version.newer(in.latestApp, in.appVersion) == 1) {
                in.xx &= installed.withXx;
                in.mh4g &= installed.withMh4g;
            }
        }
        return in;
    }

    private static boolean changed(String target, String latest) {
        return target != null && !target.isEmpty() && !target.equals(latest);
    }

    /** {@code installed.json} at {@code file}, or null when it is missing or cannot be read. */
    public static Installed readInstalled(File file) {
        return Installed.tryParse(readText(file));
    }

    static String readText(File file) {
        return Records.read(file);
    }
}
