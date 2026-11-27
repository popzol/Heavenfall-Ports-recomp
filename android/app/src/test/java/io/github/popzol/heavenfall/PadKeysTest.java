package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** A controller's keys on the app's screens (A22): A presses, B goes back, the first focus lands on something usable. */
public class PadKeysTest {
    @Test
    public void aConfirmsAndBGoesBack() {
        // Catches a pad whose A does nothing on a focused button, or whose B does not leave a page (the keys are
        // Android's KEYCODE_BUTTON_A = 96 and KEYCODE_BUTTON_B = 97).
        assertEquals(PadKeys.Press.CONFIRM, PadKeys.press(96));
        assertEquals(PadKeys.Press.BACK, PadKeys.press(97));
    }

    @Test
    public void otherKeysAreLeftToAndroid() {
        // Catches a key the screens swallow that Android's focus system needs: the D-pad (19 to 22), Enter (66),
        // Space (62), Tab (61), the other face buttons (X 99, Y 100) and START (108).
        for (int key : new int[] {19, 20, 21, 22, 23, 66, 62, 61, 99, 100, 108, 4}) {
            assertEquals("key " + key, PadKeys.Press.NONE, PadKeys.press(key));
        }
    }

    @Test
    public void theFirstFocusIsTheFirstButtonThatCanBePressed() {
        // Catches a first focus on a button that is hidden or dimmed (nothing would show a ring, and A would do
        // nothing), or no focus at all while a usable button exists.
        assertEquals(0, PadKeys.firstFocus(new boolean[] {true, true}, new boolean[] {true, true}));
        assertEquals(1, PadKeys.firstFocus(new boolean[] {false, true, true}, new boolean[] {true, true, true}));
        assertEquals(2, PadKeys.firstFocus(new boolean[] {true, true, true}, new boolean[] {false, false, true}));
        assertEquals(-1, PadKeys.firstFocus(new boolean[] {true, false}, new boolean[] {false, true}));
        assertEquals(-1, PadKeys.firstFocus(new boolean[0], new boolean[0]));
    }

    @Test
    public void theFocusStaysWhenItsButtonIsStillUsable() {
        // Catches a focus pulled back to the first button on every redraw (a player on the third button would lose
        // their place whenever the progress changed).
        assertTrue(PadKeys.keepFocus(true, true));
        assertTrue(!PadKeys.keepFocus(false, true));
        assertTrue(!PadKeys.keepFocus(true, false));
    }
}
