package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;

import org.json.JSONObject;

/**
 * Heavenfall's own options on the phone, as {@code heavenfall_options.json} (the app's private storage, in its files
 * folder) holds them: the settings panel's Heavenfall page writes it (app_native/heavenfall_options.h, the same file and
 * keys), and Home, the flag files ({@link HeavenfallFlags}) and the update job read it. A missing, cut or foreign file
 * reads as the defaults; a key of the wrong type keeps its default.
 *
 * <p>Single Screen Mode and the HUD size need another version of the mod ({@link Variants}); the other three are read
 * by the game at its start through two small files in its extra data.
 */
public final class HeavenfallOptions {
    public static final String FILE = "heavenfall_options.json";
    public static final int FORMAT = 1;

    /** The keys of the file (the native header has the same). */
    public static final String SINGLE_SCREEN = "single_screen", HUD_SIZE = "hud_size", LAYERED_GEAR = "layered_gear",
            JUKEBOX = "jukebox", CHEATS = "cheats";

    public final boolean singleScreen;
    /** 100, 90, 80, 70 or 60; kept while Single Screen is off (it then has no effect). */
    public final int hudSize;
    public final boolean layeredGear;
    public final boolean jukebox;
    public final boolean cheats;

    public HeavenfallOptions(boolean singleScreen, int hudSize, boolean layeredGear, boolean jukebox, boolean cheats) {
        this.singleScreen = singleScreen;
        this.hudSize = Variants.isHudSize(hudSize) ? hudSize : Variants.HUD_DEFAULT;
        this.layeredGear = layeredGear;
        this.jukebox = jukebox;
        this.cheats = cheats;
    }

    /** Single Screen on, HUD 100, Layered Gear on, Jukebox on, Cheats off. */
    public static HeavenfallOptions defaults() {
        return new HeavenfallOptions(true, Variants.HUD_DEFAULT, true, true, false);
    }

    /** The variant of the mod these options need ({@link Variants#of}). */
    public String variant() {
        return Variants.of(this);
    }

    public String toJson() {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, SINGLE_SCREEN, singleScreen);
        Json.put(o, HUD_SIZE, hudSize);
        Json.put(o, LAYERED_GEAR, layeredGear);
        Json.put(o, JUKEBOX, jukebox);
        Json.put(o, CHEATS, cheats);
        return o.toString();
    }

    /** The options in {@code json}; the defaults for a text that is none, and for each key it lacks or has wrong. */
    public static HeavenfallOptions parse(String json) {
        HeavenfallOptions d = defaults();
        JSONObject o = Json.object(json);
        if (o == null) return d;
        Boolean single = Json.bool(o, SINGLE_SCREEN), layered = Json.bool(o, LAYERED_GEAR), jukebox = Json.bool(o, JUKEBOX),
                cheats = Json.bool(o, CHEATS);
        Long hud = Json.integer(o, HUD_SIZE);
        return new HeavenfallOptions(single != null ? single : d.singleScreen,
                hud != null && hud >= 0 && hud <= 1000 ? hud.intValue() : d.hudSize,
                layered != null ? layered : d.layeredGear, jukebox != null ? jukebox : d.jukebox,
                cheats != null ? cheats : d.cheats);
    }

    /** The file's options, the defaults when it is not there. */
    public static HeavenfallOptions read(File file) {
        return parse(Records.read(file));
    }

    /** Writes the file whole or not at all. */
    public static void write(File file, HeavenfallOptions options) throws IOException {
        Records.write(file, options.toJson());
    }

    @Override
    public boolean equals(Object other) {
        if (!(other instanceof HeavenfallOptions)) return false;
        HeavenfallOptions o = (HeavenfallOptions) other;
        return singleScreen == o.singleScreen && hudSize == o.hudSize && layeredGear == o.layeredGear
                && jukebox == o.jukebox && cheats == o.cheats;
    }

    @Override
    public int hashCode() {
        return (singleScreen ? 1 : 0) | (layeredGear ? 2 : 0) | (jukebox ? 4 : 0) | (cheats ? 8 : 0) | hudSize << 4;
    }
}
