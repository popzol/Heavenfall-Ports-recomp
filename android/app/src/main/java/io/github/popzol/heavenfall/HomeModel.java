package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.Collections;
import java.util.EnumMap;
import java.util.EnumSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * The home screen's rules as a pure function of what the app found: one state line, the one big button, what stops
 * that button (with the advice for it), the "More" entries that work now. Nothing here touches the phone.
 *
 * <p>The button, in the order the rules apply: a job running (no button); the setup missing or wrong (SET_UP); the
 * installed mod's code not the one {@code installed.json} recorded, or gone (REINSTALL: the mod is made again, never
 * built as it is); a job left half-done (RESUME, with Play beside it while the installed game can start, and Discard);
 * nothing installed (INSTALL); a newer app or mod, or MH XX copied since the install (UPDATE: one button for the APK,
 * the mod and the library); the library missing, not made for this mod or not the file the last build left (BUILD);
 * otherwise PLAY. Not knowing the latest versions (no network) never takes PLAY away from an installed game whose
 * library is good.
 */
public final class HomeModel {
    public enum Storage { NO_PERMISSION, NO_FOLDER, READY }

    /**
     * The game, its update and optional games. MH4G and MH4U name a game given in place of the other. INCOMPLETE:
     * the right file, cut short (a copy or a download that stopped half way, B563).
     */
    public enum Source { MISSING, ENCRYPTED, WRONG_REGION, WRONG_VERSION, MH4G, MH4U, INCOMPLETE, GOOD }

    /**
     * The code library on the phone: none, not known to be the one the last build left (no record of it, or another
     * file), made by other tools, made for another mod code, or good.
     */
    public enum Library { NONE, UNKNOWN, OTHER_TOOLS, OTHER_MOD, GOOD }

    /** The installed mod's code against {@code installed.json}: the same, changed since, or gone. */
    public enum ModCode { GOOD, CHANGED, MISSING }

    public enum Job { NONE, RUNNING, HALF_DONE }

    /** (A16) APPLY_OPTIONS: the player's Heavenfall options need another version of the installed mod's set. */
    public enum Action {
        NONE, SET_UP, REINSTALL, INSTALL, UPDATE, APPLY_OPTIONS, BUILD, RESUME, PLAY,
        /** (E3) The game in the folder is of another region than the installed mod's: the mod is made again for it. */
        CHANGE_REGION,
        /** B367: the app's own install was refused by the phone: the player's button hands the APK to Android's installer. */
        INSTALL_APP
    }

    /** The groups of the "More" list, in their order: the save, the game and the mod, the app. */
    public enum MoreGroup {
        SAVE("hf_more_group_save"), GAME("hf_more_group_game"), APP("hf_more_group_app");

        private final String labelKey;

        MoreGroup(String labelKey) {
            this.labelKey = labelKey;
        }

        public String labelKey() {
            return labelKey;
        }
    }

    /**
     * The entries of the "More" list, in their order, each in its group. The options are not one of them: Home has its
     * own button for them.
     */
    public enum More {
        /** The save brought from an emulator, a 3DS's backup or a folder (upstream's import; the current one kept first). */
        IMPORT_SAVE(MoreGroup.SAVE, "hf_more_import_save"),
        EXPORT_SAVE(MoreGroup.SAVE, "hf_more_export_save"),
        /** The save the last import replaced, back (shown only while its copy is there: {@link Input#undoImport}). */
        UNDO_IMPORT(MoreGroup.SAVE, "hf_more_undo_import"),
        /** Where the save is kept (a folder a sync app shares). */
        SAVE_FOLDER(MoreGroup.SAVE, "hf_more_save_folder"),
        EVENT_QUESTS(MoreGroup.SAVE, "hf_more_event_quests"),
        GAME_FOLDER(MoreGroup.GAME, "hf_more_game_folder"), MH_XX(MoreGroup.GAME, "hf_more_mh_xx"),
        MH4G(MoreGroup.GAME, "hf_more_mh4g"),
        /** The player's own songs for the Jukebox and the fights. */
        MY_SONGS(MoreGroup.GAME, "hf_more_my_songs"),
        /** Asks for the latest releases again and offers a skipped update again. */
        CHECK_UPDATES(MoreGroup.GAME, "hf_more_check_updates"),
        REINSTALL(MoreGroup.GAME, "hf_more_reinstall"), REBUILD(MoreGroup.GAME, "hf_more_rebuild"),
        LANGUAGE(MoreGroup.APP, "hf_more_language"), CONTROLLERS(MoreGroup.APP, "hf_more_controllers"),
        SHARE_LOG(MoreGroup.APP, "hf_more_share_log"), CREDITS(MoreGroup.APP, "hf_more_credits");

        private final MoreGroup group;
        private final String labelKey;

        More(MoreGroup group, String labelKey) {
            this.group = group;
            this.labelKey = labelKey;
        }

        public MoreGroup group() {
            return group;
        }

        public String labelKey() {
            return labelKey;
        }
    }

    public enum CheckStatus { OK, MISSING, PROBLEM }

    /** What the home screen needs to know; fields not set mean "not known" or "nothing". */
    public static final class Input {
        public Storage storage = Storage.READY;
        public Source game = Source.MISSING;
        public Source update = Source.MISSING;
        public Source xx = Source.MISSING;
        public Source mh4g = Source.MISSING;
        /** The edition has sets with MH4G ({@link Editions.Edition#offersMh4g}); without them the app never names that game's content. */
        public boolean mh4gOffered = true;
        /**
         * The name of the file each of the three was judged by (null when none): a problem names it, so a folder with
         * several copies shows which one is wrong (B563).
         */
        public String gameFile, updateFile, xxFile, mh4gFile;
        /** What installed.json says, or null when nothing is installed. */
        public Installed installed;
        /**
         * (E3) The region of the game in the folder ({@link Regions}); a mod made for another region is made again
         * ({@link Action#CHANGE_REGION}). Also the region whose sets the sizes below are of.
         */
        public String region = Regions.USA;
        public Library library = Library.NONE;
        /** The installed mod's code (meaningful only with {@link #installed}). */
        public ModCode modCode = ModCode.GOOD;
        /** The id found beside a library made by other tools ("" for none): shown, never compared here. */
        public String libraryId = "";
        /** The running app's version. */
        public String appVersion = "";
        /** The latest app / mod versions (release tags), or null when not known (offline, or not asked yet). */
        public String latestApp;
        public String latestMod;
        /** The latest mod release carries the set with MH XX. */
        public boolean releaseHasXxSet;
        /** A required base or shared file missing from a release we could read. */
        public Text missingFile;
        /**
         * What the update check learned about the cost of an update (all "not known" by default): the app release's
         * build file ({@link BuildInfo}), the sizes of the files on offer in bytes (the APK, the set, the set with MH XX,
         * the shared file; -1 not known) and the mod release's mod-code digest when something says it before the
         * download.
         */
        public BuildInfo latestAppBuild;
        public long appBytes = -1;
        public long setBytes = -1;
        public long setXxBytes = -1;
        public long sharedBytes = -1;
        public String latestModCodeSha256;
        /**
         * (A16) The variant of the mod the player's Heavenfall options need ({@link Variants}; "" the default) and the
         * sizes of the variants' sets the latest mod release carries (plain and with MH XX; null: not known).
         */
        public String chosenVariant = "";
        public java.util.Map<String, Long> variantBytes, variantXxBytes;
        /** MH4G deltas also have an entry for the default options (""). */
        public Map<String, Long> mh4gBytes, mh4gXxBytes;

        boolean targetXx() {
            return xx == Source.GOOD && releaseHasXxSet;
        }

        boolean hasMh4gDelta() {
            Map<String, Long> sizes = targetXx() ? mh4gXxBytes : mh4gBytes;
            return sizes != null && sizes.containsKey(chosenVariant == null ? "" : chosenVariant);
        }

        boolean targetMh4g() {
            return mh4g == Source.GOOD && hasMh4gDelta();
        }

        boolean mh4gChanges() {
            return installed != null && latestMod != null && installed.withMh4g != targetMh4g();
        }

        /** A working installation must not be replaced with a fallback set. */
        Text modProblem() {
            if (installed == null || latestMod == null) return null;
            if (Version.newer(installed.modVersion, latestMod) == 1) return new Text("hf_refusal_older");
            if (missingFile != null) return missingFile;
            if (xx == Source.GOOD && !releaseHasXxSet) return new Text("hf_note_xx_missing");
            if (mh4g == Source.GOOD && !hasMh4gDelta()) return new Text("hf_note_mh4g_missing");
            Map<String, Long> variants = targetXx() ? variantXxBytes : variantBytes;
            if (!targetMh4g() && chosenVariant != null && !chosenVariant.isEmpty()
                    && variants != null && !variants.containsKey(chosenVariant)) {
                return new Text("hf_note_variant_missing");
            }
            return null;
        }
        /** The update the player skipped ({@link Skipped}), or null. */
        public Skipped skipped;
        /** The check for the latest versions is still running. */
        public boolean checking;
        /**
         * Free bytes where the downloads, the mod and the build go, the phone's memory in all with its swap in MB,
         * battery percent: -1 unknown.
         */
        public long freeBytes = -1;
        public long memoryInAllMb = -1;
        public int batteryPercent = -1;
        /** The builder's own files a build gives back as room: its work folder and its objects' cache (bytes). */
        public long builderWorkBytes;
        public long objectCacheBytes;
        public boolean charging;
        public Job job = Job.NONE;
        /** The game is open in its own task ({@link GameOpen}): no job may start until it is closed. */
        public boolean gameOpen;
        /** One of the player's songs is being made in this process ({@link SongWork}). */
        public boolean songBusy;
        /**
         * What a build the phone cut leaves for Home ({@link AutoResume}): the builder's own record of its last failure
         * ("compile 8": it stopped compiling with 8 at once), "" for none.
         */
        public String lastBuildFailure = "";
        /** The one-time tip about the phone's cleaner is due (a brand that ends apps swiped from the recent apps). */
        public boolean cleanerTip;
        /** The running job was started by Home itself after the phone cut a build. */
        public boolean autoResumed;
        /** Why Home did not resume a cut build by itself (space, battery, memory): shown above Resume. */
        public List<Block> resumeHeld = Collections.emptyList();
        /** The save the last import replaced is kept and was not given back yet ({@link SaveTransfer#undoCopy}). */
        public boolean undoImport;
        /** B367: the app's own install is left to the player's button ({@link ByHandInstall#pending}). */
        public boolean installByHand;
    }

    /** A reason with what to do about it. */
    public static final class Block {
        public final Text reason;
        public final Text advice;
        /** The file the reason is about, said under it ({@code hf_problem_file}); null when it is about none. */
        public final String file;

        Block(Text reason, Text advice) {
            this(reason, advice, null);
        }

        Block(Text reason, Text advice, String file) {
            this.reason = reason;
            this.advice = advice;
            this.file = file;
        }

        /** The line that names the file, or null. */
        public Text fileLine() {
            return file == null ? null : new Text("hf_problem_file", file);
        }

        @Override
        public String toString() {
            return reason + " / " + advice + (file == null ? "" : " / " + file);
        }
    }

    /** One line of the setup's checklist. */
    public static final class Check {
        public final Text label;
        public final CheckStatus status;
        public final boolean required;
        /** Why it is not OK and what to do; null when it is OK. An optional line's problem stops nothing. */
        public final Block problem;

        Check(Text label, CheckStatus status, boolean required, Block problem) {
            this.label = label;
            this.status = status;
            this.required = required;
            this.problem = problem;
        }
    }

    public static final class Output {
        /** The state line. */
        public Text state;
        public Action action = Action.NONE;
        /** The big button's label (null when there is no button). */
        public Text button;
        /** Apply options also needs the mod update the player skipped. */
        public Text optionsQuestion;
        /** The button takes a tap (false while something blocks it, or when there is no button). */
        public boolean enabled;
        /** What stops the button when it is not enabled, in the order to fix it; each has its advice. */
        public List<Block> blocks = Collections.emptyList();
        /** SET_UP only: what is missing or wrong, in the order of the checklist. */
        public List<Block> problems = Collections.emptyList();
        /** The setup's checklist (always filled: the first-run assistant shows it). */
        public List<Check> checks = Collections.emptyList();
        /** Lines under the state that stop nothing (an MH XX copy that cannot be used). */
        public List<Text> notes = Collections.emptyList();
        /** The version the button's label names (UPDATE), else null. */
        public String targetVersion;
        /** The Play entry beside the big button when it is not the big button (the installed game can start). */
        public boolean canPlay;
        /** RESUME: the Discard entry (what the job left is deleted, after a question; the installed game stays). */
        public boolean canDiscard;
        /** The More entries that take a tap now. */
        public Set<More> more = EnumSet.noneOf(More.class);
        /** The More entries shown (every one but Undo the import without its copy). */
        public Set<More> moreShown = EnumSet.noneOf(More.class);
        /** Why a More entry shown does not take a tap now. */
        public Map<More, Text> moreWhy = new EnumMap<>(More.class);
        /** UPDATE: the update includes building the library (the mod's code changes or the library is not good). */
        public boolean includesBuild;
        /** UPDATE: what it costs, said before it starts ({@link UpdateCost}). */
        public UpdateCost cost;
        /**
         * UPDATE: the update can be skipped (the installed game can start: the library is good) and the record that
         * skips it; null when it cannot.
         */
        public Skipped skipRecord;
    }

    private final Tuning tuning;
    private final BuildNeeds needs;

    /** With the build's own numbers ({@link BuildNeeds}) for the space and memory a build needs. */
    public HomeModel(Tuning tuning, BuildNeeds needs) {
        this.tuning = tuning;
        this.needs = needs == null ? BuildNeeds.NONE : needs;
    }

    public Output compute(Input in) {
        Output out = new Output();
        out.checks = checks(in);
        out.notes = notes(in);
        more(in, out);
        if (in.job == Job.RUNNING) {
            out.state = new Text("hf_state_working");
            return out;
        }
        List<Block> problems = setupProblems(in, out.checks);
        if (!problems.isEmpty()) {
            out.action = Action.SET_UP;
            out.button = new Text("hf_btn_set_up");
            out.enabled = true;
            out.state = problems.get(0).reason;
            out.problems = problems;
            return out;
        }
        Installed installed = in.installed;
        // B367: the phone did not let the app install itself (or this brand never does): Android's own installer is the way
        if (in.installByHand) {
            out.action = Action.INSTALL_APP;
            out.button = new Text("hf_btn_install_app");
            out.state = new Text("hf_state_install_app");
            List<Block> blocks = new ArrayList<>();
            addGameOpen(in, blocks);
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            out.canPlay = installed != null && in.library == Library.GOOD;
            return out;
        }
        if (installed != null && in.modCode != ModCode.GOOD) {
            out.action = Action.REINSTALL;
            out.notes.addAll(StartChoice.reinstall(in).removals(in));
            out.button = new Text("hf_btn_reinstall");
            out.state = new Text(in.modCode == ModCode.MISSING ? "hf_state_mod_missing" : "hf_state_mod_changed");
            out.includesBuild = true;
            List<Block> blocks = new ArrayList<>();
            addNetwork(in, blocks);
            blocks.addAll(heavy(in, true, true));
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            return out;
        }
        if (in.job == Job.HALF_DONE) {
            // only the job knows the steps left: each checks its own space, battery and memory when it starts
            out.action = Action.RESUME;
            out.button = new Text("hf_btn_resume");
            out.state = new Text("hf_state_half_done");
            out.includesBuild = true;
            List<Block> blocks = new ArrayList<>();
            addGameOpen(in, blocks);
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            out.canPlay = installed != null && in.library == Library.GOOD;
            out.canDiscard = true;
            return out;
        }
        if (installed == null) {
            out.action = Action.INSTALL;
            out.button = new Text("hf_btn_install");
            out.state = new Text("hf_state_not_installed");
            out.includesBuild = true;
            List<Block> blocks = new ArrayList<>();
            addNetwork(in, blocks);
            blocks.addAll(heavy(in, true, true));
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            return out;
        }
        // BEGIN heavenfall (E3): the game in the folder is of the other region: Play would start another game's mod
        if (!installed.region.equals(in.region)) {
            out.action = Action.CHANGE_REGION;
            out.notes.addAll(StartChoice.forAction(out.action, in).removals(in));
            out.button = new Text("hf_btn_change_region");
            out.state = new Text(Regions.EUR.equals(in.region) ? "hf_state_region_eur" : "hf_state_region_usa");
            out.includesBuild = true;
            List<Block> blocks = new ArrayList<>();
            addNetwork(in, blocks);
            blocks.addAll(heavy(in, true, true));
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            return out;
        }
        // END heavenfall
        Text problem = in.modProblem();
        if (problem != null) out.notes.add(problem);
        boolean modNewer = problem == null && in.latestMod != null && Version.updateTo(in.latestMod, installed.modVersion);
        boolean appNewer = in.latestApp != null && Version.newer(in.latestApp, in.appVersion) == 1;
        boolean xxCame = problem == null && in.latestMod != null && in.targetXx() && !installed.withXx;
        Boolean mh4g = problem == null && in.mh4gChanges() ? in.targetMh4g() : null;
        boolean contentChanged = xxCame || mh4g != null;
        boolean libraryBad = in.library != Library.GOOD;
        boolean playable = !libraryBad;
        // BEGIN heavenfall: a skipped update is not offered again; one newer than it is. Never with a library that is not
        // good: skipping must not leave nothing to play.
        if (playable && in.skipped != null && (modNewer || appNewer || contentChanged)
                && in.skipped.covers(in.latestApp, in.latestMod, appNewer, modNewer, xxCame, mh4g)) {
            String target = displayVersion(modNewer || contentChanged ? in.latestMod : in.latestApp);
            List<Text> withSkip = new ArrayList<>(out.notes);
            withSkip.add(new Text("hf_note_skipped", target));
            out.notes = withSkip;
            modNewer = false;
            appNewer = false;
            contentChanged = false;
        }
        // END heavenfall
        if (modNewer || appNewer || contentChanged) {
            out.action = Action.UPDATE;
            out.notes.addAll(StartChoice.forAction(out.action, in).removals(in));
            boolean build = modNewer || contentChanged || libraryBad;
            out.includesBuild = build;
            if (modNewer) {
                out.targetVersion = displayVersion(in.latestMod);
                out.state = new Text("hf_state_update_available", out.targetVersion);
            } else if (contentChanged) {
                out.targetVersion = displayVersion(in.latestMod);
                out.state = new Text(xxCame ? "hf_state_xx_found" : mh4g ? "hf_state_mh4g_found" : "hf_state_mh4g_removed");
            } else {
                out.targetVersion = displayVersion(in.latestApp);
                out.state = new Text("hf_state_app_update", out.targetVersion);
            }
            out.button = new Text("hf_btn_update_to", out.targetVersion);
            List<Block> blocks = heavy(in, true, build);
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            out.canPlay = playable;
            // BEGIN heavenfall: what it costs, and the Skip button's record (only when the installed game can start)
            out.cost = UpdateCost.of(in, installed, appNewer, modNewer || contentChanged, libraryBad, tuning);
            if (playable) {
                out.skipRecord = new Skipped(appNewer ? in.latestApp : null, modNewer || contentChanged ? in.latestMod : null, xxCame, mh4g);
            }
            // END heavenfall
            return out;
        }
        // BEGIN heavenfall (A16): the options need another version of the mod: the update's steps with the variant's set
        String wanted = in.chosenVariant == null ? "" : in.chosenVariant;
        if (problem == null && !wanted.equals(installed.variant)) {
            out.action = Action.APPLY_OPTIONS;
            if (Version.updateTo(in.latestMod, installed.modVersion)) {
                out.targetVersion = displayVersion(in.latestMod);
                out.optionsQuestion = new Text("hf_ask_options_update", out.targetVersion);
            }
            out.notes.addAll(StartChoice.forAction(out.action, in).removals(in));
            out.button = new Text("hf_btn_apply_options");
            out.state = new Text("hf_state_apply_options");
            out.includesBuild = true;
            List<Block> blocks = new ArrayList<>();
            addNetwork(in, blocks);
            if (installed.withXx && in.xx != Source.GOOD) {
                blocks.add(requiredCopy("xx", in.xx, in.xxFile, ApplyError.Failure.XX_NEEDED));
            }
            if (installed.withMh4g && in.mh4gOffered && in.mh4g != Source.GOOD) {
                blocks.add(requiredCopy("mh4g", in.mh4g, in.mh4gFile, ApplyError.Failure.MH4G_NEEDED));
            }
            blocks.addAll(heavy(in, true, true));
            out.blocks = blocks;
            out.enabled = blocks.isEmpty();
            out.canPlay = playable;
            out.cost = UpdateCost.ofVariant(in, installed, wanted, libraryBad, tuning);
            return out;
        }
        // END heavenfall
        if (libraryBad) {
            out.action = Action.BUILD;
            out.button = new Text("hf_btn_build");
            out.state = in.library == Library.NONE ? new Text("hf_state_build_needed")
                    : in.library == Library.UNKNOWN ? new Text("hf_state_rebuild_unknown")
                    : in.library == Library.OTHER_TOOLS && !in.libraryId.isEmpty()
                            ? new Text("hf_state_rebuild_other_tools", in.libraryId)
                    : in.library == Library.OTHER_TOOLS ? new Text("hf_state_rebuild_other_tools_noid")
                    : new Text("hf_state_rebuild_other_mod");
            out.includesBuild = true;
            out.blocks = heavy(in, false, true);
            out.enabled = out.blocks.isEmpty();
            return out;
        }
        out.action = Action.PLAY;
        out.button = new Text("hf_btn_play");
        out.enabled = true;
        out.canPlay = true;
        boolean unknown = in.latestMod == null || in.latestApp == null;
        out.state = problem != null ? new Text("hf_state_keep_installed", displayVersion(installed.modVersion))
                : in.checking && unknown ? new Text("hf_state_checking")
                : unknown ? new Text("hf_state_offline") : new Text("hf_state_up_to_date");
        return out;
    }

    private static String displayVersion(String tag) {
        Version v = Version.parse(tag);
        return v == null ? tag : v.toString();
    }

    // ---- the setup ----

    private static Text problemText(String kind, String subject, Source s) {
        Source said = (s == Source.MH4G && !"game".equals(subject)) || (s == Source.MH4U && !"mh4g".equals(subject))
                ? Source.WRONG_VERSION : s;
        return new Text("hf_" + kind + "_" + subject + "_" + said.name().toLowerCase(java.util.Locale.ROOT).replace("wrong_", ""));
    }

    /** The problem of a dump and what to do, naming the file it was judged by ({@code file}, null: none). */
    public static Block sourceBlock(String subject, Source s, String file) {
        return new Block(problemText("problem", subject, s), problemText("advice", subject, s),
                s == Source.MISSING ? null : file);
    }

    private static Block requiredCopy(String subject, Source s, String file, ApplyError.Failure missing) {
        if (s != Source.MISSING) return sourceBlock(subject, s, file);
        return new Block(new Text(missing.reasonKey), new Text(missing.adviceKey));
    }

    private static Check sourceCheck(String subject, Source s, boolean required, String file) {
        Text label = new Text("hf_check_" + subject);
        if (s == Source.GOOD) return new Check(label, CheckStatus.OK, required, null);
        return new Check(label, s == Source.MISSING ? CheckStatus.MISSING : CheckStatus.PROBLEM, required,
                sourceBlock(subject, s, file));
    }

    private List<Check> checks(Input in) {
        List<Check> list = new ArrayList<>();
        Text perm = new Text("hf_check_permission");
        list.add(in.storage == Storage.NO_PERMISSION
                ? new Check(perm, CheckStatus.MISSING, true, new Block(new Text("hf_problem_permission"), new Text("hf_advice_permission")))
                : new Check(perm, CheckStatus.OK, true, null));
        Text folder = new Text("hf_check_folder");
        list.add(in.storage == Storage.READY
                ? new Check(folder, CheckStatus.OK, true, null)
                : new Check(folder, CheckStatus.MISSING, true, in.storage == Storage.NO_FOLDER
                        ? new Block(new Text("hf_problem_folder"), new Text("hf_advice_folder")) : null));
        list.add(sourceCheck("game", in.game, true, in.gameFile));
        // the update's dump is always a setup need: the library's build and the game's start both read it, installed or not
        list.add(sourceCheck("update", in.update, true, in.updateFile));
        list.add(sourceCheck("xx", in.xx, false, in.xxFile));
        if (in.mh4gOffered) list.add(sourceCheck("mh4g", in.mh4g, false, in.mh4gFile));
        return list;
    }

    private static List<Block> setupProblems(Input in, List<Check> checks) {
        List<Block> list = new ArrayList<>();
        for (int i = 0; i < checks.size(); i++) {
            Check c = checks.get(i);
            if (c.required && c.status != CheckStatus.OK && c.problem != null) list.add(c.problem);
            // the permission and the folder come first: what the dumps need cannot be judged before them
            if (i == 1 && !list.isEmpty()) break;
        }
        return list;
    }

    private static List<Text> notes(Input in) {
        List<Text> list = new ArrayList<>();
        if (in.xx != Source.GOOD && in.xx != Source.MISSING) list.add(problemText("problem", "xx", in.xx));
        if (in.mh4g != Source.GOOD && in.mh4g != Source.MISSING) list.add(problemText("problem", "mh4g", in.mh4g));
        if (in.installed == null && in.mh4g == Source.GOOD && in.latestMod != null && !in.hasMh4gDelta()) {
            list.add(new Text("hf_note_mh4g_missing"));
        }
        if (in.installed != null && in.installed.withMh4g && in.mh4g != Source.GOOD) {
            list.add(new Text("hf_note_mh4g_save"));
        } else if (in.modProblem() == null && in.mh4gChanges() && (Version.updateTo(in.latestMod, in.installed.modVersion)
                || (in.targetXx() && !in.installed.withXx))) {
            list.add(new Text("hf_state_mh4g_found"));
        }
        return list;
    }

    // ---- what stops a heavy button ----

    /**
     * A job replaces the mod's files and the library, and the app's own update replaces the app: none starts while the
     * game is open in its own task (the player switched to Home from it). The game being open never blocks Play.
     */
    private static void addGameOpen(Input in, List<Block> blocks) {
        if (in.gameOpen) blocks.add(new Block(new Text("hf_fail_game_open"), new Text("hf_advice_close_game")));
        if (in.songBusy) blocks.add(new Block(new Text("hf_fail_song"), new Text("hf_advice_song")));
    }

    private static void addNetwork(Input in, List<Block> blocks) {
        Text problem = in.modProblem();
        if (problem != null) blocks.add(new Block(problem, new Text("hf_advice_try_later")));
        if (in.latestMod != null) return;
        if (in.checking) blocks.add(new Block(new Text("hf_block_checking"), new Text("hf_advice_wait")));
        else blocks.add(new Block(new Text("hf_block_no_network"), new Text("hf_advice_connect")));
    }

    /**
     * Space, battery and memory for an action that, with {@code downloads}, downloads and applies a mod
     * ({@code tuning.json}'s room) and, with {@code build}, builds the library: the build's own numbers
     * ({@link BuildNeeds}: the free space less the room the builder's own files give back, and the phone's memory in
     * all against the translation's peak) and {@code tuning.json}'s battery.
     */
    private List<Block> heavy(Input in, boolean downloads, boolean build) {
        List<Block> blocks = new ArrayList<>();
        addGameOpen(in, blocks);
        blocks.addAll(stops(in, downloads, build));
        return blocks;
    }

    /**
     * What a build lacks to start (the space, the battery, the memory) for a job that only builds: what Home looks at
     * before it resumes a cut build by itself.
     */
    public List<Block> buildStops(Input in) {
        return stops(in, false, true);
    }

    private List<Block> stops(Input in, boolean downloads, boolean build) {
        List<Block> blocks = new ArrayList<>();
        long need = downloads ? tuning.minFreeDownloadBytes() : 0;
        if (build) need = Math.max(need, needs.freeBytesNeeded(needs.roomBytes(in.builderWorkBytes, in.objectCacheBytes)));
        if (in.freeBytes >= 0 && need > 0 && in.freeBytes < need) {
            blocks.add(new Block(new Text("hf_block_space", megabytes(need), megabytes(in.freeBytes)),
                    new Text("hf_advice_space")));
        }
        if (build) {
            if (in.batteryPercent >= 0 && !in.charging && in.batteryPercent < tuning.minBatteryPercent) {
                blocks.add(new Block(new Text("hf_block_battery", String.valueOf(in.batteryPercent)),
                        new Text("hf_advice_battery")));
            }
            if (needs.neverFits(in.memoryInAllMb)) {
                blocks.add(new Block(new Text("hf_block_memory_never", String.valueOf(in.memoryInAllMb),
                        String.valueOf(needs.translationPeakMb)), new Text("hf_advice_memory_never")));
            }
        }
        return blocks;
    }

    private static String megabytes(long bytes) {
        return String.valueOf((bytes + (1L << 20) - 1) >> 20);
    }

    // ---- More ----

    /**
     * What More offers now, and why an entry does not take a tap: a running job leaves only what neither restarts the
     * app nor reads the dumps; the save's entries that restart the app wait while the game is open; what reads the
     * storage needs its permission; Reinstall and Build again read the dumps, the first one a release too.
     */
    private static void more(Input in, Output out) {
        out.moreShown = EnumSet.allOf(More.class);
        if (!in.undoImport) out.moreShown.remove(More.UNDO_IMPORT);
        if (!in.mh4gOffered) out.moreShown.remove(More.MH4G);
        out.more = EnumSet.noneOf(More.class);
        out.moreWhy = new EnumMap<>(More.class);
        for (More m : out.moreShown) {
            Text why = why(in, m);
            if (why == null) out.more.add(m);
            else out.moreWhy.put(m, why);
        }
    }

    private static Text why(Input in, More m) {
        switch (m) {
            case LANGUAGE:
            case CONTROLLERS:
            case SHARE_LOG:
            case CREDITS:
            case EXPORT_SAVE:   // (a copy of what the game last saved: nothing restarts)
                return null;
            default:
                break;
        }
        if (in.job == Job.RUNNING) return new Text("hf_more_why_job");
        // (what ends the app, or starts a job of an hour, would lose the song being made)
        boolean waits = m != More.MY_SONGS && m != More.GAME_FOLDER && m != More.MH_XX && m != More.MH4G
                && m != More.CHECK_UPDATES;
        if (in.songBusy && waits) return new Text("hf_more_why_song");
        switch (m) {
            case CHECK_UPDATES:
                return null;
            case UNDO_IMPORT:   // (its copy is in the app's own folder)
                return in.gameOpen ? new Text("hf_more_why_game_open") : null;
            case IMPORT_SAVE:
            case SAVE_FOLDER:
            case EVENT_QUESTS:   // (each restarts the app to apply what it brought: the open game would lose what was not saved)
                if (in.gameOpen) return new Text("hf_more_why_game_open");
                return in.storage == Storage.NO_PERMISSION ? new Text("hf_more_why_storage") : null;
            case MY_SONGS:   // (the game has read its files' list: a song's file must not change under it)
                if (in.gameOpen) return new Text("hf_more_why_game_open");
                return in.installed == null ? new Text("hf_more_why_not_installed") : null;
            case GAME_FOLDER:
            case MH_XX:
            case MH4G:
                return in.storage == Storage.NO_PERMISSION ? new Text("hf_more_why_storage") : null;
            default:   // (Reinstall, Build again: both start a job that reads the two dumps, never offered without them)
                if (in.installed == null) return new Text("hf_more_why_not_installed");
                if (in.storage == Storage.NO_PERMISSION) return new Text("hf_more_why_storage");
                if (in.storage != Storage.READY) return new Text("hf_more_why_folder");
                if (in.game != Source.GOOD || in.update != Source.GOOD) return new Text("hf_more_why_dumps");
                if (in.modCode != ModCode.GOOD) return new Text("hf_more_why_home");
                if (m == More.REINSTALL && in.latestMod == null) return new Text("hf_more_why_offline");
                if (m == More.REINSTALL) return in.modProblem();
                // (E3: the mod is of the other region's game; Home's Change region makes it again)
                if (m == More.REBUILD && !in.installed.region.equals(in.region)) return new Text("hf_more_why_home");
                return null;
        }
    }
}
