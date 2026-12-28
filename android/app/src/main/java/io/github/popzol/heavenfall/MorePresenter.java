package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * The More list: the model's entries in their groups (Your save, Game and mod, App), each with whether it takes a tap
 * (only those the home model enables), why not when it does not, and what a tap does. Reinstall, Build again and Undo
 * the import ask first.
 */
public final class MorePresenter {
    public enum Command {
        NONE, IMPORT_SAVE, EXPORT_SAVE, CONFIRM_UNDO_IMPORT, SAVE_FOLDER, EVENT_QUESTS, CHOOSE_FOLDER, OPEN_XX, OPEN_MH4G, OPEN_SONGS,
        /** Forgets a skipped update and asks for the latest releases again. */
        CHECK_UPDATES,
        CONFIRM_REINSTALL, CONFIRM_REBUILD, CHOOSE_LANGUAGE, OPEN_CONTROLLERS, SHARE_LOG, OPEN_CREDITS
    }

    public static final class Row {
        public final HomeModel.More entry;
        public final Text label;
        public final boolean enabled;
        /** A short line under a row that cannot be used now, saying why; null for the others. */
        public final Text unavailable;
        private final Command command;

        Row(HomeModel.More entry, boolean enabled, Text why, Command command) {
            this.entry = entry;
            this.label = new Text(entry.labelKey());
            this.enabled = enabled;
            this.unavailable = enabled ? null : why != null ? why : new Text("hf_more_why_job");
            this.command = command;
        }

        /** What a tap does: nothing for a row that is not enabled. */
        public Command press() {
            return enabled ? command : Command.NONE;
        }
    }

    /** A group of the list: its title and its rows, in their order. */
    public static final class Group {
        public final HomeModel.MoreGroup group;
        public final Text title;
        public final List<Row> rows;

        Group(HomeModel.MoreGroup group, List<Row> rows) {
            this.group = group;
            this.title = new Text(group.labelKey());
            this.rows = Collections.unmodifiableList(rows);
        }
    }

    /** An optional game: what it adds, where to copy it, and how it stands. */
    public static final class GamePage {
        public final Text what;
        public final Text where;
        /** The state of the dump now. */
        public final Text state;
        /** What to do about it; null when there is nothing to do. */
        public final Text advice;

        GamePage(boolean mh4g, Text state, Text advice) {
            what = new Text(mh4g ? "hf_mh4g_what" : "hf_xx_what");
            where = new Text(mh4g ? "hf_mh4g_where" : "hf_xx_where");
            this.state = state;
            this.advice = advice;
        }
    }

    private MorePresenter() {
    }

    /** The groups, each with the entries the model shows, in the model's order. */
    public static List<Group> groups(HomeModel.Output out) {
        List<Group> groups = new ArrayList<>();
        for (HomeModel.MoreGroup g : HomeModel.MoreGroup.values()) {
            List<Row> rows = new ArrayList<>();
            for (HomeModel.More m : HomeModel.More.values()) {
                if (m.group() != g || !out.moreShown.contains(m)) continue;
                rows.add(new Row(m, out.more.contains(m), out.moreWhy.get(m), commandOf(m)));
            }
            if (!rows.isEmpty()) groups.add(new Group(g, rows));
        }
        return Collections.unmodifiableList(groups);
    }

    /** Every row of every group, in their order. */
    public static List<Row> rows(HomeModel.Output out) {
        List<Row> rows = new ArrayList<>();
        for (Group g : groups(out)) rows.addAll(g.rows);
        return Collections.unmodifiableList(rows);
    }

    /** The entry a request the options left for Home opens ({@link HomeRequest}), or null. */
    public static HomeModel.More entryFor(HomeRequest.Kind kind) {
        if (kind == null) return null;
        return kind == HomeRequest.Kind.REBUILD ? HomeModel.More.REBUILD : HomeModel.More.GAME_FOLDER;
    }

    private static Command commandOf(HomeModel.More m) {
        switch (m) {
            case IMPORT_SAVE: return Command.IMPORT_SAVE;
            case EXPORT_SAVE: return Command.EXPORT_SAVE;
            case UNDO_IMPORT: return Command.CONFIRM_UNDO_IMPORT;
            case SAVE_FOLDER: return Command.SAVE_FOLDER;
            case EVENT_QUESTS: return Command.EVENT_QUESTS;
            case GAME_FOLDER: return Command.CHOOSE_FOLDER;
            case MH_XX: return Command.OPEN_XX;
            case MH4G: return Command.OPEN_MH4G;
            case MY_SONGS: return Command.OPEN_SONGS;
            case CHECK_UPDATES: return Command.CHECK_UPDATES;
            case REINSTALL: return Command.CONFIRM_REINSTALL;
            case REBUILD: return Command.CONFIRM_REBUILD;
            case LANGUAGE: return Command.CHOOSE_LANGUAGE;
            case CONTROLLERS: return Command.OPEN_CONTROLLERS;
            case SHARE_LOG: return Command.SHARE_LOG;
            case CREDITS: return Command.OPEN_CREDITS;
            default: return Command.NONE;
        }
    }

    /** The question Reinstall, Build again and Undo the import ask before they start. */
    public static Text confirmTitle(Command c) {
        return new Text(c == Command.CONFIRM_REINSTALL ? "hf_confirm_reinstall_title"
                : c == Command.CONFIRM_UNDO_IMPORT ? "hf_confirm_undo_import_title" : "hf_confirm_rebuild_title");
    }

    public static Text confirmText(Command c) {
        return new Text(c == Command.CONFIRM_REINSTALL ? "hf_confirm_reinstall_text"
                : c == Command.CONFIRM_UNDO_IMPORT ? "hf_confirm_undo_import_text" : "hf_confirm_rebuild_text");
    }

    public static GamePage gamePage(HomeModel.Input in, HomeModel.More game) {
        boolean mh4g = game == HomeModel.More.MH4G;
        HomeModel.Source source = mh4g ? in.mh4g : in.xx;
        boolean used = in.installed != null && (mh4g ? in.installed.withMh4g : in.installed.withXx);
        if (source != HomeModel.Source.GOOD) {
            HomeModel.Block problem = HomeModel.sourceBlock(mh4g ? "mh4g" : "xx", source, null);
            Text advice = mh4g && used && source == HomeModel.Source.MISSING ? new Text("hf_note_mh4g_save") : problem.advice;
            return new GamePage(mh4g, problem.reason, advice);
        }
        Text state = new Text(mh4g ? (used ? "hf_mh4g_state_in_use" : "hf_mh4g_state_found")
                : (used ? "hf_xx_state_in_use" : "hf_xx_state_found"));
        Text advice = used ? null : new Text(mh4g ? "hf_mh4g_advice_update" : "hf_xx_advice_update");
        if (mh4g && in.latestMod != null && !in.hasMh4gDelta()) advice = new Text("hf_note_mh4g_missing");
        return new GamePage(mh4g, state, advice);
    }
}
