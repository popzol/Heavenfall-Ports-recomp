package io.github.popzol.heavenfall;

import java.util.List;
import java.util.Locale;

/**
 * Which of Android's input devices are controllers, as the game counts them (the same rule as the native side's
 * {@code padmap.cpp}: a gamepad or a joystick the player holds, not the phone's own keys, a virtual device, a keypad),
 * and the line Home shows for them. Pure logic: {@code ConnectedPads} reads the devices.
 */
public final class PadDevices {
    /** InputDevice.SOURCE_GAMEPAD and SOURCE_JOYSTICK (each is a class bit and a source bit together). */
    public static final int SOURCE_GAMEPAD = 0x00000401, SOURCE_JOYSTICK = 0x01000010;

    /** Names that are never controllers, though Android lists them: the list of {@code padmap.cpp}'s {@code not_pads}. */
    public static final String[] NOT_CONTROLLERS = {"qwerty", "virtual", "uinput", "gpio", "keypad", "consumer control"};

    private PadDevices() {
    }

    public static boolean isController(int sources, boolean virtual, boolean external, String name) {
        if (virtual || !external) return false;
        if ((sources & SOURCE_GAMEPAD) != SOURCE_GAMEPAD && (sources & SOURCE_JOYSTICK) != SOURCE_JOYSTICK) return false;
        String lower = name == null ? "" : name.toLowerCase(Locale.ROOT);
        for (String skip : NOT_CONTROLLERS) {
            if (lower.contains(skip)) return false;
        }
        return true;
    }

    /** More > Controllers: the controllers connected now, as the notice says them ("Connected now: ..."); null when none. */
    public static Text connectedLine(List<String> names) {
        return names.isEmpty() ? null : new Text("hf_pad_connected", String.join(", ", names));
    }

    /** Home's line for the controllers connected now ("Controller: <name>"); null when there is none. */
    public static Text homeLine(List<String> names) {
        if (names.isEmpty()) return null;
        if (names.size() == 1) return new Text("hf_home_pad", names.get(0));
        return new Text("hf_home_pads", String.join(", ", names));
    }
}
