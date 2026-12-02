package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/** Which of Android's input devices are controllers, and the line Home shows for them (A22). */
public class PadDevicesTest {
    private static String repo(String relative) throws IOException {
        File dir = new File("").getAbsoluteFile();
        for (int i = 0; i < 6 && dir != null; i++, dir = dir.getParentFile()) {
            if (new File(dir, "app_native/content.h").isFile()) {
                return new String(Files.readAllBytes(new File(dir, relative).toPath()), StandardCharsets.UTF_8);
            }
        }
        throw new IllegalStateException("the repository's root was not found");
    }

    private static final int GAMEPAD = 0x00000401, JOYSTICK = 0x01000010, KEYBOARD = 0x00000101, TOUCH = 0x00001002;

    @Test
    public void aGamepadOrAJoystickThatIsExternalIsAController() {
        // Catches a connected controller left off Home's line, and the phone's own keys, a virtual device, a touch
        // screen or a keyboard counted as one (the game reads them the same way: padmap.cpp, controls.cpp).
        assertTrue(PadDevices.isController(GAMEPAD, false, true, "Xbox Wireless Controller"));
        assertTrue(PadDevices.isController(GAMEPAD | JOYSTICK | KEYBOARD, false, true, "8BitDo Pro 2"));
        assertTrue(PadDevices.isController(JOYSTICK, false, true, "Generic joystick"));
        assertFalse(PadDevices.isController(GAMEPAD, true, true, "Virtual pad"));
        assertFalse(PadDevices.isController(GAMEPAD, false, false, "gpio-keys"));
        assertFalse(PadDevices.isController(KEYBOARD, false, true, "Bluetooth Keyboard"));
        assertFalse(PadDevices.isController(TOUCH, false, false, "touchscreen"));
    }

    @Test
    public void theInputReportNamesTheAxesByAndroidsNumbers() {
        // Catches a wrong number in the table (B305: a generic pad's right stick on Z / RZ and not RX / RY is told from the
        // input report's line alone): the numbers are MotionEvent's AXIS_X 0, AXIS_Z 11, AXIS_RX 12, AXIS_RZ 14, AXIS_HAT_X 15,
        // AXIS_LTRIGGER 17, AXIS_GAS 22, AXIS_BRAKE 23, AXIS_GENERIC_1 32.
        assertEquals("X Y Z RZ HAT_X HAT_Y", PadDevices.axisList(new int[] {0, 1, 11, 14, 15, 16}));
        assertEquals("X Y RX RY LTRIGGER RTRIGGER", PadDevices.axisList(new int[] {0, 1, 12, 13, 17, 18}));
        assertEquals("GAS BRAKE GENERIC_1 GENERIC_16 99", PadDevices.axisList(new int[] {22, 23, 32, 47, 99}));
        assertEquals("none", PadDevices.axisList(new int[0]));
        assertEquals("none", PadDevices.axisList(null));
    }

    @Test
    public void namesTheGameDoesNotCountAreLeftOut() throws Exception {
        // Catches this list drifting from the one in padmap.cpp (what the Map a controller page leaves out).
        for (String name : new String[] {"qwerty", "Virtual-Pad", "uinput-fpc", "gpio-keys", "Keypad", "Consumer Control"}) {
            assertFalse(name, PadDevices.isController(GAMEPAD, false, true, name));
        }
        String source = repo("app_native/padmap.cpp");
        Matcher m = Pattern.compile("not_pads\\[\\] = \\{([^}]*)\\}").matcher(source);
        assertTrue(m.find());
        List<String> game = new ArrayList<>();
        Matcher q = Pattern.compile("\"([^\"]+)\"").matcher(m.group(1));
        while (q.find()) game.add(q.group(1));
        assertEquals(game, Arrays.asList(PadDevices.NOT_CONTROLLERS));
    }

    @Test
    public void homeSaysNothingWithoutAControllerAndNamesThemWithOne() {
        // Catches a line shown with no controller, or one that hides which controller the game will read.
        assertNull(PadDevices.homeLine(Collections.<String>emptyList()));
        Text one = PadDevices.homeLine(Collections.singletonList("Xbox Wireless Controller"));
        assertEquals(new Text("hf_home_pad", "Xbox Wireless Controller"), one);
        Text two = PadDevices.homeLine(Arrays.asList("Pad A", "Pad B"));
        assertEquals(new Text("hf_home_pads", "Pad A, Pad B"), two);
    }

    @Test
    public void theLineIsInBothLanguages() {
        // Catches a key with a string in one language only (StringsTest checks the whole file; this names the keys).
        for (String file : new String[] {"values", "values-es"}) {
            String xml = Support.read("src/main/res/" + file + "/strings_heavenfall.xml");
            assertTrue(file, xml.contains("name=\"hf_home_pad\"") && xml.contains("name=\"hf_home_pads\""));
        }
    }
}
