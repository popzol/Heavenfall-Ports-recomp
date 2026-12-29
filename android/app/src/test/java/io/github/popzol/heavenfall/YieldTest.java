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

    // The text from `start` to `end` (both must be there, in that order)
    private static String between(String text, String start, String end) {
        int a = text.indexOf(start), b = a < 0 ? -1 : text.indexOf(end, a);
        assertTrue(start, a >= 0 && b > a);
        return text.substring(a, b);
    }

    private static final String TABLE = "mh4n/port/src/yield_table.h";
    private static final String PANEL = "app_native/settings_panel.cpp";

    /** The settings the player named: HUD size, damage numbers, monsters on the map, the weapon tree button, hold to gather,
     *  gather everything, Palico's send-all, flexible cancel, sharpen cancel, rewards without limit, skip the quest's end, field
     *  of view. */
    private static final Set<String> NAMED = new HashSet<>(Arrays.asList(
            "hud_size", "damage_numbers", "monsters_on_map", "weapon_tree", "qol_hold_gather", "gather_all",
            "rewards_send_all", "qol_flex_cancel", "qol_sharpen_cancel", "qol_rewards_no_limit", "skip_end", "fov"));

    /** 4u-native 1.0.2.6's features that Heavenfall's own code does (the user's decision): Skip scenes with A, Eat and drink
     *  faster, Caravan quests in the Gathering Hall, and the Monster health page's five factors. */
    private static final Set<String> INTERNAL = new HashSet<>(Arrays.asList(
            "event_skip", "eat_fast", "village_in_hub", "monster_hp_1", "monster_hp_2", "monster_hp_3", "monster_hp_4",
            "monster_hp_village"));

    /** The table's keys the app's own controls read (mh4u-app.ini), not the hooks: none since the Camera choice. */
    private static final Set<String> APP_KEYS = new HashSet<>();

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
                + read("mh4n/port/src/weapon_tree.cpp") + read("mh4n/port/src/online.cpp");
    }

    @Test
    public void theTableHoldsTheTwelveSettingsThePlayerNamedAndTheInternalOnesOfFourUNativeOneZeroTwoSix() throws Exception {
        // Catches a row dropped from the table (the app's setting would keep acting beside Heavenfall's), or one added that the
        // player did not name (the frame rate, bloom, 3D... stop acting for a player with Heavenfall), or one of 1.0.2.6's
        // features that Heavenfall does itself (Skip scenes, Eat and drink faster, the Caravan in the Hall, Monster health)
        // missing, or Sync small monsters (the app's own) in.
        Set<String> keys = new HashSet<>();
        for (Entry e : table()) assertTrue("a key twice: " + e.key, keys.add(e.key));
        Set<String> wanted = new HashSet<>(NAMED);
        wanted.addAll(INTERNAL);
        assertEquals(wanted, keys);
        assertFalse(keys.contains("sync_small_monsters"));
        for (String kept : KEPT) assertFalse(kept + " must stay the app's", keys.contains(kept));
    }

    @Test
    public void everyKeyIsOneTheHooksTakeAndEveryRowOneThePanelHas() throws Exception {
        // Catches a key the hooks no longer read (a rename: the neutral value would go nowhere) and a panel row that lost
        // its key (it would not be greyed).
        String hooks = hooksSources(), panel = panelSources(), live = read("app_native/game_options.cpp");
        for (Entry e : table()) {
            if (e.key.startsWith("monster_hp_")) {  // (online.cpp builds the four names from "monster_hp_" and a digit)
                assertTrue(e.key, hooks.contains("\"monster_hp_\"") && hooks.contains("\"monster_hp_village\""));
                assertTrue(e.row, panel.contains("\"" + e.row + "\"") || panel.contains("\"monster_hp_\""));
                assertTrue(e.key, live.contains("\"" + e.key + "\""));
                continue;
            }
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
    public void theCameraChoiceIsARowOfThePanelWithItsSpeedAndInverts() throws Exception {
        // Catches the Camera choice hidden again (a row of the table is left out of the panel), its two values not named in
        // both languages, its speed and invert rows greyed under Port's, or the choice only in Controls > Controller, where a
        // player on the touch controls (whose drag it turns too) never looks: it is on Controls' own page, with Camera speed.
        for (Entry e : table()) assertFalse(e.row.equals("RightStick") || e.key.equals("RightStick"));
        for (String[] f : followers()) assertFalse(f[0].equals("StickSpeed") || f[0].equals("InvertX") || f[0].equals("InvertY"));
        String panel = read(PANEL), locale = read("app_native/settings_locale.h");
        String choice = "add_choice(r, \"camera.choice\", \"Camera\", s.draft.right_stick, {tr(\"Port's\"), tr(\"Game's (Better Camera)\")},";
        String controls = between(panel, "void rows_controls_50(", "MENU_ENTRY(\"controls\", 50,");
        String controller = between(panel, "void rows_controls_pad_40(", "MENU_ENTRY(\"controls/pad\", 40,");
        assertTrue(controls.contains(choice));
        assertTrue(controls.indexOf(choice) < controls.indexOf("\"touch.camera\""));
        assertFalse(controller.contains("\"RightStick\""));
        assertTrue(between(panel, "void reset_controls_50(", "MENU_ENTRY(\"controls\", 50,").contains("right_stick"));
        assertTrue(locale.contains("{\"Port's\", \"Del port\"},"));
        assertTrue(locale.contains("{\"Game's (Better Camera)\", \"Del juego (Cámara mejorada)\"},"));
        assertTrue(panel.contains("const bool turn = c.right_stick == 0;"));
    }

    @Test
    public void neutralValuesAreOffOrTheGamesOwnSize() throws Exception {
        // Catches a neutral value that would turn a feature on (the app's setting acting through the table) or a size that is
        // not the game's.
        for (Entry e : table()) {
            boolean size = e.key.equals("hud_size") || e.key.equals("fov");
            if (e.key.equals("hud_size")) assertEquals("100", e.neutral);
            else if (e.key.equals("fov")) assertEquals("1", e.neutral);
            else if (e.key.startsWith("monster_hp_")) assertEquals("the game's own health", "1.00", e.neutral);
            else assertEquals(e.key, "off", e.neutral);
            assertTrue(size || e.neutral.equals("off") || e.key.startsWith("monster_hp_"));
        }
    }

    @Test
    public void everyPlaceIsInBothLanguagesAndNamesWhereHeavenfallSetsIt() throws Exception {
        // Catches a row greyed with a place in one language only, or a place that does not lead to Heavenfall's setting.
        for (Entry e : table()) {
            assertNotEquals(e.key, e.en, e.es);
            if (e.key.startsWith("monster_hp_")) {
                // (no row of Mod Settings: Heavenfall's difficulty engine sets the health)
                assertTrue(e.en, e.en.contains("difficulty engine"));
                assertTrue(e.es, e.es.contains("motor de dificultad"));
            } else if (e.key.equals("hud_size")) {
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
        // Catches B187 (the Radial Menu could not be aimed: the stick turned the port's camera, never the game's C-stick) and
        // its reverse (a player's report on 1.1.1: with every source the C-stick, the port's snappier turn was gone). Every
        // source that feeds the port's camera turn asks Port::Yield::TurnsPortCamera with the player's Camera choice and
        // whether the stick reaches the game now (L held, a menu), using the current buttons before consuming motion.
        String controls = read("app_native/controls.cpp"), touch = read("app_native/touch.cpp"),
                pad = read("app_native/heavenfall_pad.h"), live = read("app_native/heavenfall_modset_live.cpp");
        assertTrue(controls.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Stick, hook, g_set.cstick, Port::Yield::On(), to_game)"));
        assertTrue(controls.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Drag, hook, g_set.cstick, Port::Yield::On(), to_game)"));
        assertTrue(touch.contains("Port::Yield::TurnsPortCamera(Port::Yield::Source::Drag, Port::Hooks::CameraTurnActive(), controls_camera_cstick(),\n"
                + "                                         Port::Yield::On(), to_game)"));
        assertTrue(touch.contains("StickToGameNow(g_game.menu == 1, ((b | s.held | controls_buttons()) & BTN_L) != 0,"));
        // The current L must decide before mouse_camera consumes its one-shot delta.
        int route = controls.indexOf("StickToGameNow(game_menu, ((out.buttons | ui_buttons) & mh4n::kPadL) != 0,");
        assertTrue(route > controls.indexOf("item_wheel_input(key || padb"));
        assertTrue(controls.indexOf("mouse_camera(turn_drag, dt, out)") > route);
        assertFalse(pad.contains("SetStickToGame"));
        assertTrue(live.contains("int live_wheel_enabled() {"));
        assertTrue(live.contains("wheel_on = wheel_enabled(g_rows, live.zone.data(), live.character && box[kMailboxWheelAt] == 1, switch_on);"));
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
        // B907: the PC program did not have the rule, so its right stick turned the camera with the Radial Menu open. Both
        // programs give the pad to it, once, right after the port's own buttons have seen ZL and ZR
        for (String program : new String[] {"app_native/android_main.cpp", "app_native/pc/pc_main.cpp"}) {
            String main = read(program);
            assertTrue(program, Pattern.compile("Port::Hooks::SetHostTriggers\\(in\\.zl, in\\.zr\\);\\s*hf_pad_to_game\\(in, game_menu\\);")
                    .matcher(main).find());
            assertEquals(program, 1, count(main, "hf_pad_to_game("));
            int menu = main.indexOf("const bool game_menu = Port::Hooks::CurrentGameState().menu == 1;");
            assertTrue(program, menu > 0 && main.indexOf(", ui.buttons, game_menu);") > menu);
        }
        String pad = read("app_native/heavenfall_pad.h");
        int menu = pad.indexOf("hf_pad_to_game(mh4n::InputState& in, bool game_menu)");
        int mask = pad.indexOf(
                "in.zl = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZL, in.zl, Port::Hooks::ExtraPadForced(), game_menu);");
        // (ZL reaches the game in its menus: Layered Gear's owned plate; yield_test.cpp checks the rule)
        assertTrue("ZL's rule is given whether a game menu has the buttons", menu > 0 && mask > menu);
        // (ZR reaches the game: Heavenfall's item wheel takes L + ZR)
        assertTrue(pad.contains(
                "in.zr = Port::Yield::TriggerToGame(Port::Yield::Trigger::ZR, in.zr, Port::Hooks::ExtraPadForced(), game_menu);"));
    }

    @Test
    public void thePanelLeavesTheRowsOutAndHidesTheCheatsPage() throws Exception {
        // The app works only with Heavenfall: its rows that Heavenfall sets are gone (they were greyed, pointing to places a
        // player without Heavenfall's Cheats or quality-of-life switch never had). Catches a row left in (the menu's entries
        // not going through yield_drop, the weapon tree's Buttons list not), a header or a page left empty, the Cheats page
        // still shown.
        String panel = read(PANEL);
        assertTrue(panel.contains("inner(r);\n                                  yield_drop(r, from);"));
        assertTrue(panel.contains("yield_drop(r, r.size() - 1);"));
        assertTrue(panel.contains("drop_empty_headers(r);  // (heavenfall: a header whose rows were all Heavenfall's)"));
        assertTrue(panel.contains("if (id == e.page && entry_shown(e) && entry_has_rows(e)) return true;"));
        assertTrue(panel.contains("MENU_PAGE(\"mods/cheats\", \"Cheats\", \"mods\", 20, []() { return !heavenfall_yields(); }"));
        String inc = read("app_native/settings_yield.inc");
        // (B234: the rows of the app's features that go with Heavenfall, the Town actions' binding, leave too)
        assertTrue(inc.contains("!(Port::Yield::FindRow(r.key.c_str()) || Port::Yield::Gone(r.key.c_str()))"));
        assertTrue(inc.contains("rows.erase("));
        assertFalse("no row is greyed any more", inc.contains("Heavenfall sets this: "));
        assertTrue(inc.contains("bool heavenfall_yields() { return Port::Yield::On(); }"));
    }

    @Test
    public void the1026FeaturesHeavenfallDoesItselfAreGoneAndSmallMonstersAreOffByDefault() throws Exception {
        // 4u-native 1.0.2.6 (the user's decisions). Catches: the app's monster health writing the difficulty table, or the hall
        // host sending its message, with Heavenfall's difficulty engine on; an old eating cheat turning Eat and drink faster
        // on beside Heavenfall's; Sync small monsters on by default (every default of it: the native one, the draft, Reset),
        // or a default it would still be on through; the Monster health page or the Caravan's row left in the panel.
        String online = read("mh4n/port/src/online.cpp"), main = read("app_native/android_main.cpp"), panel = read(PANEL);
        assertTrue(online.contains("Port::Yield::MonsterHealthActs(Port::Yield::On())"));
        assertTrue(online.contains("Port::Yield::HostHealthMessages(Port::Yield::On())"));
        assertTrue(online.contains("bool sync_small = false;"));
        assertFalse(online.contains("sync_small = true"));
        assertTrue(panel.contains("d.sync_small_monsters = \"off\";"));
        assertFalse(panel.contains("d.sync_small_monsters = \"on\""));
        assertTrue(main.contains("Port::Yield::EatFastCarried(heavenfall_mod, eat_fast)"));
        assertFalse(main.contains("if (!eat_fast.empty()) game_option_set(\"eat_fast\", eat_fast);"));
        // the rows stay in the source (the panel's entries go through yield_drop, the table lists their keys)
        for (String key : new String[] {"event_skip", "eat_fast", "village_in_hub", "monster_hp_village"}) {
            assertTrue(key, panel.contains("\"" + key + "\""));
        }
    }

    @Test
    public void eachStartTurnsWhatHeavenfallSetsOffAndTheKickIsGone() throws Exception {
        // Catches a value a player had set before staying on, unseen, in the files (the rows are gone), the app's own kick
        // still hooked (it took ZR, so Heavenfall's item wheel's trigger ZR did nothing), the touch controls' ZR button still
        // the kick, the weapon tree's button still offered, or the HUD map part offered as the app's own map.
        String first = read("app_native/first_run.cpp"), hooks = read("mh4n/port/src/hooks.cpp");
        assertTrue(first.contains("lines = Port::Yield::NeutralIni(lines, &neutral);"));
        assertTrue(first.contains("for (const std::string& line : Port::Yield::NeutralIni({}, &unused)) ini << line << \"\\n\";"));
        // (the Camera choice: once, the stick back to the port's turn that 1.1.0 and 1.1.1 overwrote at every start)
        assertTrue(first.contains("if (!app_setting(\"Controls\", \"CameraChoice\").empty()) return;"));
        assertTrue(first.contains("app_setting_set(\"Controls\", \"RightStick\", \"camera\");"));
        assertFalse(first.contains("{\"kick\", \"ZR\"}"));
        assertFalse(hooks.contains("kick_button"));
        assertFalse(hooks.contains("ACTION_KICK"));
        assertTrue(hooks.contains("bool supply_box_wait = true;"));
        String touch = read("app_native/touch.cpp");
        assertTrue(touch.contains("{\"zr\", \"ZR\", I_LETTER, \"ZR\", BTN_ZR, true, .075f, .78f, .045f},"));
        assertTrue(touch.contains("if (i == C_TREE) return false;"));
        // (the HUD map part: offered again as Heavenfall's HUD Layout minimap, theMapPieceIsHeavenfallsHudLayoutMinimap)
        assertTrue(touch.contains("if (k == HP_MAP) return hl_map();"));
        assertFalse(read(PANEL).contains("add_button(r, \"kick\""));
    }

    @Test
    public void theMapPieceIsHeavenfallsHudLayoutMinimap() throws Exception {
        // Catches the HUD editor's map piece moving the app's own map again (hud_map, which every start puts back at 0 0:
        // the move lost, two places for one map), the piece offered with a set that takes no requests or out of a quest,
        // drawn where the app's fixed box says rather than where the game draws HUD Layout's minimap, a size control
        // that still sizes the app's own map, and Cancel not putting HUD Layout's choice back.
        String touch = read("app_native/touch.cpp");
        assertTrue(touch.contains("bool hl_map() { return Port::Yield::On() && hfms::live_hud_layout().now.shown; }"));
        assertTrue(touch.contains("if (k == HP_MAP && hl_map()) return hl_map_rect(p);  // heavenfall"));
        assertTrue(touch.contains("if (k == HP_MAP && hl_map()) {  // heavenfall: HUD Layout's move"));
        assertTrue(touch.contains("if (!keep && s.hl_opened && !hl_same(hl_current(), s.hl_open)) hl_ask(s.hl_open);"));
        assertTrue(touch.contains("if (k == HP_MAP && Port::Yield::On()) v = map;"));
        assertTrue(touch.contains("if (k == HP_MAP && hl_map()) {\n        const hfms::HudLayout l = hfms::live_hud_layout();"));
        assertFalse("every size control goes through part_size_set", touch.contains("hud_size_set(s, part,"));
        assertFalse(touch.contains("hud_size_set(s, c - ZONE_SEL"));
        assertFalse(touch.contains("hud_size_set(s, target - ZONE_SEL"));
        assertEquals("- / +, the pinch, the wheel", 3, touch.split("part_size_set\\(s, ", -1).length - 1);
        String live = read("app_native/heavenfall_modset_live.cpp");
        assertTrue(live.contains("g_frames.hud_request = rows.hud_request;"));
        assertTrue(live.contains("if (g_hud_pending && now.applied == g_hud_serial) g_hud_pending = false;"));
        assertTrue(read(TABLE).contains("{\"hud_map\", \"0 0\"}"));  // (the app's own move of the map stays none)
    }

    @Test
    public void hideItemBarTakesTheTouchItemBarAway() throws Exception {
        // Catches Heavenfall's Hide Item Bar (L) on while the touch controls still offer the item bar (its zone, its arrows,
        // its taps and swipes): the option is for a controller, L shows the bar.
        String touch = read("app_native/touch.cpp");
        assertTrue(touch.contains("bool item_bar_touch_off() { return hfms::live_acting_place(\"item_bar_hide\") == 1; }"));
        assertTrue(touch.contains("if (menu || g_game.item_bar_shown == 0 || item_bar_touch_off()) return r;"));
        assertTrue(touch.contains("g_game.item_bar_shown == 1 && !item_bar_touch_off(); }"));
        assertTrue(touch.contains("if (g_s.edit || g_game.item_bar_shown == 0 || item_bar_touch_off()) return;"));
        assertEquals("both arrows", 2, touch.split("!item_bar_touch_off\\(\\)\\)\\);", -1).length - 1);
        String live = read("app_native/heavenfall_modset_live.cpp");
        assertTrue(live.contains("int live_acting_place(const std::string& id) {"));
        assertTrue(live.contains("g_switches = hfopt::read(hfopt::options_path());"));
    }

    @Test
    public void theInstalledHudSizeTheEffectsHelpAndTheTargetIconsTap() throws Exception {
        // Catches the item bar's touch zone at the 100 % size under a smaller HUD variant until a target face is drawn, the
        // Effects help not saying it takes Heavenfall's Honing Glow too, and a tap on the target camera's icon targeting
        // nothing (the 3DS's touch screen targets with it).
        assertTrue(read("app_native/android_main.cpp").contains(
                "Port::Hooks::SetModHudSize(hfopt::variant_hud_size(hfopt::installed_variant_now()) / 100.0f);"));
        String hooks = read("mh4n/port/src/hooks.cpp");
        assertTrue(hooks.contains("mod_hud_size = mod_hud_size_installed;"));
        assertTrue(hooks.contains("void SetModHudSize(float size) {"));
        String panel = read(PANEL);
        assertTrue(panel.contains("Heavenfall's Honing Glow. It applies at once."));
        assertTrue(panel.contains("el Brillo de perfeccionamiento de Heavenfall. Se aplica al momento."));
        String touch = read("app_native/touch.cpp");
        assertTrue(touch.contains("f->on_target = target_zone(s.menu).in(x, y);"));
        Matcher tap = Pattern.compile("if \\(f->kind == F_CAMERA && f->on_target && tap && !cancel && !s\\.menu\\) \\{\\s*"
                + "Port::Hooks::TapTargetCamera\\(\\);").matcher(touch);
        assertTrue("a tap on the icon calls TapTargetCamera", tap.find());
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
