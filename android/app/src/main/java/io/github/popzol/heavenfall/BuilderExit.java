package io.github.popzol.heavenfall;

/**
 * The builder's own end, as the build's log says it (Heavenfall's docs/bugs.md B168: a kill of the whole Python builder
 * cannot be logged from inside it). Java gives a process ended by a signal the exit value 128 + the signal; the line
 * keeps that number, which tools read, and names the signal.
 */
public final class BuilderExit {
    private BuilderExit() {}

    /** "exit N", with the signal named when N is 129 to 159. */
    public static String describe(int code) {
        if (code <= 128 || code >= 160) return "exit " + code;
        int signal = code - 128;
        String name = name(signal);
        return "exit " + code + " (killed by signal " + signal + (name == null ? ")" : ", " + name + ")");
    }

    private static String name(int signal) {
        switch (signal) {
            case 4: return "SIGILL: the build crashed";
            case 6: return "SIGABRT: the build aborted";
            case 7: return "SIGBUS: the build crashed";
            case 8: return "SIGFPE: the build crashed";
            case 9: return "SIGKILL: the system ended the build";
            case 11: return "SIGSEGV: the build crashed";
            case 13: return "SIGPIPE: its output was closed";
            case 15: return "SIGTERM: asked to stop";
            default: return null;
        }
    }
}
