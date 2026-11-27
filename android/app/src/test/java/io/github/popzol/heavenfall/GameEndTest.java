package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.After;
import org.junit.Test;

/**
 * A14: Back to Home from the game's options, and Play after Exit game. The game runs once per process (SDL makes its
 * window and thread once), so what the game screen ends with decides what Play can do.
 */
public class GameEndTest {
    @After
    public void clear() {
        GameOpen.closed();
        GameEnd.reset();
    }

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

    private static final String JAVA = "android/app/src/main/java/";

    /**
     * A14 (Play after Exit game does nothing): catches Home's Play believing a game that started and closed is still
     * running. The game is open between its screen's start and end only.
     */
    @Test
    public void aGameThatStartedAndClosedIsNotOpen() {
        assertFalse(GameOpen.isOpen());
        GameOpen.opened();
        assertTrue(GameOpen.isOpen());
        GameOpen.closed();
        assertFalse("Play must start a game again", GameOpen.isOpen());
    }

    /**
     * Catches the process staying alive after the native main returned (a second game screen in it ends the process
     * with the new screen and Home), and a process killed under a game whose main still runs (Android taking the
     * screen away to free memory).
     */
    @Test
    public void theProcessEndsOnlyWhenTheGamesMainReturned() {
        assertFalse(GameEnd.endsProcess());
        GameEnd.mainReturned();
        assertTrue(GameEnd.endsProcess());
        GameEnd.reset();
        assertFalse(GameEnd.endsProcess());
    }

    /** Catches Back to Home opening the game again behind Home (the relaunch's token), or Restart losing its token. */
    @Test
    public void onlyARestartAsksHomeToStartTheGame() {
        assertTrue(AutoPlay.addsToken(false));
        assertFalse("Home opens and waits", AutoPlay.addsToken(true));
    }

    @Test
    public void playChecksTheGameIsReallyOpen() throws Exception {
        // Catches Play (and the launcher's Home over a running game) using the flag the entry sets and nothing clears.
        String actions = read(JAVA + "io/github/popzol/heavenfall/app/Actions.java");
        assertTrue(actions.contains("if (GameOpen.isOpen()) {"));
        assertFalse(actions.contains("gameStarted()"));
        String bridge = read(JAVA + "com/mh4u/port/HeavenfallBridge.java");
        assertFalse(bridge.contains("gameStarted()"));
        assertTrue(bridge.contains("if (!io.github.popzol.heavenfall.GameOpen.isOpen())"));
    }

    @Test
    public void theGameScreenEndsTheProcessAfterMainReturned() throws Exception {
        // Catches the game's main returning with the process kept (Exit game, Restart, a crash report): the next game
        // screen of the process ends it, and the task of the game left in Recents.
        String game = read(JAVA + "com/mh4u/port/GameActivity.java");
        Matcher m = Pattern.compile("protected void main\\(\\) \\{(.*?)\n    \\}", Pattern.DOTALL).matcher(game);
        assertTrue("GameActivity wraps SDL's main", m.find());
        String body = m.group(1);
        int run = body.indexOf("super.main();");
        int told = body.indexOf("GameEnd.mainReturned();");
        int finish = body.indexOf("finishAndRemoveTask()");
        assertTrue(run > 0 && told > run && finish > told);
        int destroy = game.indexOf("protected void onDestroy()");
        String onDestroy = game.substring(destroy, game.indexOf("\n    }\n", destroy));
        int sup = onDestroy.indexOf("super.onDestroy();");
        int kill = onDestroy.indexOf("GameEnd.endsProcess()");
        assertTrue("the process ends after the screen's own cleanup", sup > 0 && kill > sup);
        assertTrue(onDestroy.contains("Process.killProcess(Process.myPid())"));
    }

    @Test
    public void backToHomeReachesPhoenixWithoutTheToken() throws Exception {
        // Catches Back to Home on a path that does not reach the relaunching process, or one that gives Home the token
        // (the game would open again at once).
        String game = read(JAVA + "com/mh4u/port/GameActivity.java");
        assertTrue(game.contains("public static void backToHome()"));
        assertTrue(game.contains("public static void restartApp()"));
        assertTrue(game.contains("intent.putExtra(PhoenixActivity.EXTRA_TO_HOME, toHome)"));
        String phoenix = read(JAVA + "com/mh4u/port/PhoenixActivity.java");
        assertTrue(phoenix.contains("getBooleanExtra(EXTRA_TO_HOME, false)"));
        assertTrue(phoenix.contains("AutoPlay.addsToken(toHome)"));
        // the native side: the question, its two languages, and the call
        String panel = read("app_native/settings_panel.cpp");
        assertTrue(panel.contains("app_call_activity(\"backToHome\");"));
        assertTrue(panel.contains("push(View::Home, \"dialog.cancel\")"));
        String locale = read("app_native/settings_locale.h");
        for (String es : new String[] {"Volver al inicio", "¿Volver al inicio?"}) assertTrue(es, locale.contains("\"" + es + "\""));
        assertEquals(1, count(panel, "tr(\"Back to Home\")"));
        // a quest in progress is named as lost, in both languages
        assertTrue(panel.contains("a quest in progress"));
        assertTrue(locale.contains("una misión en curso"));
    }

    private static int count(String text, String part) {
        int n = 0;
        for (int i = text.indexOf(part); i >= 0; i = text.indexOf(part, i + 1)) n++;
        return n;
    }
}
