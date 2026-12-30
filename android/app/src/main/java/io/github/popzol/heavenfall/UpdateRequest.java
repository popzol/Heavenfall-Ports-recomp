package io.github.popzol.heavenfall;

import java.io.File;

import org.json.JSONObject;

/**
 * What the player asked for with "Update to X", Install, Resume, Reinstall or Build: the edition, where things are,
 * whether MH XX goes in, and whether the mod or the library is made again even when they are current. The job asks
 * GitHub for the latest releases itself and makes the plan from them, so a job started again after the app replaced
 * itself (the request is kept in {@link JobPaths#jobFile}) chooses its steps from what is found then.
 *
 * <p>The saved request holds no path of the launcher's: a job read back gets the places from the app's code, and
 * only the dumps' paths from the file, each taken only when it is a file right in the game folder ({@link JobPaths}).
 */
public final class UpdateRequest {
    /** 2: only the dumps' paths are kept (1 kept every path: read as no saved job). */
    public static final int FORMAT = 2;

    public final String editionId;
    public final JobPaths paths;
    /** The running app's version. */
    public final String appVersion;
    /** The player copied MH XX and wants the set with it (used when the release carries that set). */
    public final boolean xx, mh4g;
    /** More > Reinstall and More > Rebuild. */
    public final boolean forceMod;
    public final boolean forceBuild;
    /** The releases accepted on screen. Empty keeps that component, null reads an older job without a target. */
    public final String modTarget, appTarget;
    /** Where the bar starts (0..999): after the app replaced itself, where it stood. */
    public final int basePermille;
    /**
     * BEGIN heavenfall (A16): the variant of the set the player's options need ({@link Variants}; "" the default). The job
     * can use the default on a first install when the release lacks it.
     */
    public final String variant;
    // END heavenfall
    /**
     * (E3) The region of the player's game ({@link Regions}), as the folder scan found it: the job asks the release for
     * this region's sets. A job saved before the European game was supported has none: it is the American one.
     */
    public final String region;

    public UpdateRequest(String editionId, JobPaths paths, String appVersion, boolean xx, boolean forceMod,
                         boolean forceBuild, int basePermille) {
        this(editionId, paths, appVersion, xx, forceMod, forceBuild, basePermille, "");
    }

    public UpdateRequest(String editionId, JobPaths paths, String appVersion, boolean xx, boolean forceMod,
                         boolean forceBuild, int basePermille, String variant) {
        this(editionId, paths, appVersion, xx, forceMod, forceBuild, basePermille, variant, Regions.USA);
    }

    public UpdateRequest(String editionId, JobPaths paths, String appVersion, boolean xx, boolean forceMod,
                         boolean forceBuild, int basePermille, String variant, String region) {
        this(editionId, paths, appVersion, xx, false, forceMod, forceBuild, basePermille, variant, region);
    }

    public UpdateRequest(String editionId, JobPaths paths, String appVersion, boolean xx, boolean mh4g, boolean forceMod,
                         boolean forceBuild, int basePermille, String variant, String region) {
        this(editionId, paths, appVersion, xx, mh4g, forceMod, forceBuild, basePermille, variant, region, null, null);
    }

    public UpdateRequest(String editionId, JobPaths paths, String appVersion, StartChoice choice, String variant, String region) {
        this(editionId, paths, appVersion, choice.xx, choice.mh4g, choice.forceMod, choice.forceBuild, 0,
                variant, region, choice.modTarget, choice.appTarget);
    }

    private UpdateRequest(String editionId, JobPaths paths, String appVersion, boolean xx, boolean mh4g, boolean forceMod,
                          boolean forceBuild, int basePermille, String variant, String region, String modTarget, String appTarget) {
        this.modTarget = modTarget;
        this.appTarget = appTarget;
        this.mh4g = mh4g;
        if (!Regions.isKnown(region)) throw new IllegalArgumentException("update request: region " + region);
        this.region = region;
        this.variant = variant == null ? "" : variant;
        if (editionId == null || editionId.isEmpty()) throw new IllegalArgumentException("update request: no edition");
        if (paths == null) throw new IllegalArgumentException("update request: no paths");
        if (!Version.isValid(appVersion)) throw new IllegalArgumentException("update request: the app version is not a version");
        if (basePermille < 0 || basePermille > 999) throw new IllegalArgumentException("update request: base out of range");
        this.editionId = editionId;
        this.paths = paths;
        this.appVersion = appVersion;
        this.xx = xx;
        this.forceMod = forceMod;
        this.forceBuild = forceBuild;
        this.basePermille = basePermille;
    }

    /**
     * The same request going on after an interruption, in the app that is running now ({@code runningApp}): from
     * {@code note} when there is one (the bar's place and the MH XX choice of the interrupted job), else from the start.
     * A code-only rebuild stays a code-only rebuild, even if an update is available on resume.
     */
    public UpdateRequest resumed(Resume note, String runningApp) {
        return new UpdateRequest(editionId, paths, runningApp, note != null ? note.withXx : xx,
                note != null ? note.withMh4g : mh4g, forceMod, forceBuild,
                note != null ? note.basePermille : 0, variant, region, modTarget, note != null ? "" : appTarget);
    }

    /** After the swap and installed.json, a cut build or an APK restart must not repeat the repair. */
    UpdateRequest afterApply() {
        return new UpdateRequest(editionId, paths, appVersion, xx, mh4g, false, forceBuild, basePermille,
                variant, region, "", appTarget);
    }

    /** Saves the request in {@link JobPaths#jobFile}: a job that was interrupted can be started again from it. */
    public void save() throws UpdateException {
        UpdateRunner.writeText(paths.jobFile, toJson());
    }

    public String toJson() {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, "edition", editionId);
        Json.put(o, "app_version", appVersion);
        Json.put(o, "xx", xx);
        Json.put(o, "mh4g", mh4g);
        Json.put(o, "force_mod", forceMod);
        Json.put(o, "force_build", forceBuild);
        if (modTarget != null) Json.put(o, "mod_target", modTarget);
        if (appTarget != null) Json.put(o, "app_target", appTarget);
        Json.put(o, "base_permille", basePermille);
        if (!variant.isEmpty()) Json.put(o, "variant", variant);   // heavenfall (A16)
        if (!Regions.USA.equals(region)) Json.put(o, "region", region);   // heavenfall (E3): absent = the American game's job
        Json.put(o, "dumps", paths.dumpsJson());
        return o.toString();
    }

    /**
     * The request in {@code json} with the launcher's {@code places} and the dumps it names in {@code gameFolder}, or
     * null when it is missing, not one this app understands, or a dump is not a file right in the game folder.
     */
    public static UpdateRequest tryParse(String json, JobPaths.Places places, File gameFolder) {
        JSONObject o = Json.object(json);
        if (o == null) return null;
        Long format = Json.integer(o, "format");
        Long base = Json.integer(o, "base_permille");
        Boolean xx = Json.bool(o, "xx");
        Boolean mh4g = o.has("mh4g") ? Json.bool(o, "mh4g") : Boolean.FALSE;
        if (mh4g == null) return null;
        Boolean forceMod = Json.bool(o, "force_mod");
        Boolean forceBuild = Json.bool(o, "force_build");
        if (format == null || format != FORMAT || base == null || xx == null || forceMod == null || forceBuild == null) {
            return null;
        }
        JobPaths paths = JobPaths.fromJson(Json.child(o, "dumps"), places, gameFolder);
        if (paths == null) return null;
        String region = o.has("region") ? Json.string(o, "region") : Regions.USA;
        try {
            return new UpdateRequest(Json.string(o, "edition"), paths, Json.string(o, "app_version"), xx, mh4g, forceMod,
                    forceBuild, base.intValue(), Json.string(o, "variant"), region,
                    Json.string(o, "mod_target"), Json.string(o, "app_target"));
        } catch (IllegalArgumentException e) {
            return null;
        }
    }

    /** {@link #tryParse} of the saved request in {@code places.jobFile}. */
    public static UpdateRequest read(JobPaths.Places places, File gameFolder) {
        return tryParse(Records.read(places.jobFile), places, gameFolder);
    }
}
