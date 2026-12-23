package io.github.popzol.heavenfall;

/**
 * Whether one of the player's songs is being made in this process. It needs the memory for itself and dies with the process:
 * while this is true the game and the launcher's jobs do not start, the pages that restart the app refuse in words and the
 * app's own update waits ({@link LeaveGate}).
 */
public final class SongWork {
    private static volatile boolean busy;

    private SongWork() {
    }

    public static void started() {
        busy = true;
    }

    public static void ended() {
        busy = false;
    }

    public static boolean isBusy() {
        return busy;
    }
}
