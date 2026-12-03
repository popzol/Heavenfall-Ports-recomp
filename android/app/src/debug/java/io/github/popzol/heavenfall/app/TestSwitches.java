package io.github.popzol.heavenfall.app;

import android.content.Context;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Probe switches, in debug builds only (this class is not in a release build; {@link Networks#byHandForced} finds it
 * by name). One for now: the file {@code test_release/by_hand.txt} in the app's external files folder, with the word
 * {@code on} in it, makes the app's own update take the by-hand path (B367: no silent session, the job stops with
 * the refusal and Home offers Install the new version) on any phone, so a probe on a phone of another brand sees what
 * the players of the by-hand brands see. Any other content, or no file, leaves the phone's own rule.
 */
public final class TestSwitches {
    public static final String BY_HAND_FILE = "test_release/by_hand.txt";

    private TestSwitches() {
    }

    /** Whether the file asks for the by-hand path; read when the update's install begins. */
    public static boolean byHand(Context c) {
        File dir = c.getExternalFilesDir(null);
        if (dir == null) return false;
        File file = new File(dir, BY_HAND_FILE);
        if (!file.isFile()) return false;
        try {
            return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8).trim().equalsIgnoreCase("on");
        } catch (IOException e) {
            return false;
        }
    }
}
