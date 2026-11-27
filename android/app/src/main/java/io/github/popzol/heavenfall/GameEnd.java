package io.github.popzol.heavenfall;

/**
 * How the game's screen ends. SDL makes its window and its thread once per process (a second game screen in a process
 * whose main returned ends the process, taking Home with it), so when the native main has returned (Exit game, Restart,
 * Back to Home, a game that stopped with an error) the process ends with the screen: the next Play is a fresh process.
 * A screen that Android destroys while the main still runs does not end it.
 */
public final class GameEnd {
    private static volatile boolean mainReturned;

    private GameEnd() {
    }

    /** The native main of the game returned: everything it saves is closed. */
    public static void mainReturned() {
        mainReturned = true;
    }

    /** The game's screen is gone and its main had returned: the process must end now. */
    public static boolean endsProcess() {
        return mainReturned;
    }

    /** For tests. */
    static void reset() {
        mainReturned = false;
    }
}
