package io.github.popzol.heavenfall;

/**
 * A controller on the app's own screens (Home, More, the assistant and the notices): A presses the button in focus, B
 * goes back, and the first focus lands on a button that can be pressed. The D-pad and the left stick move the focus
 * through Android's own focus system (the stick becomes D-pad keys in the framework's synthetic joystick handler), so
 * only A and B are handled here. Pure logic: the screens ({@code ScreenActivity}) and the notices ({@code Look}) ask.
 */
public final class PadKeys {
    /** Android's KEYCODE_BUTTON_A and KEYCODE_BUTTON_B (the bottom and the right face button of an Xbox-style pad). */
    public static final int BUTTON_A = 96, BUTTON_B = 97;

    public enum Press { NONE, CONFIRM, BACK }

    private PadKeys() {
    }

    /** What a key means on these screens; every other key is left to Android. */
    public static Press press(int keyCode) {
        if (keyCode == BUTTON_A) return Press.CONFIRM;
        if (keyCode == BUTTON_B) return Press.BACK;
        return Press.NONE;
    }

    /** The first button that is shown and can be pressed (the one that gets the focus), or -1 when there is none. */
    public static int firstFocus(boolean[] visible, boolean[] enabled) {
        for (int i = 0; i < visible.length && i < enabled.length; i++) {
            if (visible[i] && enabled[i]) return i;
        }
        return -1;
    }

    /** Whether the button that has the focus keeps it after a redraw: it is still shown and can still be pressed. */
    public static boolean keepFocus(boolean visible, boolean enabled) {
        return visible && enabled;
    }
}
