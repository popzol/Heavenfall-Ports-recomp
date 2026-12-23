package io.github.popzol.heavenfall;

import java.text.Normalizer;
import java.util.HashMap;
import java.util.Map;

/**
 * The name the game shows for a song of the player's: only characters its font draws, cut to a row's width and to the
 * index's room. The twin of Heavenfall's {@code core/music/custom/names.py} (docs/music/custom_songs.md, "Names").
 */
public final class SongNames {
    /** A longer title is cut before anything else: no name comes near it. */
    public static final int MAX_TITLE = 200;
    private static final String NO_NAME = "Song ";
    /** What stands for a character a font lacks and Unicode does not take apart: pairs of the character and its text. */
    private static final String[] PLAIN_PAIRS = {"ß", "ss", "ẞ", "SS", "æ", "ae", "Æ", "AE", "œ", "oe", "Œ", "OE", "ø", "o",
            "Ø", "O", "đ", "d", "Đ", "D", "ð", "d", "Ð", "D", "þ", "th", "Þ", "Th", "ł", "l", "Ł", "L", "ı", "i",
            "‘", "'", "’", "'", "‚", "'", "‛", "'", "′", "'", "`", "'", "´", "'",
            "“", "\"", "”", "\"", "„", "\"", "‟", "\"", "″", "\"", "«", "\"", "»", "\"", "‹", "'", "›", "'",
            "‐", "-", "‑", "-", "‒", "-", "–", "-", "—", "-", "―", "-", "−", "-",
            "•", "-", "·", "-", "×", "x", "÷", "/", "⁄", "/"};
    private static final Map<Integer, String> PLAIN = new HashMap<>();

    static {
        for (int i = 0; i < PLAIN_PAIRS.length; i += 2) PLAIN.put(PLAIN_PAIRS[i].codePointAt(0), PLAIN_PAIRS[i + 1]);
    }

    private SongNames() {
    }

    /** The title a file gives its song: its name without the folder and the extension. */
    public static String titleOfFile(String fileName) {
        if (fileName == null) return "";
        String name = fileName.substring(Math.max(fileName.lastIndexOf('/'), fileName.lastIndexOf('\\')) + 1);
        int dot = name.lastIndexOf('.');
        return dot > 0 && dot < name.length() - 1 ? name.substring(0, dot) : name;
    }

    /** The name of slot {@code slot}'s song {@code title}; "Song N" when nothing of the title is left. */
    public static String gameName(String title, int slot, SongFont font, SongSettings settings) {
        String text = Normalizer.normalize(shortened(title), Normalizer.Form.NFC);
        StringBuilder kept = new StringBuilder();
        for (int i = 0; i < text.length(); ) {
            int c = text.codePointAt(i);
            i += Character.charCount(c);
            if (space(c)) kept.append(' ');
            else if (font.draws(c)) kept.appendCodePoint(c);
            else kept.append(plain(c, font));
        }
        String name = kept.toString().trim().replaceAll(" +", " ");
        if (name.isEmpty()) return NO_NAME + (slot + 1);
        String cut = settings.nameCut;
        if (tooWide(name, settings)) {
            while (!name.isEmpty() && tooWide(stripEnd(name) + cut, settings)) name = name.substring(0, name.length() - 1);
            name = stripEnd(name) + cut;
        }
        if (name.length() > settings.nameUnits) {
            name = stripEnd(name.substring(0, settings.nameUnits - cut.length())) + cut;
        }
        return name;
    }

    /** {@code title} without the spaces around it and no longer than {@link #MAX_TITLE}; "" for null. */
    static String shortened(String title) {
        String t = title == null ? "" : title.trim();
        if (t.length() <= MAX_TITLE) return t;
        return t.substring(0, Character.isHighSurrogate(t.charAt(MAX_TITLE - 1)) ? MAX_TITLE - 1 : MAX_TITLE);
    }

    private static boolean space(int c) {
        return Character.isWhitespace(c) || Character.isSpaceChar(c) || c == 0x85;
    }

    /** What the font draws in place of a character it lacks ("" for nothing). */
    private static String plain(int c, SongFont font) {
        String pieces = PLAIN.get(c);
        if (pieces == null) pieces = Normalizer.normalize(new String(Character.toChars(c)), Normalizer.Form.NFKD);
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < pieces.length(); ) {
            int p = pieces.codePointAt(i);
            i += Character.charCount(p);
            int type = Character.getType(p);
            if (type == Character.NON_SPACING_MARK || type == Character.ENCLOSING_MARK || type == Character.COMBINING_SPACING_MARK) {
                continue;
            }
            if (font.draws(p)) {
                out.appendCodePoint(p);
                continue;
            }
            String other = PLAIN.get(p);
            if (other == null) continue;
            for (int k = 0; k < other.length(); k++) if (font.draws(other.charAt(k))) out.append(other.charAt(k));
        }
        return out.toString();
    }

    private static boolean tooWide(String text, SongSettings settings) {
        long total = 0;
        for (int i = 0; i < text.length(); i++) {
            int w = settings.advanceOf(text.charAt(i));
            if (w < 0) w = settings.advanceOf(Normalizer.normalize(text.substring(i, i + 1), Normalizer.Form.NFD).charAt(0));
            total += w < 0 ? settings.advanceOther() : w;
        }
        return total * settings.nameFont > settings.namePx * 1000L;
    }

    private static String stripEnd(String s) {
        int end = s.length();
        while (end > 0 && s.charAt(end - 1) == ' ') end--;
        return s.substring(0, end);
    }
}
