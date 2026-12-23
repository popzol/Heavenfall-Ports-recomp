package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The name the game shows for a song (Heavenfall's docs/music/custom_songs.md, "Names"), with the shipped widths. */
public class SongNamesTest {
    private final SongSettings settings = Support.songSettings();
    /** ASCII, Latin-1 and the dash, as the European and American games' font has them; no curly quotes, no kana. */
    private final SongFont font = SongFont.parse("{\"eur\": [[32, 126], [161, 172], [174, 255], [8211, 8211]]}", "eur");

    private String name(String title) {
        return SongNames.gameName(title, 4, font, settings);
    }

    /** Catches a character the font draws changed, one it lacks kept (an empty box in the game) or its plain form lost. */
    @Test
    public void onlyWhatTheFontDraws() {
        assertEquals("Canción – año", name("Canción – año"));
        assertEquals("a letter and its accent apart become one", "é", name("e\u0301"));
        assertEquals("Cisar", name("Čísař".replace("í", "i").replace("ř", "r")));
        assertEquals("\"It's\" - OE", name("\u201cIt\u2019s\u201d \u2014 \u0152"));
        assertEquals("fi 1", name("\uFB01 \u2460"));
        assertEquals("spaces are joined where something went", "a b", name("  a \u3042\t\u00A0 b \uD83C\uDFB5 "));
        assertEquals("the plain set has no accents", "Cancion - ano",
                SongNames.gameName("Canción – año", 0, SongFont.ASCII, settings));
    }

    /** Catches "Song N" counted from 0, or an empty name in the list. */
    @Test
    public void nothingLeftIsTheSlotsNumber() {
        for (String title : new String[] {"\u3042\u3044", "", "   ", null}) assertEquals("Song 5", name(title));
    }

    /**
     * Catches a name wider than its row, or longer than the index's 24 units: "One-Winged Angel" is measured to fit 112
     * pixels and "The Legend of Ashitaka" not to; thin letters reach the units before the width.
     */
    @Test
    public void cutToTheRowAndToTheIndex() {
        assertEquals("One-Winged Angel", name("One-Winged Angel"));
        String cut = name("The Legend of Ashitaka");
        assertTrue(cut, cut.endsWith("...") && "The Legend of Ashitaka".startsWith(cut.substring(0, cut.length() - 3)));
        assertEquals("no space before the cut", cut.replace(" ...", "..."), cut);
        assertEquals("MMMMMMMMMMMM", name("MMMMMMMMMMMM"));
        assertEquals("MMMMMMMMMMM...", name("MMMMMMMMMMMMM"));
        assertEquals("iiiiiiiiiiiiiiiiiiiii...", name("iiiiiiiiiiiiiiiiiiiiiiiiiiiiii"));
        assertEquals(24, name("iiiiiiiiiiiiiiiiiiiiiiii").length());
        assertEquals("an accent is as wide as its letter", name("OOOOOOOOOOOOOOO").length(), name("ÓÓÓÓÓÓÓÓÓÓÓÓÓÓÓ").length());
    }

    /** Catches the extension left in the name, or a name with a dot of its own cut at it. */
    @Test
    public void aFilesTitle() {
        assertEquals("01. Theme", SongNames.titleOfFile("01. Theme.mp3"));
        assertEquals("song", SongNames.titleOfFile("Music/song.flac"));
        assertEquals(".hidden", SongNames.titleOfFile(".hidden"));
        assertEquals("no extension", SongNames.titleOfFile("no extension"));
        assertEquals("", SongNames.titleOfFile(null));
    }

    /** Catches a fonts file that cannot be read leaving no letters at all. */
    @Test
    public void withoutTheFontsFilePlainLetters() {
        for (String json : new String[] {null, "", "{}", "{\"eur\": []}", "{\"eur\": [[1]]}", "{\"eur\": [[\"a\", 2]]}"}) {
            SongFont f = SongFont.parse(json, SongFont.EUR);
            assertTrue(json, f.draws('a') && f.draws(' ') && !f.draws('é') && !f.draws(0x7F));
        }
    }
}
