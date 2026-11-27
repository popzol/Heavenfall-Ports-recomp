package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;

import org.json.JSONObject;

/**
 * The update the player skipped, as {@code skipped.json} (the app's private storage) records it: the app release and the
 * mod release as they were offered together, and whether MH XX's arrival was part of it. Written like the other records
 * ({@link Records}: a temporary file, synced, renamed). The whole update is skipped together: it is offered again when any
 * part of it has a newer release than the one recorded (or a part the record does not hold appears), and More > Check for
 * updates deletes the record ({@link #clear}). Never a reason to lose Play: the home model ignores the record while the
 * library is not good.
 */
public final class Skipped {
    public static final String FILE = "skipped.json";
    public static final int FORMAT = 1;

    /** The app release's tag that was offered (null: the app was not part of the update). */
    public final String app;
    /** The mod release's tag that was offered (null: the mod was not part of it). */
    public final String mod;
    /** MH XX's arrival was part of it (with {@link #mod}: the release it came with). */
    public final boolean xx;

    public Skipped(String app, String mod, boolean xx) {
        this.app = Version.isValid(app) ? app : null;
        this.mod = Version.isValid(mod) ? mod : null;
        this.xx = xx && this.mod != null;
    }

    /** Nothing offered is recorded: such a record skips nothing. */
    public boolean isEmpty() {
        return app == null && mod == null && !xx;
    }

    /**
     * Whether this record covers the update now on offer: {@code offeredApp} / {@code offeredMod} / {@code offeredXx}
     * say which parts it has and {@code latestApp} / {@code latestMod} are the latest releases. Every offered part must be
     * in the record at a release not older than the latest; one part newer, or one the record lacks, is a new update.
     */
    public boolean covers(String latestApp, String latestMod, boolean offeredApp, boolean offeredMod, boolean offeredXx) {
        if (isEmpty() || !(offeredApp || offeredMod || offeredXx)) return false;
        if (offeredApp && (app == null || Version.newer(latestApp, app) != 0)) return false;
        if (offeredMod && (mod == null || Version.newer(latestMod, mod) != 0)) return false;
        if (offeredXx && (!xx || mod == null || Version.newer(latestMod, mod) != 0)) return false;
        return true;
    }

    public String toJson() {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        if (app != null) Json.put(o, "app", app);
        if (mod != null) Json.put(o, "mod", mod);
        if (xx) Json.put(o, "xx", true);
        return o.toString();
    }

    /** The record in {@code json}, or null when it is not one (it then skips nothing). */
    public static Skipped tryParse(String json) {
        JSONObject o = json == null ? null : Json.object(json);
        if (o == null) return null;
        Long format = Json.integer(o, "format");
        if (format == null || format != FORMAT) return null;
        Boolean xx = Json.bool(o, "xx");
        Skipped s = new Skipped(Json.string(o, "app"), Json.string(o, "mod"), xx != null && xx);
        return s.isEmpty() ? null : s;
    }

    public static Skipped read(File file) {
        return tryParse(Records.read(file));
    }

    /** Writes the record whole or not at all. */
    public static void write(File file, Skipped record) throws IOException {
        Records.write(file, record.toJson());
    }

    /** Deletes the record (a missing one is fine); false when it is still there. */
    public static boolean clear(File file) {
        return Records.delete(file);
    }
}
