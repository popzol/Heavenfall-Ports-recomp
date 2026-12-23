package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.File;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/** The data of the player's songs that Heavenfall's export writes, against the kernel's header beside it. */
public class SongSettingsTest {
    /** The fields of a struct of doubles in hf_song.h. */
    private static int fields(String struct) {
        Matcher m = Pattern.compile("typedef struct \\{([^}]*)\\} " + struct + ";")
                .matcher(Support.readRepo("heavenfall/c/hf_song.h").replaceAll("(?s)/\\*.*?\\*/", ""));
        assertTrue(struct, m.find());
        int n = 0;
        for (String line : m.group(1).split(";")) if (line.contains("double")) n += line.split(",").length;
        return n;
    }

    /** Catches an export without the kernel's new field: the native call would refuse every song. */
    @Test
    public void theNumbersFillTheKernelsStructs() {
        SongSettings s = Support.songSettings();
        assertEquals(fields("hf_song_tuning"), s.tuning().length);
        assertEquals(fields("hf_song_limits"), s.limits().length);
        assertArrayEquals(new double[] {s.levelDbfs, s.maxSeconds, s.minLoopSeconds}, s.limits(), 0);
        assertTrue(s.levelDbfs < 0);
        assertTrue(s.nameUnits <= SongIndex.NAME_UNITS && s.slots <= SongIndex.MAX_SLOTS);
        Matcher rate = Pattern.compile("#define HF_SONG_RATE (\\d+)").matcher(Support.readRepo("heavenfall/c/hf_song.h"));
        assertTrue(rate.find());
        assertEquals(Integer.parseInt(rate.group(1)), s.rate);
    }

    /** Catches the arrays of the Java side and of the JNI drifting apart: the call would refuse every song. */
    @Test
    public void theNativeCallsArraysAgree() {
        String jni = Support.readRepo("heavenfall/jni/hf_song_jni.c");
        String java = Support.read("src/main/java/io/github/popzol/heavenfall/SongMaking.java");
        Matcher c = Pattern.compile("#define RESULT (\\d+)").matcher(jni);
        Matcher j = Pattern.compile("RESULT = (\\d+)").matcher(java);
        assertTrue(c.find() && j.find());
        assertEquals(c.group(1), j.group(1));
        for (String call : new String[] {"nativePlan", "nativeMake"}) {
            assertTrue(call, jni.contains("Java_io_github_popzol_heavenfall_app_SongNative_" + call + "("));
        }
    }

    /** Catches a file outside the songs' folder, or a file this app does not understand read anyway. */
    @Test
    public void brokenSettings() {
        String good = Support.songsJson();
        assertEquals("sound/bgm/custom/c007.mca", SongSettings.parse(good).slotPath(7));
        for (String[] change : new String[][] {{"\"format\": 1", "\"format\": 2"}, {"\"slots\": 128", "\"slots\": 129"},
                {"\"sound/bgm/custom/c{slot:03d}.mca\"", "\"../c{slot:03d}.mca\""},
                {"\"sound/bgm/custom/c{slot:03d}.mca\"", "\"sound/bgm/custom/c.mca\""},
                {"\"units\": 24", "\"units\": 25"}, {"\"tuning\"", "\"tunings\""}, {"\"rate\"", "\"rates\""}}) {
            assertTrue(change[0], good.contains(change[0]));
            try {
                SongSettings.parse(good.replace(change[0], change[1]));
                fail("must be refused: " + change[1]);
            } catch (SongSettings.InvalidException expected) {
                // named
            }
        }
    }

    /**
     * Catches an APK whose songs lose their accents: the fonts file (Heavenfall's core/game/data/generated/song_fonts.json)
     * comes with tools/release/export_android.py.
     */
    @Test
    public void theFontsFileIsThere() {
        assertTrue("run Heavenfall's tools/release/export_android.py", new File(Support.assets(), "song_fonts.json").isFile());
        SongFont font = SongFont.parse(Support.read("src/main/assets/" + SongFont.ASSET_PATH), SongFont.EUR);
        for (char c : "Az09 éñüçß".toCharArray()) assertTrue(String.valueOf(c), font.draws(c));
    }

    /** Catches a status of the native call told as another reason, or a failure taken as a song. */
    @Test
    public void theNativeAnswers() {
        assertNull(SongProblem.of(0));
        assertEquals(SongProblem.MEMORY, SongProblem.of(2));
        assertEquals(SongProblem.SILENT, SongProblem.of(4));
        assertEquals(SongProblem.LONG, SongProblem.of(5));
        assertEquals(SongProblem.SHORT, SongProblem.of(6));
        assertEquals(SongProblem.SPACE, SongProblem.of(-2));
        for (int other : new int[] {-3, -1, 3, 7, 99}) assertEquals(SongProblem.FAILED, SongProblem.of(other));
        assertEquals("10", SongProblem.LONG.text(Support.songSettings()).args.get(0));
    }
}
