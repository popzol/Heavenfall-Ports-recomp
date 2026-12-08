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
 * <p>Single Screen Mode and the HUD size need another version of the mod ({@link Variants}); the others are read by the
 * game at its start through two small files in its extra data. Each starts as Heavenfall Beta's installer has it.
 */
public final class HeavenfallOptions {
    public static final String FILE = "heavenfall_options.json";
    public static final int FORMAT = 1;

    /** The keys of the file (the native header has the same). */
    public static final String SINGLE_SCREEN = "single_screen", HUD_SIZE = "hud_size", LAYERED_GEAR = "layered_gear",
            JUKEBOX = "jukebox", CHEATS = "cheats", LAYERED_BY_RANK = "layered_by_rank", RARE_EXCHANGE = "rare_exchange",
            JUKEBOX_XX = "jukebox_xx", SKIP_INTRO = "skip_intro", QUALITY_OF_LIFE = "quality_of_life",
            CARAVAN_IN_HALL = "caravan_in_hall", SCENE_SKIP = "scene_skip";
    /** Every switch's key, in the order of {@link #switches()}. */
    static final String[] SWITCH_KEYS = {SINGLE_SCREEN, LAYERED_GEAR, JUKEBOX, CHEATS, LAYERED_BY_RANK, RARE_EXCHANGE,
            JUKEBOX_XX, SKIP_INTRO, QUALITY_OF_LIFE, CARAVAN_IN_HALL, SCENE_SKIP};

    public final boolean singleScreen;
    /** 100, 90, 80, 70 or 60; kept while Single Screen is off (it then has no effect). */
    public final int hudSize;
    public final boolean layeredGear;
    public final boolean jukebox;
    public final boolean cheats;
    /** Layered Gear's looks and the Wyporium's new trades unlock by rank (off: all from the start). */
    public final boolean layeredByRank;
    /** The Wyporium's Rare Materials Exchange (the game has it only with Layered Gear). */
    public final boolean rareExchange;
    /** MH XX's songs in the Jukebox (only a set made with MH XX has them). */
    public final boolean jukeboxXx;
    /** A new character starts on arriving in Val Habar, without the prologue. */
    public final boolean skipIntro;
    /** The quality-of-life options (Mod Settings' rows of them, the Radial Menu, the Jukebox, the prologue's skip). */
    public final boolean qualityOfLife;
    /** Heavenfall's Caravan quests in the Hall (Mod Settings' option 57; off-bit 0x40 of {@code hfoption}). */
    public final boolean caravanInHall;
    /** Heavenfall's Scene skip (Mod Settings' option 58; off-bit 0x80 of {@code hfoption}). */
    public final boolean sceneSkip;

    public HeavenfallOptions(boolean singleScreen, int hudSize, boolean layeredGear, boolean jukebox, boolean cheats,
            boolean layeredByRank, boolean rareExchange, boolean jukeboxXx, boolean skipIntro, boolean qualityOfLife,
            boolean caravanInHall, boolean sceneSkip) {
        this.singleScreen = singleScreen;
        this.hudSize = Variants.isHudSize(hudSize) ? hudSize : Variants.HUD_DEFAULT;
        this.layeredGear = layeredGear;
        this.jukebox = jukebox;
        this.cheats = cheats;
        this.layeredByRank = layeredByRank;
        this.rareExchange = rareExchange;
        this.jukeboxXx = jukeboxXx;
        this.skipIntro = skipIntro;
        this.qualityOfLife = qualityOfLife;
        this.caravanInHall = caravanInHall;
        this.sceneSkip = sceneSkip;
    }

    /**
     * Single Screen on, HUD 100, Layered Gear on, Jukebox on, Cheats off, by rank on, the Exchange on, MH XX's songs on,
     * the prologue's skip off, the quality-of-life options on, the Caravan's quests in the Hall off, Scene skip on.
     */
    public static HeavenfallOptions defaults() {
        return new HeavenfallOptions(true, Variants.HUD_DEFAULT, true, true, false, true, true, true, false, true, false, true);
    }

    /** The variant of the mod these options need ({@link Variants#of}). */
    public String variant() {
        return Variants.of(this);
    }

    /** The switches' values, in the order of {@link #SWITCH_KEYS}. */
    boolean[] switches() {
        return new boolean[] {singleScreen, layeredGear, jukebox, cheats, layeredByRank, rareExchange, jukeboxXx, skipIntro,
                qualityOfLife, caravanInHall, sceneSkip};
    }

    public String toJson() {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, HUD_SIZE, hudSize);
        boolean[] values = switches();
        for (int i = 0; i < values.length; i++) Json.put(o, SWITCH_KEYS[i], values[i]);
        return o.toString();
    }

    /** The options in {@code json}; the defaults for a text that is none, and for each key it lacks or has wrong. */
    public static HeavenfallOptions parse(String json) {
        HeavenfallOptions d = defaults();
        JSONObject o = Json.object(json);
        if (o == null) return d;
        boolean[] v = d.switches();
        for (int i = 0; i < v.length; i++) {
            Boolean read = Json.bool(o, SWITCH_KEYS[i]);
            if (read != null) v[i] = read;
        }
        Long hud = Json.integer(o, HUD_SIZE);
        return new HeavenfallOptions(v[0], hud != null && hud >= 0 && hud <= 1000 ? hud.intValue() : d.hudSize,
                v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10]);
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
        return hudSize == o.hudSize && java.util.Arrays.equals(switches(), o.switches());
    }

    @Override
    public int hashCode() {
        int h = hudSize;
        for (boolean on : switches()) h = h << 1 | (on ? 1 : 0);
        return h;
    }
}
