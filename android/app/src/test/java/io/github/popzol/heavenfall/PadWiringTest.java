package io.github.popzol.heavenfall;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/**
 * Where the controller work (A22) meets files a JVM test cannot run: the native options page and its Spanish words, the
 * game activity's Bluetooth call, the chat's button, and the screens' key handling. Each check reads the source of the
 * other side, so a rename or a revert on one side shows here.
 */
public class PadWiringTest {
    private static String read(String relative) throws IOException {
        File dir = new File("").getAbsoluteFile();
        for (int i = 0; i < 6 && dir != null; i++, dir = dir.getParentFile()) {
            if (new File(dir, "app_native/content.h").isFile()) {
                return new String(Files.readAllBytes(new File(dir, relative).toPath()), StandardCharsets.UTF_8);
            }
        }
        throw new IllegalStateException("the repository's root was not found");
    }

    private static final String JAVA = "android/app/src/main/java/";

    private static String connectRows() throws IOException {
        String panel = read("app_native/settings_panel.cpp");
        int row = panel.indexOf("void rows_controls_pad_05");
        assertTrue(row > 0);
        return panel.substring(row, panel.indexOf("MENU_ENTRY(\"controls/pad\", 5,", row));
    }

    @Test
    public void connectAControllerOpensTheBluetoothSettingsThroughTheGameActivity() throws Exception {
        // Catches the row calling a method the activity does not have (the call would do nothing), a Bluetooth
        // permission asked for a page that needs none, or the intent changed to one that does.
        assertTrue(read("app_native/padmap.cpp").contains("GetStaticMethodID(cls, \"openBluetoothSettings\", \"()V\")"));
        String game = read(JAVA + "com/mh4u/port/GameActivity.java");
        assertTrue(game.contains("public static void openBluetoothSettings()"));
        assertTrue(game.contains("Settings.ACTION_BLUETOOTH_SETTINGS"));
        String manifest = read("android/app/src/main/AndroidManifest.xml");
        assertFalse("opening the settings needs no permission",
                Pattern.compile("uses-permission[^>]*android\\.permission\\.BLUETOOTH").matcher(manifest).find());
        String rows = connectRows();
        assertTrue("the row is on the Controller page, on Android only",
                rows.contains("#ifdef __ANDROID__") && rows.contains("padmap_open_bluetooth()") && rows.contains("\"pad.connect\""));
        assertTrue("the connected ones are listed with how they are read", rows.contains("padmap_read(ids[i])"));
    }

    @Test
    public void theNewPageWordsHaveTheirSpanish() throws Exception {
        // Catches a row of the Controller page shown in English to a Spanish player.
        String rows = connectRows();
        String locale = read("app_native/settings_locale.h");
        for (String text : new String[] {"Connect a controller", "Connected now", "No controller connected", "Mapped by you",
                "Mapped by you, in use", "Recognised", "Recognised, in use", "Not recognised: map it",
                "Opens Android's Bluetooth settings: put the controller in pairing mode and choose it there, then come back.",
                "Press each of the 3DS's buttons on it, one by one. From then on it is read that way."}) {
            assertTrue("the page does not use: " + text, rows.contains("\"" + text + "\""));
            assertTrue("no Spanish for: " + text, locale.contains("{\"" + text + "\""));
        }
    }

    @Test
    public void theChatButtonHidesWithTheTouchControlsWhenAControllerHidesThem() throws Exception {
        // Catches the chat's button staying on the screen, taking taps, with a controller connected (the touch controls
        // gone but for the gear): the button's own rule was "the controls or the gear are shown", and the gear stays.
        assertTrue(read("app_native/chat_app.cpp")
                .contains("o.controls_shown = []() { return touch_controls_shown() && !touch_pad_hidden(); };"));
        assertTrue(read("app_native/touch.h").contains("bool touch_pad_hidden();"));
        String touch = read("app_native/touch.cpp");
        assertTrue(touch.contains("bool touch_pad_hidden() { return g_s.pad_hidden; }"));
        // and the rule that sets it is still the Auto one: the touch controls hide only in Auto with a controller
        assertTrue(touch.contains("s.pad_hidden = !s.edit && !s.user_hidden && g_set.controls == TOUCH_AUTO && controller;"));
    }

    @Test
    public void everyScreenOfTheAppTakesAPadAndEveryButtonShowsItsFocus() throws Exception {
        // Catches a screen added without the base class that turns A and B into a press and a way back, a button whose
        // plate hides Android's focus ring (the player would not see where the pad is), and a notice A cannot press.
        for (String screen : new String[] {"HomeActivity", "MoreActivity", "AssistantActivity", "OptionalGameActivity"}) {
            String source = read(JAVA + "io/github/popzol/heavenfall/app/" + screen + ".java");
            assertTrue(screen, source.contains("extends ScreenActivity"));
        }
        String base = read(JAVA + "io/github/popzol/heavenfall/app/ScreenActivity.java");
        assertTrue(base.contains("PadKeys.press(event.getKeyCode())") && base.contains("boolean onPadBack()"));
        assertTrue("A presses once for a key press, not once for every repeat", base.contains("getRepeatCount() == 0"));
        assertTrue("Home has nowhere to go back to",
                Pattern.compile("boolean onPadBack\\(\\) \\{\\s*return true;").matcher(
                        read(JAVA + "io/github/popzol/heavenfall/app/HomeActivity.java")).find());
        String look = read(JAVA + "com/mh4u/port/Look.java");
        assertTrue(look.contains("android.R.attr.state_focused") && look.contains("b.setBackground(buttonBackground(c));"));
        assertTrue(look.contains("KeyEvent.KEYCODE_BUTTON_A") && look.contains("KeyEvent.KEYCODE_BUTTON_B"));
    }

    @Test
    public void homeAndMoreCallTheOneFunctionTheOptionsStartWillReplace() throws Exception {
        // Catches More's Controllers entry growing its own way to the options (A15 / A16 point one function at the
        // options-only start), and Home's line coming from anywhere but the connected controllers.
        String more = read(JAVA + "io/github/popzol/heavenfall/app/MoreActivity.java");
        Matcher m = Pattern.compile("case OPEN_CONTROLLERS:\\s*Actions\\.openControllerOptions\\(this\\);").matcher(more);
        assertTrue(m.find());
        assertTrue(read(JAVA + "io/github/popzol/heavenfall/app/Actions.java").contains("static void openControllerOptions(Activity a)"));
        assertTrue(read(JAVA + "io/github/popzol/heavenfall/app/HomeActivity.java").contains("PadDevices.homeLine(ConnectedPads.names())"));
    }

    @Test
    public void everyReadOfTheRightStickAndTheTriggersGoesThroughTheControllersLayout() throws Exception {
        // Catches B305: a generic pad whose right stick is on Z / RZ, which SDL's map calls the triggers, turned no camera and
        // pressed ZL and ZR. The right stick and the triggers are read through right_stick / trigger_axis (the pair the pad
        // showed to be the stick, pad_layout.h) and nowhere straight from SDL; a joystick SDL has no map for gets one by its
        // axes (Android only).
        String controls = read("app_native/controls.cpp");
        assertTrue(controls.contains("#include \"pad_layout.h\""));
        assertTrue(controls.contains("right = add(right, right_stick(pad));"));
        assertFalse("the right stick read straight from SDL",
                Pattern.compile("stick\\(pad, SDL_GAMEPAD_AXIS_RIGHTX").matcher(controls).find());
        Matcher direct = Pattern.compile("SDL_GetGamepadAxis\\([^;]*TRIGGER").matcher(controls);
        int found = 0;
        while (direct.find()) found++;
        assertTrue("only trigger_axis reads a trigger from SDL (one line)", found == 1);
        assertTrue(controls.contains("if (pad) layout_feed(*p);"));
        assertTrue(controls.contains("bind_axes(g_pads.back());"));
        assertTrue(Pattern.compile("#ifdef __ANDROID__[^#]*padmap_auto\\(id\\)").matcher(controls).find());
        assertTrue(read("app_native/padmap.h").contains("bool padmap_auto(SDL_JoystickID id);"));
    }
}
