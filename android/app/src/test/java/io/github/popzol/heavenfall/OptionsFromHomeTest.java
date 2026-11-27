package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/**
 * A15: the options open from Home, with no game running (OptionsActivity, its own process, the native main started with
 * --options-only), and from More; with the game open Home's Options returns to the game with the panel open.
 */
public class OptionsFromHomeTest {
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

    private static HomeModel.Input good() {
        HomeModel.Input in = new HomeModel.Input();
        in.game = HomeModel.Source.GOOD;
        in.update = HomeModel.Source.GOOD;
        in.installed = Support.installed("beta", "0.2.3", "s", Support.sha('a'), false, Support.sha('b'), "t", Support.sha('b'));
        in.latestMod = "v0.2.3";
        in.latestApp = "v1.0.0";
        in.appVersion = "1.0.0";
        in.library = HomeModel.Library.GOOD;
        return in;
    }

    /** Catches the arguments the activity gives SDL drifting from the word the native main looks for. */
    @Test
    public void theActivityGivesSdlTheWordTheNativeMainReads() throws Exception {
        assertArrayEquals(new String[] {"--options-only"}, OptionsLaunch.arguments());
        assertTrue(OptionsLaunch.isOptionsOnly(OptionsLaunch.arguments()));
        assertFalse("no arguments is the game", OptionsLaunch.isOptionsOnly(new String[0]));
        assertFalse(OptionsLaunch.isOptionsOnly(null));
        assertFalse(OptionsLaunch.isOptionsOnly(new String[] {"--options"}));
        String main = read("app_native/android_main.cpp");
        assertTrue(main.contains("\"" + OptionsLaunch.ARGUMENT + "\""));
    }

    /** Catches an options process that is not its own, exported, or made of something else than the game's screen. */
    @Test
    public void optionsActivityIsItsOwnPrivateProcess() throws Exception {
        String manifest = read("android/app/src/main/AndroidManifest.xml");
        Matcher m = Pattern.compile("<activity android:name=\"\\.OptionsActivity\"(.*?)/?>", Pattern.DOTALL).matcher(manifest);
        assertTrue("OptionsActivity is declared", m.find());
        String tag = m.group(1);
        assertTrue(tag.contains("android:process=\":options\""));
        assertTrue(tag.contains("android:exported=\"false\""));
        assertTrue("its own task: finishing it takes Home's with it otherwise", tag.contains("android:launchMode=\"singleInstance\""));
        String activity = read(JAVA + "com/mh4u/port/OptionsActivity.java");
        assertTrue(activity.contains("public class OptionsActivity extends GameActivity"));
        assertTrue(activity.contains("return OptionsLaunch.arguments();"));
        // the entry's checks are not asked of it, and the save-moving steps of the game's start do not run in it
        String game = read(JAVA + "com/mh4u/port/GameActivity.java");
        assertTrue(game.contains("protected boolean optionsOnly()"));
        assertTrue(game.contains("!optionsOnly() && !io.github.popzol.heavenfall.EntryRule.mayStart("));
        assertTrue(activity.contains("protected boolean optionsOnly()"));
    }

    /** Catches Home losing its Options button, or showing it over a running update job. */
    @Test
    public void homeHasAnOptionsButton() {
        HomeModel model = Support.model();
        HomePresenter.Screen s = HomePresenter.present(model.compute(good()), good(), JobProgress.IDLE, true, false);
        assertNotNull(s.options);
        assertEquals("hf_btn_options", s.options.label.key);
        assertEquals(HomePresenter.Command.OPEN_OPTIONS, s.options.press());
        HomeModel.Input running = good();
        running.job = HomeModel.Job.RUNNING;
        HomePresenter.Screen r = HomePresenter.present(model.compute(running), running, JobProgress.IDLE, true, false);
        assertNull("a job runs: the bar and Cancel, as before", r.options);
    }

    /** Catches More without Options, or with it taking taps while the job runs. */
    @Test
    public void moreHasOptions() {
        HomeModel model = Support.model();
        List<MorePresenter.Row> rows = MorePresenter.rows(model.compute(good()));
        MorePresenter.Row first = rows.get(0);
        assertEquals(HomeModel.More.OPTIONS, first.entry);
        assertTrue(first.enabled);
        assertEquals(MorePresenter.Command.OPEN_OPTIONS, first.press());
        HomeModel.Input running = good();
        running.job = HomeModel.Job.RUNNING;
        MorePresenter.Row blocked = MorePresenter.rows(model.compute(running)).get(0);
        assertEquals(HomeModel.More.OPTIONS, blocked.entry);
        assertFalse(blocked.enabled);
        assertEquals(MorePresenter.Command.NONE, blocked.press());
        // the options exist with nothing installed too: they are the app's
        HomeModel.Input fresh = new HomeModel.Input();
        assertTrue(MorePresenter.rows(model.compute(fresh)).get(0).enabled);
    }

    /** Catches the two buttons not reaching the same action, or the game open being treated as no game. */
    @Test
    public void bothButtonsRunTheSameAction() throws Exception {
        String home = read(JAVA + "io/github/popzol/heavenfall/app/HomeActivity.java");
        assertTrue(home.contains("case OPEN_OPTIONS:\n                Actions.options(this);"));
        assertTrue(home.contains("tap(screen == null || screen.options == null"));
        String more = read(JAVA + "io/github/popzol/heavenfall/app/MoreActivity.java");
        assertTrue(more.contains("case OPEN_OPTIONS:\n                Actions.options(this);"));
        String actions = read(JAVA + "io/github/popzol/heavenfall/app/Actions.java");
        Matcher m = Pattern.compile("static void options\\(Activity a\\) \\{(.*?)\n    \\}", Pattern.DOTALL).matcher(actions);
        assertTrue(m.find());
        String body = m.group(1);
        int open = body.indexOf("GameOpen.isOpen()");
        int toGame = body.indexOf("HeavenfallBridge.openOptionsInGame()");
        int finish = body.indexOf("a.finish()");
        int start = body.indexOf("HeavenfallScreens.optionsIntent(a)");
        assertTrue("the game open: back to it with the panel open", open >= 0 && toGame > open && finish > toGame);
        assertTrue("no game: the options process", start > finish);
    }

    /** Catches the in-game request not reaching the game's loop (a flag the loop never reads). */
    @Test
    public void theGameReadsTheRequest() throws Exception {
        String bridge = read(JAVA + "com/mh4u/port/HeavenfallBridge.java");
        assertTrue(bridge.contains("GameActivity.nativeOpenOptions()"));
        String game = read(JAVA + "com/mh4u/port/GameActivity.java");
        assertTrue(game.contains("static native void nativeOpenOptions();"));
        String panel = read("app_native/settings_panel.cpp");
        assertTrue(panel.contains("Java_com_mh4u_port_GameActivity_nativeOpenOptions"));
        String main = read("app_native/android_main.cpp");
        assertTrue("the loop opens the panel when asked", main.contains("settings_panel_open_requested()"));
    }

    /** Catches the texts missing in either language. */
    @Test
    public void textsInBothLanguages() throws Exception {
        for (String key : new String[] {"hf_btn_options", "hf_more_options"}) {
            for (String file : new String[] {"values", "values-es"}) {
                String xml = read("android/app/src/main/res/" + file + "/strings_heavenfall.xml");
                assertTrue(file + " " + key, xml.contains("name=\"" + key + "\""));
            }
        }
        assertTrue(read("android/app/src/main/res/values-es/strings_heavenfall.xml").contains(">Opciones<"));
    }
}
