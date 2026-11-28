package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/**
 * The app yields to Heavenfall (A17): the table of the app's settings that Heavenfall's code mod also has
 * (mh4n/port/src/yield_table.h), read against the settings panel's keys, the hooks that stop acting, the game's start and
 * the Cheats page; the Lock-on ring's switch; and the release certificate the shared log compares (B174). The table's own
 * logic runs on the host (mh4n/port/tests/yield_test.cpp); here each check reads the source of the other side, so a rename
 * on one side shows.
 */
public class YieldTest {
    private static File root() {
        File dir = new File("").getAbsoluteFile();
        for (int i = 0; i < 6 && dir != null; i++, dir = dir.getParentFile()) {
            if (new File(dir, "app_native/content.h").isFile()) return dir;
        }
        throw new IllegalStateException("the repository's root was not found");
    }

    private static String read(String relative) throws IOException {
        return new String(Files.readAllBytes(new File(root(), relative).toPath()), StandardCharsets.UTF_8);
    }

    private static final String TABLE = "mh4n/port/src/yield_table.h";
    private static final String PANEL = "app_native/settings_panel.cpp";

    /** The settings the player named: HUD size, damage numbers, monsters on the map, the weapon tree button, hold to gather,
     *  gather everything, Palico's send-all, flexible cancel, sharpen cancel, rewards without limit, skip the quest's end, field
     *  of view. */
    private static final Set<String> NAMED = new HashSet<>(Arrays.asList(
            "hud_size", "damage_numbers", "monsters_on_map", "weapon_tree", "qol_hold_gather", "gather_all",
            "rewards_send_all", "qol_flex_cancel", "qol_sharpen_cancel", "qol_rewards_no_limit", "skip_end", "fov",
            "RightStick"));

    /** The table's keys the app's own controls read (mh4u-app.ini, through TurnsPortCamera), not the hooks (B187). */
    private static final Set<String> APP_KEYS = new HashSet<>(Arrays.asList("RightStick"));

    /** What the app keeps (the player: its frame rate, bloom and 3D stay), and the ones with no Heavenfall twin. */
    private static final String[] KEPT = {"fps", "refresh_rate", "bloom", "motion_blur", "depth_of_field", "stereo_3d",
            "widescreen", "monster_health_bar", "quick_items", "bow_aim", "dlc_flags", "LockOn", "LockOnRing"};

    private static final class Entry {
        String key, neutral, row, en, es;
    }

    private static List<Entry> table() throws IOException {
        String src = read(TABLE);
        int from = src.indexOf("kTable[] = {");
        int to = src.indexOf("};", from);
        assertTrue("the table's block was not found", from > 0 && to > from);
        Matcher m = Pattern.compile("\\{\"([^\"]+)\",\\s*\"([^\"]+)\",\\s*\"([^\"]+)\",\\s*\"([^\"]+)\",\\s*\"([^\"]+)\"\\}")
                .matcher(src.substring(from, to));
        List<Entry> out = new ArrayList<>();
        while (m.find()) {
            Entry e = new Entry();
            e.key = m.group(1); e.neutral = m.group(2); e.row = m.group(3); e.en = m.group(4); e.es = m.group(5);
            out.add(e);
        }
        return out;
    }

    private static List<String[]> followers() throws IOException {
        String src = read(TABLE);
        int from = src.indexOf("kFollowers[] = {");
        int to = src.indexOf("};", from);
        Matcher m = Pattern.compile("\\{\"([^\"]+)\",\\s*\"([^\"]+)\"\\}").matcher(src.substring(from, to));
        List<String[]> out = new ArrayList<>();
        while (m.find()) out.add(new String[] {m.group(1), m.group(2)});
        return out;
    }

    private static String panelSources() throws IOException {
        return read(PANEL) + read("app_native/settings_hunt_aids.inc") + read("app_native/settings_yield.inc");
    }

    private static String hooksSources() throws IOException {
        return read("mh4n/port/src/hooks.cpp") + read("mh4n/port/src/hunt_aids.cpp") + read("mh4n/port/src/gather.cpp")
                + read("mh4n/port/src/weapon_tree.cpp");
    }

    @Test
    public void theTableHoldsTheTwelveSettingsThePlayerNamedAndNoOther() throws Exception {
        // Catches a row dropped from the table (the app's setting would keep acting beside Heavenfall's), or one added that the
        // player did not name (the frame rate, bloom, 3D... stop acting for a player with Heavenfall).
        Set<String> keys = new HashSet<>();
        for (Entry e : table()) assertTrue("a key twice: " + e.key, keys.add(e.key));
        assertEquals(NAMED, keys);
        for (String kept : KEPT) assertFalse(kept + " must stay the app's", keys.contains(kept));
    }

    @Test
    public void everyKeyIsOneTheHooksTakeAndEveryRowOneThePanelHas() throws Exception {
        // Catches a key the hooks no longer read (a rename: the neutral value would go nowhere) and a panel row that lost
        // its key (it would not be greyed).
        String hooks = hooksSources(), panel = panelSources(), live = read("app_native/game_options.cpp");
        for (Entry e : table()) {
            if (APP_KEYS.contains(e.key)) {
                assertTrue(e.row + " is not a row of the panel", panel.contains("\"" + e.row + "\""));
                continue;
            }
            assertTrue(e.key + " is not read by the hooks", hooks.contains("\"" + e.key + "\""));
            if (e.row.startsWith("show_")) {
                // (a touch button's row: "show_" + TOUCH_BUTTONS' key)
                assertTrue(e.row + "'s button", panel.contains("{\"" + e.row.substring(5) + "\", \""));
                assertTrue(panel.contains("std::string(\"show_\") + TOUCH_BUTTONS[i].key"));
            } else {
                assertTrue(e.row + " is not a row of the panel", panel.contains("\"" + e.row + "\""));
            }
            // a key the game changes at once is in game_options.cpp's live list; the HUD's (hud_) and the weapon tree's start-time
            // key are read at the start, where the table sets them
            assertTrue(e.key + " is neither live nor read at the start",
                    live.contains("\"" + e.key + "\"") || e.key.startsWith("hud_") || e.key.equals("weapon_tree"));
        }
        for (String[] f : followers()) {
            assertTrue(f[0] + " is not a row of the panel", panel.contains("\"" + f[0] + "\""));
            boolean listed = false;
            for (Entry e : table()) listed |= e.key.equals(f[1]);
            assertTrue(f[0] + "'s leader " + f[1] + " is not in the table", listed);
        }
    }

    @Test
    public void neutralValuesAreOffOrTheGamesOwnSize() throws Exception {
        // Catches a neutral value that would turn a feature on (the app's setting acting through the table) or a size that is
        // not the game's.
        for (Entry e : table()) {
            boolean size = e.key.equals("hud_size") || e.key.equals("fov");
            if (e.key.equals("hud_size")) assertEquals("100", e.neutral);
            else if (e.key.equals("fov")) assertEquals("1", e.neutral);
            else if (e.key.equals("RightStick")) assertEquals("cstick", e.neutral);
            else assertEquals(e.key, "off", e.neutral);
            assertTrue(size || e.neutral.equals("off") || e.key.equals("RightStick"));
        }
    }

    @Test
    public void everyPlaceIsInBothLanguagesAndNamesWhereHeavenfallSetsIt() throws Exception {
        // Catches a row greyed with a place in one language only, or a place that does not lead to Heavenfall's setting.
        for (Entry e : table()) {
            assertNotEquals(e.key, e.en, e.es);
            if (e.key.equals("hud_size")) {
                // (the page's path: the section, the Heavenfall page, the row; the page is in settings_panel.cpp)
                assertTrue(e.en, e.en.contains("Heavenfall") && e.en.contains("HUD size"));
                assertTrue(e.es, e.es.contains("Heavenfall") && e.es.contains("HUD"));
            } else {
                assertTrue(e.key, e.en.startsWith("START, Mod Settings, "));
                assertTrue(e.key, e.es.startsWith("START, Ajustes del mod, "));
            }
        }
    }

    @Test
    public void theHooksTakeTheNeutralValueAndTheStartTurnsTheYieldOn() throws Exception {
        // Catches the table with no effect: the hooks not going through Apply at the start and while the game runs, the table's
        // settings not set at the start (the weapon tree is on unless said), or the start not turning the yield on from
        // Heavenfall's own code mod (and the cheat codes with it).
        String hooks = read("mh4n/port/src/hooks.cpp");
        Matcher set = Pattern.compile("void Set\\(Options& o, const std::string& key, const std::string& player_value\\) \\{\\s*"
                + "(?://[^\\n]*\\s*)*const std::string value = Port::Yield::Apply\\(key, player_value\\);").matcher(hooks);
        assertTrue("Set takes the table's value", set.find());
        assertTrue(Pattern.compile("bool SetOption\\(const std::string& key, const std::string& player_value\\) \\{\\s*"
                + "(?://[^\\n]*\\s*)*const std::string value = Port::Yield::Apply\\(key, player_value\\);").matcher(hooks).find());
        assertTrue(hooks.contains("for (const Port::Yield::Entry& e : Port::Yield::kTable) Set(o, e.key, e.neutral);"));

        String main = read("app_native/android_main.cpp");
        assertTrue(main.contains("heavenfall_mod = content_launcher_code_mod_on(mods);"));
        assertTrue(main.contains("Port::Yield::SetOn(heavenfall_mod);"));
        assertTrue(main.contains("if (heavenfall_mod) {\n            args.push_back(\"--no-cheats\");"));
        assertTrue(read("app_native/content.cpp").contains("m.on && m.code && content_mod_is_launcher(m.name)"));
        // the layout editor's own reading of the HUD size (touch.cpp hud_load) is the game's too: size 1
        assertTrue(read("app_native/touch.cpp").contains("if (Port::Yield::On()) hs = 100.0f;"));
    }

    @Test
    public void theRightStickMouseDragAndGyroGoThroughTheRoutingFunction() throws Exception {
        // Catches B187: the Radial Menu could not be aimed because the app's right stick (Camera) turned the port's camera
        // instead of the game's C-stick, with Heavenfall on. Every source that feeds the port's camera turn asks
        // Port::Yield::TurnsPortCamera, so with Heavenfall on none of them does.
        String controls = read("app_native/controls.cpp"), touch = read("app_native/touch.cpp");
        assertTrue(controls.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Stick, hook, g_set.cstick, Port::Yield::On())"));
        assertTrue(controls.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Drag, hook, g_set.cstick, Port::Yield::On())"));
        assertTrue(touch.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Drag, Port::Hooks::CameraTurnActive(), false, Port::Yield::On())"));
        // no other place adds to the port's camera turn
        assertEquals(1, count(controls, "out.cam_yaw = "));
        assertEquals(1, count(touch, "out.cam_yaw += "));
    }

    private static int count(String text, String part) {
        int n = 0;
        for (int at = text.indexOf(part); at >= 0; at = text.indexOf(part, at + 1)) n++;
        return n;
    }

    @Test
    public void theGamesCirclePadProOptionIsForcedOnByTheHookWithHeavenfall() throws Exception {
        // Catches B187's second half: the C-stick reaches the game only through its extra pad, which it starts only with its
        // Circle Pad Pro option on (off by default), so a player with it off lost the camera, the drag and the gyro once they
        // all became the C-stick. The hook on the button-layout read (0x2B0174) must be in all three tables the library is built
        // from, be a function start of the function table, answer through the table's functions, and ZL and ZR stay the app's.
        String hookPoints = read("mh4n/config/hooks.txt"), addresses = read("mh4n/config/port_addresses.txt");
        String hooks = read("mh4n/port/src/hooks.cpp"), functions = read("mh4n/config/functions.tsv");
        assertTrue(Pattern.compile("(?m)^0x002b0174 sGameControl::extraPadLayout\s").matcher(hookPoints).find());
        assertTrue(Pattern.compile("(?m)^0x002b0174 hook:sGameControl::extraPadLayout\s").matcher(addresses).find());
        assertTrue(hooks.contains("{0x002b0174, \"sGameControl::extraPadLayout\", ExtraPadLayout}"));
        assertTrue("0x002b0174 must start a function", Pattern.compile("(?m)^0x002b0174\t").matcher(functions).find());
        assertTrue(hooks.contains("Port::Yield::ExtraPadConfig(answer, yield)"));
        assertTrue(hooks.contains("Port::Yield::ExtraPadForced(answer, yield)"));
        String main = read("app_native/android_main.cpp");
        int host = main.indexOf("Port::Hooks::SetHostTriggers(in.zl, in.zr);");
        int mask = main.indexOf("in.zl = Port::Yield::TriggerToGame(in.zl, Port::Hooks::ExtraPadForced());");
        assertTrue("the port's own buttons see ZL and ZR before they are kept from the game", host > 0 && mask > host);
        assertTrue(main.contains("in.zr = Port::Yield::TriggerToGame(in.zr, Port::Hooks::ExtraPadForced());"));
    }

    @Test
    public void thePanelGreysTheRowsAndHidesTheCheatsPage() throws Exception {
        // Catches rows that stay live under Heavenfall (the menu's entries not going through yield_mark, the weapon tree's
        // Buttons list not), the Cheats page still shown, or the greyed row's text lost.
        String panel = read(PANEL);
        assertTrue(panel.contains("inner(r);\n                                  yield_mark(r, from);"));
        assertTrue(panel.contains("yield_mark(r, r.size() - 1);"));
        assertTrue(panel.contains("MENU_PAGE(\"mods/cheats\", \"Cheats\", \"mods\", 20, []() { return !heavenfall_yields(); }"));
        String inc = read("app_native/settings_yield.inc");
        assertTrue(inc.contains("\"Heavenfall sets this: \", \"Esto lo ajusta Heavenfall: \""));
        assertTrue(inc.contains("r.enabled = false"));
        assertTrue(inc.contains("bool heavenfall_yields() { return Port::Yield::On(); }"));
    }

    @Test
    public void theWarningAboutClashesIsGone() throws Exception {
        // Catches the old warning ("keep cheats off; FPS, aspect and single-screen options can clash") still shown to a player
        // whose cheats are hidden and whose clashing rows are greyed.
        String panel = read(PANEL), locale = read("app_native/settings_locale.h");
        for (String text : new String[] {panel, locale}) {
            assertFalse(text.contains("Keep the app's cheats off with it"));
            assertFalse(text.contains("can clash with the port's"));
            assertFalse(text.contains("Deja apagados los trucos de la app con él"));
        }
        assertTrue(locale.contains("The app's Cheats page is hidden and its cheat codes do not run while the mod is on."));
    }

    @Test
    public void theLockOnRingHasItsOwnSwitchOnByDefaultAndNeverGreyed() throws Exception {
        // Catches the ring switch missing, off at first, not read where the ring is drawn, greyed by the table (the player:
        // "un interruptor ... para el Lock-on ring solo"), or placed away from Lock-on.
        String panel = read(PANEL);
        assertTrue(panel.contains("bool lock_on_ring = true;"));
        assertTrue(panel.contains("app_setting_bool(\"Controls\", \"LockOnRing\", true)"));
        assertTrue(panel.contains("app_setting_set(\"Controls\", \"LockOnRing\""));
        Matcher after = Pattern.compile("add_bool\\(r, \"lock_on\", \"Lock-on\", &s\\.draft\\.lock_on, \"LockOn\"\\);[^\\n]*\\n"
                + "(?:\\s*//[^\\n]*\\n)*\\s*add_bool\\(r, \"lock_on\\.ring\", \"Lock-on ring\", &s\\.draft\\.lock_on_ring, \"LockOnRing\"\\);")
                .matcher(panel);
        assertTrue("the ring's row is right after Lock-on", after.find());
        assertTrue(read("app_native/settings_locale.h").contains("{\"Lock-on ring\", \"Anillo de fijar objetivo\"}"));
        String touch = read("app_native/touch.cpp");
        Matcher hint = Pattern.compile("void target_hint\\([^)]*\\) \\{\\s*if \\(!lock_on_ring_shown\\(\\)[^\\n]*return;").matcher(touch);
        assertTrue("target_hint returns early when the ring is off", hint.find());
        assertTrue(touch.contains("app_setting_bool(\"Controls\", \"LockOnRing\", true)"));
        for (Entry e : table()) {
            assertNotEquals("LockOnRing", e.row);
            assertNotEquals("LockOn", e.row);
        }
    }

    @Test
    public void theSharedLogKnowsHeavenfallsReleaseCertificate() throws Exception {
        // Catches B174: the log calling every official Heavenfall APK "not an official build" because the constant was
        // upstream's key's. 571d5912... is the certificate of the v1.0.1 Heavenfall-android.apk (apksigner).
        String diag = read("android/app/src/main/java/com/mh4u/port/Diag.java");
        Matcher m = Pattern.compile("OFFICIAL_CERT = \"([0-9a-f]+)\"").matcher(diag);
        assertTrue(m.find());
        assertEquals("571d5912cff77a2be1ed5f419d20906e4a2af7a2a92e7d3a64fce7463d2281fa", m.group(1));
        assertEquals(64, m.group(1).length());
        assertFalse("upstream's key must not be the official one", diag.contains("8de88d5c5cf89397845ad893b5aab7e7966474ecfd66db757838c32a137cc403\";"));
        assertFalse(m.find());
    }

    @Test
    public void theDiscordDialogSaysItIsTheOriginalProjects() throws Exception {
        // Catches the header's Discord button saying "the community's Discord" while the invite is upstream's: a Heavenfall
        // player would take it for Heavenfall's own.
        String panel = read(PANEL), locale = read("app_native/settings_locale.h");
        assertTrue(panel.contains("\"Open the Discord of the original 4u-native?\""));
        assertFalse(panel.contains("\"Open the community's Discord?\""));
        assertTrue(panel.contains("It is the original project's community, not Heavenfall's."));
        assertTrue(locale.contains("Es la comunidad del proyecto original, no la de Heavenfall."));
        assertTrue(locale.contains("{\"Open the Discord of the original 4u-native?\""));
    }
}
