package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * (A16) Heavenfall's own options: the file they are kept in, the variant of the mod they need and the two flag files the
 * game reads at its start. The native panel writes the same file (app_native/heavenfall_options.h), so one test reads
 * that header and fails when the two disagree.
 */
public class HeavenfallOptionsTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private static HeavenfallOptions options(boolean single, int hud, boolean layered, boolean jukebox, boolean cheats) {
        return new HeavenfallOptions(single, hud, layered, jukebox, cheats);
    }

    /** Catches a default that is not the one asked for: Single Screen on, HUD 100, Layered Gear on, Jukebox on, Cheats off. */
    @Test
    public void theDefaultsAreTheAskedOnes() {
        HeavenfallOptions d = HeavenfallOptions.defaults();
        assertTrue(d.singleScreen);
        assertEquals(100, d.hudSize);
        assertTrue(d.layeredGear);
        assertTrue(d.jukebox);
        assertFalse(d.cheats);
        assertEquals("the default mod is the default options' variant", Variants.DEFAULT, d.variant());
    }

    /** Catches an options file that does not read back as written, or one left half-written beside it. */
    @Test
    public void theFileReadsBackAsWrittenAndLeavesNoTemporaryFile() throws IOException {
        File file = new File(tmp.getRoot(), HeavenfallOptions.FILE);
        HeavenfallOptions o = options(false, 70, false, true, true);
        HeavenfallOptions.write(file, o);
        assertEquals(o, HeavenfallOptions.read(file));
        assertArrayEquals("only the options file is left", new String[] {HeavenfallOptions.FILE}, tmp.getRoot().list());
        HeavenfallOptions.write(file, HeavenfallOptions.defaults());
        assertEquals("a second write replaces the first", HeavenfallOptions.defaults(), HeavenfallOptions.read(file));
    }

    /** Catches the Java side not reading the text the native panel writes (the same string app_native/tests/heavenfall_options_test.cpp pins). */
    @Test
    public void theTextTheNativePanelWritesIsRead() {
        assertEquals(options(false, 70, false, true, true), HeavenfallOptions.parse(
                "{\"format\":1,\"single_screen\":false,\"hud_size\":70,\"layered_gear\":false,\"jukebox\":true,\"cheats\":true}"));
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.parse(
                "{\"format\":1,\"single_screen\":true,\"hud_size\":100,\"layered_gear\":true,\"jukebox\":true,\"cheats\":false}"));
    }

    /** Catches a file that is missing, cut or foreign making the app fail or take a value it was not given. */
    @Test
    public void aMissingBrokenOrForeignFileIsTheDefaults() throws IOException {
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.read(new File(tmp.getRoot(), "none.json")));
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.parse("{\"single_screen\":tru"));
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.parse("not json"));
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.parse(""));
        assertEquals(HeavenfallOptions.defaults(), HeavenfallOptions.parse("[1,2]"));
        // a key that is not there or has a wrong value keeps its default, the others are read
        HeavenfallOptions p = HeavenfallOptions.parse("{\"hud_size\":75,\"cheats\":true,\"jukebox\":\"yes\",\"extra\":1}");
        assertEquals("a HUD size that is none of the five", 100, p.hudSize);
        assertTrue(p.cheats);
        assertTrue("a wrong value keeps the default", p.jukebox);
    }

    /** Catches a variant name that is not the one the sets carry (H4's names). */
    @Test
    public void theVariantFollowsTheOptions() {
        assertEquals("", options(true, 100, true, true, false).variant());
        assertEquals("HUD90", options(true, 90, true, true, false).variant());
        assertEquals("HUD80", options(true, 80, true, true, false).variant());
        assertEquals("HUD70", options(true, 70, true, true, false).variant());
        assertEquals("HUD60", options(true, 60, true, true, false).variant());
        assertEquals("Single Screen off: the two screens' set", "TwoScreens", options(false, 100, true, true, false).variant());
        assertEquals("there is no HUD size without Single Screen", "TwoScreens", options(false, 60, true, true, false).variant());
        assertEquals("the run-time options choose no variant", "", options(true, 100, false, false, true).variant());
        for (String v : Variants.others()) assertTrue(v, Variants.isKnown(v));
        assertTrue(Variants.isKnown(""));
        assertFalse(Variants.isKnown("HUD50"));
    }

    /** Catches a set key that editions.json does not have: every variant has a plain and an MH XX set. */
    @Test
    public void everyVariantHasItsSetInTheEditionsTable() {
        Editions.Edition beta = Support.editions().first();
        for (String v : Variants.others()) {
            assertEquals(v, "HeavenfallBeta-android-USA-" + v + ".hfpatch", beta.setName("usa", false, v));
            assertEquals(v, "HeavenfallBeta-android-USA-XX-" + v + ".hfpatch", beta.setName("usa", true, v));
        }
        assertEquals("the default keeps its name", beta.setName("usa", false), beta.setName("usa", false, ""));
    }

    /** Catches a variant asked for that the release lacks being installed anyway (the default goes in, with a note). */
    @Test
    public void aVariantTheReleaseLacksFallsBackToTheDefault() {
        assertEquals("HUD80", Variants.effective("HUD80", true));
        assertEquals("", Variants.effective("HUD80", false));
        assertEquals("", Variants.effective("", true));
        assertEquals("", Variants.effective(null, true));
    }

    // ---- the flag files

    /** Catches a flag file the game would not read: its magic, version, value and size (16 bytes each, little-endian words). */
    @Test
    public void theFlagFilesHaveTheGamesBytes() {
        assertArrayEquals(hex("48 46 43 48 01 00 00 00 01 00 00 00 00 00 00 00"), HeavenfallFlags.cheatBytes(true));
        assertArrayEquals(hex("48 46 43 48 01 00 00 00 00 00 00 00 00 00 00 00"), HeavenfallFlags.cheatBytes(false));
        assertEquals("HFCH", new String(HeavenfallFlags.cheatBytes(true), 0, 4, StandardCharsets.US_ASCII));
        assertArrayEquals(hex("48 46 4F 50 01 00 00 00 00 00 00 00 00 00 00 00"), HeavenfallFlags.optionBytes(true, true));
        assertArrayEquals("Layered Gear off is bit 0", hex("48 46 4F 50 01 00 00 00 01 00 00 00 00 00 00 00"),
                HeavenfallFlags.optionBytes(false, true));
        assertArrayEquals("the Jukebox off is bit 1", hex("48 46 4F 50 01 00 00 00 02 00 00 00 00 00 00 00"),
                HeavenfallFlags.optionBytes(true, false));
        assertArrayEquals(hex("48 46 4F 50 01 00 00 00 03 00 00 00 00 00 00 00"), HeavenfallFlags.optionBytes(false, false));
    }

    /**
     * Catches the bytes drifting from what Heavenfall's reader takes: the constants of core/save/beta_sidecar.c
     * (CHEATS_FLAG_MAGIC 0x48434648, OPTIONS_MAGIC 0x504F4648, both versions 1, 16 bytes, the value word at 8, a zero word
     * last) and core/save/files.py (LAUNCHER_OFF_LAYERED 0x01, LAUNCHER_OFF_JUKEBOX 0x02), checked as little-endian words.
     */
    @Test
    public void theFlagBytesAreTheWordsHeavenfallsReaderChecks() {
        java.nio.ByteBuffer cheat = java.nio.ByteBuffer.wrap(HeavenfallFlags.cheatBytes(true)).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        assertEquals(16, cheat.capacity());
        assertEquals(0x48434648, cheat.getInt(0));     // "HFCH"
        assertEquals(1, cheat.getInt(4));              // the version
        assertEquals(1, cheat.getInt(8));              // allowed: exactly 1 (any other value is off)
        assertEquals(0, cheat.getInt(12));             // the last word must be 0
        assertEquals(0, java.nio.ByteBuffer.wrap(HeavenfallFlags.cheatBytes(false)).order(java.nio.ByteOrder.LITTLE_ENDIAN).getInt(8));
        int[] off = {0, 0x01, 0x02, 0x03};
        boolean[][] on = {{true, true}, {false, true}, {true, false}, {false, false}};   // {Layered Gear, Jukebox}
        for (int i = 0; i < off.length; i++) {
            java.nio.ByteBuffer o = java.nio.ByteBuffer.wrap(HeavenfallFlags.optionBytes(on[i][0], on[i][1])).order(java.nio.ByteOrder.LITTLE_ENDIAN);
            assertEquals(16, o.capacity());
            assertEquals(0x504F4648, o.getInt(0));     // "HFOP"
            assertEquals(1, o.getInt(4));
            assertEquals("the bits turned off", off[i], o.getInt(8));
            assertEquals(0, o.getInt(12));
        }
        assertEquals("hfcheat", HeavenfallFlags.CHEAT_FILE);
        assertEquals("hfoption", HeavenfallFlags.OPTION_FILE);
        assertEquals(16, HeavenfallFlags.SIZE);
    }

    private File extdata() throws IOException {
        return tmp.newFolder("extdata");
    }

    private static File user(File extdata, String id) {
        return new File(new File(extdata, id), "user");
    }

    /** Catches a file written where the game has made no extra data yet (the game would find a folder it did not make). */
    @Test
    public void nothingIsWrittenWhereTheUserFolderIsNotThere() throws IOException {
        File ext = extdata();
        assertEquals(0, HeavenfallFlags.write(ext, HeavenfallOptions.defaults()));
        assertEquals("not even the extdata folder is made", 0, ext.list().length);
        assertTrue(new File(ext, "00001263").mkdirs());   // the extdata is there, its user folder is not
        assertEquals(0, HeavenfallFlags.write(ext, HeavenfallOptions.defaults()));
        assertFalse(user(ext, "00001263").exists());
    }

    /** Catches the wrong game's folder written, or only one of the two regions: both are written where their user/ is. */
    @Test
    public void bothRegionsAreWrittenWhereTheyExist() throws IOException {
        File ext = extdata();
        assertTrue(user(ext, "00001263").mkdirs());
        assertTrue(user(ext, "00001261").mkdirs());
        HeavenfallOptions o = options(true, 100, false, true, true);
        assertEquals(2, HeavenfallFlags.write(ext, o));
        for (String id : HeavenfallFlags.EXTDATA_IDS) {
            assertArrayEquals(id, HeavenfallFlags.cheatBytes(true), Files.readAllBytes(new File(user(ext, id), "hfcheat").toPath()));
            assertArrayEquals(id, HeavenfallFlags.optionBytes(false, true), Files.readAllBytes(new File(user(ext, id), "hfoption").toPath()));
        }
    }

    /** Catches a file the game's own bytes were left in (a longer old file), a rewrite that deletes, or other files lost. */
    @Test
    public void aFileIsWrittenInPlaceNeverDeletedAndTheOthersStay() throws IOException {
        File ext = extdata();
        File user = user(ext, "00001263");
        assertTrue(user.mkdirs());
        File other = new File(user, "sidecar.bin");
        Files.write(other.toPath(), new byte[] {9, 9, 9});
        File cheat = new File(user, "hfcheat");
        byte[] old = new byte[40];
        Arrays.fill(old, (byte) 0x55);
        Files.write(cheat.toPath(), old);
        assertEquals(1, HeavenfallFlags.write(ext, options(true, 100, true, true, true)));
        assertArrayEquals("the longer old file is cut to 16 bytes", HeavenfallFlags.cheatBytes(true), Files.readAllBytes(cheat.toPath()));
        assertEquals(1, HeavenfallFlags.write(ext, options(true, 100, true, true, false)));
        assertTrue("turning it off writes it, it does not delete it", cheat.isFile());
        assertArrayEquals(HeavenfallFlags.cheatBytes(false), Files.readAllBytes(cheat.toPath()));
        assertArrayEquals(new byte[] {9, 9, 9}, Files.readAllBytes(other.toPath()));
    }

    // ---- the native header

    private static String header() {
        return Support.readRepo("app_native/heavenfall_options.h");
    }

    /** Catches the native panel and this side keeping the options under other file names, keys, sizes or variant names. */
    @Test
    public void theNativeHeaderAgreesOnTheFileTheKeysTheSizesAndTheVariants() {
        String h = header();
        assertTrue(h.contains("kFile = \"" + HeavenfallOptions.FILE + "\""));
        for (String key : new String[] {HeavenfallOptions.SINGLE_SCREEN, HeavenfallOptions.HUD_SIZE, HeavenfallOptions.LAYERED_GEAR,
                HeavenfallOptions.JUKEBOX, HeavenfallOptions.CHEATS}) {
            assertTrue(key, h.contains("\\\"" + key + "\\\":"));      // in to_json's format string
            assertTrue(key, h.contains("\"" + key + "\""));            // and in parse's reads
        }
        StringBuilder sizes = new StringBuilder();
        for (int s : Variants.HUD_SIZES) sizes.append(sizes.length() == 0 ? "" : ", ").append(s);
        assertTrue("the HUD sizes: " + sizes, h.contains("kHudSizes[] = {" + sizes + "}"));
        assertTrue(h.contains("kTwoScreens = \"" + Variants.TWO_SCREENS + "\""));
        assertTrue(h.contains("kHudPrefix = \"HUD\""));
        assertTrue(h.contains("\"/heavenfall/installed.json\""));
        assertTrue(h.contains("\\\"format\\\":%d") && h.contains("kFormat = " + HeavenfallOptions.FORMAT));
    }

    /** Catches the panel and the Java side disagreeing on the extra data's folders the flag files go in. */
    @Test
    public void theJavaSideWritesTheFlagsWhereTheGameFindsThem() {
        String activity = Support.readRepo("android/app/src/main/java/com/mh4u/port/GameActivity.java");
        assertTrue(activity.contains("static void writeHeavenfallFlags(android.content.Context c)"));
        assertTrue("before every game start, after the pending save moves",
                activity.indexOf("writeHeavenfallFlags(this)") > activity.indexOf("ExtraImportActivity.applyPending(this)"));
        assertTrue(Arrays.equals(new String[] {"00001263", "00001261"}, HeavenfallFlags.EXTDATA_IDS));
        String panel = Support.readRepo("app_native/settings_panel.cpp");
        assertTrue("the panel asks the activity to write them when it saves", panel.contains("app_call_activity(\"writeHeavenfallFlags\")"));
    }

    private static byte[] hex(String text) {
        String[] parts = text.split(" ");
        byte[] out = new byte[parts.length];
        for (int i = 0; i < parts.length; i++) out[i] = (byte) Integer.parseInt(parts[i], 16);
        return out;
    }
}
