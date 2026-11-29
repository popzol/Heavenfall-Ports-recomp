package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.content.res.Configuration;
import android.content.res.Resources;

import com.mh4u.port.HeavenfallScreens;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Locale;

import io.github.popzol.heavenfall.IniText;
import io.github.popzol.heavenfall.Languages;

/**
 * The language of the launcher's own screens: the phone's, or the one chosen in More. It is the options' own language
 * ([Interface] Language in mh4u-app.ini, the System section's Language row), so the two are one setting; a choice made
 * in More before they were one (the app's private preferences) is taken over once. It is applied to each screen's
 * context; the process's default locale follows, so the game folder's pages (which read it) speak the same language.
 */
final class LanguageSetting {
    private static final String PREFS = "heavenfall_screens";
    private static final String KEY = "language";

    private LanguageSetting() {
    }

    static String get(Context c) {
        File ini = HeavenfallScreens.appSettingsFile(c);
        String text = read(ini);
        String panel = IniText.get(text, "Interface", "Language");
        if (panel != null) return Languages.normalize(IniText.launcherLanguage(panel));
        // (the preferences' choice, from before: into the options' file, then let go)
        String before = "";
        try {
            before = Languages.normalize(c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString(KEY, ""));
        } catch (RuntimeException e) {
            // none
        }
        if (!before.isEmpty() && write(ini, IniText.set(text, "Interface", "Language", IniText.panelLanguage(before)))) {
            try {
                c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().remove(KEY).apply();
            } catch (RuntimeException e) {
                // it is read again, and the file's value wins
            }
        }
        return before;
    }

    static void set(Context c, String code) {
        File ini = HeavenfallScreens.appSettingsFile(c);
        // (not kept: the phone's language is used)
        write(ini, IniText.set(read(ini), "Interface", "Language", IniText.panelLanguage(Languages.normalize(code))));
    }

    private static String read(File f) {
        try {
            return f.isFile() ? new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8) : "";
        } catch (java.io.IOException e) {
            return "";
        }
    }

    private static boolean write(File f, String text) {
        return HeavenfallScreens.writeText(f, text);
    }

    /** The choice after {@code code} in {@link Languages#CODES}. */
    static String next(String code) {
        String[] codes = Languages.CODES;
        for (int i = 0; i < codes.length; i++) {
            if (codes[i].equals(Languages.normalize(code))) return codes[(i + 1) % codes.length];
        }
        return codes[0];
    }

    /** The context a screen draws with. */
    static Context wrap(Context base) {
        String code = get(base);
        if (code.isEmpty()) {
            Locale system = Resources.getSystem().getConfiguration().getLocales().get(0);
            if (!system.equals(Locale.getDefault())) Locale.setDefault(system);
            return base;
        }
        Locale locale = new Locale(code);
        Locale.setDefault(locale);
        Configuration configuration = new Configuration(base.getResources().getConfiguration());
        configuration.setLocale(locale);
        return base.createConfigurationContext(configuration);
    }
}
