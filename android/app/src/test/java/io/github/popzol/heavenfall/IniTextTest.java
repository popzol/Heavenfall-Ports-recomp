package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

/** The app's settings file (mh4u-app.ini) read and changed by its own rules, the rest of it kept as it was. */
public class IniTextTest {
    private static final String FILE = "; the app's options\n[Graphics]\nLanguage = fr\nFps = 30\n\n[Interface]\n; the menu's\n"
            + "Theme = 1\nLanguage = es\n\n[Network]\nLobby = \n";

    @Test
    public void readsAKeyOfItsSection() {
        assertEquals("es", IniText.get(FILE, "Interface", "Language"));
        assertEquals("fr", IniText.get(FILE, "Graphics", "Language"));
        assertEquals("", IniText.get(FILE, "Network", "Lobby"));
        assertEquals(null, IniText.get(FILE, "Interface", "Missing"));
        assertEquals(null, IniText.get("", "Interface", "Language"));
        assertEquals("en", IniText.get("[interface]\nlanguage=en\n", "Interface", "Language"));
    }

    /** Catches a change that loses the file's other lines, comments or sections, or writes the key twice. */
    @Test
    public void changesOnlyItsLine() {
        String changed = IniText.set(FILE, "Interface", "Language", "en");
        assertEquals(FILE.replace("Language = es", "Language = en"), changed);
        assertEquals("en", IniText.get(changed, "Interface", "Language"));
        assertEquals("fr", IniText.get(changed, "Graphics", "Language"));
    }

    @Test
    public void addsAMissingKeyToItsSection() {
        String added = IniText.set("[Interface]\nTheme = 1\n\n[Network]\nLobby = \n", "Interface", "Language", "auto");
        assertEquals("[Interface]\nTheme = 1\nLanguage = auto\n\n[Network]\nLobby = \n", added);
    }

    @Test
    public void addsAMissingSectionAtTheEnd() {
        assertEquals("[Network]\nLobby = \n\n[Interface]\nLanguage = es\n", IniText.set("[Network]\nLobby = \n", "Interface", "Language", "es"));
        assertEquals("[Interface]\nLanguage = es\n", IniText.set("", "Interface", "Language", "es"));
        assertEquals("[Network]\nLobby = x\n\n[Interface]\nLanguage = es\n", IniText.set("[Network]\nLobby = x", "Interface", "Language", "es"));
    }

    /** The launcher's codes ("" the phone's) against the panel's (auto, en, es). */
    @Test
    public void languageCodes() {
        assertEquals("", IniText.launcherLanguage("auto"));
        assertEquals("", IniText.launcherLanguage(null));
        assertEquals("", IniText.launcherLanguage("de"));
        assertEquals("en", IniText.launcherLanguage("en"));
        assertEquals("es", IniText.launcherLanguage("es"));
        assertEquals("auto", IniText.panelLanguage(""));
        assertEquals("en", IniText.panelLanguage("en"));
        assertEquals("es", IniText.panelLanguage("es"));
        assertEquals("auto", IniText.panelLanguage("xx"));
    }
}
