package io.github.popzol.heavenfall;

/**
 * The app's settings file (mh4u-app.ini, app_native/app_settings.cpp) as text: a key of a section read, or changed with
 * every other line kept as it was ("Key = value", the same form app_settings.cpp writes). The launcher's screens and
 * the options share the language through it ([Interface] Language): one setting for both.
 */
public final class IniText {
    public static final String FILE = "mh4u-app.ini";

    private IniText() {
    }

    /** The value of {@code key} in {@code section} (case aside), or null when it is not there. */
    public static String get(String text, String section, String key) {
        String at = "";
        String found = null;
        for (String line : lines(text)) {
            String t = line.trim();
            if (t.startsWith("[") && t.endsWith("]")) {
                at = t.substring(1, t.length() - 1).trim();
                continue;
            }
            int eq = t.indexOf('=');
            if (eq <= 0 || t.startsWith(";") || t.startsWith("#") || !at.equalsIgnoreCase(section)) continue;
            if (t.substring(0, eq).trim().equalsIgnoreCase(key)) found = t.substring(eq + 1).trim();
        }
        return found;
    }

    /** {@code text} with {@code key} in {@code section} set to {@code value}: its line changed, else added. */
    public static String set(String text, String section, String key, String value) {
        String[] lines = lines(text);
        String entry = key + " = " + value;
        String at = "";
        int sectionLine = -1, lastInSection = -1, keyLine = -1;
        for (int i = 0; i < lines.length; i++) {
            String t = lines[i].trim();
            if (t.startsWith("[") && t.endsWith("]")) {
                at = t.substring(1, t.length() - 1).trim();
                if (at.equalsIgnoreCase(section)) sectionLine = i;
                continue;
            }
            if (!at.equalsIgnoreCase(section)) continue;
            if (!t.isEmpty()) lastInSection = i;
            int eq = t.indexOf('=');
            if (eq > 0 && !t.startsWith(";") && !t.startsWith("#") && t.substring(0, eq).trim().equalsIgnoreCase(key)) keyLine = i;
        }
        StringBuilder out = new StringBuilder();
        if (keyLine >= 0) {
            for (int i = 0; i < lines.length; i++) out.append(i == keyLine ? entry : lines[i]).append('\n');
            return out.toString();
        }
        if (sectionLine >= 0) {
            int after = Math.max(sectionLine, lastInSection);
            for (int i = 0; i < lines.length; i++) {
                out.append(lines[i]).append('\n');
                if (i == after) out.append(entry).append('\n');
            }
            return out.toString();
        }
        for (String line : lines) out.append(line).append('\n');
        if (out.length() > 0) out.append('\n');
        return out.append('[').append(section).append("]\n").append(entry).append('\n').toString();
    }

    /** The panel's language ("auto", "en", "es") as the launcher's ("" the phone's). */
    public static String launcherLanguage(String panel) {
        return "en".equals(panel) || "es".equals(panel) ? panel : "";
    }

    /** The launcher's language as the panel's. */
    public static String panelLanguage(String launcher) {
        return "en".equals(launcher) || "es".equals(launcher) ? launcher : "auto";
    }

    // (the file's lines without its last line break: a file that ends with one has no empty last line)
    private static String[] lines(String text) {
        if (text == null || text.isEmpty()) return new String[0];
        String t = text.endsWith("\n") ? text.substring(0, text.length() - 1) : text;
        return t.split("\n", -1);
    }
}
