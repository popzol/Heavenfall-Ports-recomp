package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/**
 * Where the keep-alive rules meet the Android side that cannot run here: the manifest's service types, the foreground
 * start in each service, the places that rotate, share and warn. Each check reads the source of the other side, so a
 * revert on one side shows here (A20: the build killed when the app was swiped from the recent apps).
 */
public class KeepAliveWiringTest {
    private static final String JAVA = "src/main/java/";

    private static String manifest() {
        return Support.read("src/main/AndroidManifest.xml");
    }

    /** The service element with that name, with its children. */
    private static String service(String name) {
        Matcher m = Pattern.compile("<service android:name=\"" + Pattern.quote(name) + "\"[^>]*?(/>|>.*?</service>)", Pattern.DOTALL)
                .matcher(manifest());
        assertTrue("no service " + name, m.find());
        return m.group();
    }

    /**
     * Catches (A20) a service back on dataSync (Android 15 stops it after 6 hours in 24, and a build is longer), the
     * subtype property missing (Android refuses a specialUse service without it) and a permission missing (the start
     * would crash on Android 14 and later).
     */
    @Test
    public void bothServicesAreSpecialUse() {
        for (String name : new String[] {".BuilderService", "io.github.popzol.heavenfall.app.UpdateService"}) {
            String s = service(name);
            assertTrue(name, s.contains("android:foregroundServiceType=\"specialUse\""));
            assertTrue(name + " needs its subtype", s.contains("android.app.PROPERTY_SPECIAL_USE_FGS_SUBTYPE"));
            assertFalse(name, s.contains("dataSync"));
        }
        String m = manifest();
        assertTrue(m.contains("android.permission.FOREGROUND_SERVICE_SPECIAL_USE"));
        assertTrue(m.contains("android.permission.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS"));
        assertFalse("a permission nothing uses", m.contains("FOREGROUND_SERVICE_DATA_SYNC"));
    }

    /**
     * Catches a start with the old type: on Android 10 to 13 a type that is not in the manifest throws, on 14 and later
     * the wrong one is refused; below 14 the manifest's own types apply (no type passed).
     */
    @Test
    public void theForegroundStartsUseTheNewType() {
        for (String file : new String[] {"io/github/popzol/heavenfall/app/UpdateService.java", "com/mh4u/port/BuilderService.java"}) {
            String code = Support.read(JAVA + file);
            assertTrue(file, code.contains("FOREGROUND_SERVICE_TYPE_SPECIAL_USE"));
            assertFalse(file, code.contains("FOREGROUND_SERVICE_TYPE_DATA_SYNC"));
            assertTrue(file + " passes the type only from Android 14", code.contains("SDK_INT >= 34"));
        }
    }

    /** Catches an onTimeout that waits for the build (the old 60 s) instead of ending the service within Android's seconds. */
    @Test
    public void aTimeoutEndsTheServiceAtOnceAndWaitsOnlyTheSecondsAndroidGives() {
        for (String file : new String[] {"io/github/popzol/heavenfall/app/UpdateService.java", "com/mh4u/port/BuilderService.java"}) {
            String code = Support.read(JAVA + file);
            int at = code.indexOf("public void onTimeout");
            assertTrue(file, at > 0);
            String body = code.substring(at, code.indexOf("\n    }", at));
            assertTrue(file + " stops its foreground state", body.contains("stopForeground("));
            assertTrue(file + " ends itself", body.contains("stopSelf()"));
        }
        String update = Support.read(JAVA + "io/github/popzol/heavenfall/app/UpdateService.java");
        assertTrue("the job is stopped as the system's", update.contains("cancelBySystem()"));
        String builder = Support.read(JAVA + "io/github/popzol/heavenfall/app/PhoneLibraryBuilder.java");
        assertFalse("a fixed wait of a minute", builder.contains("60_000"));
        assertTrue(builder.contains("control.isBySystem() ? tuning.keepAlive.systemStopWaitMs : tuning.keepAlive.cancelStopWaitMs"));
        assertTrue("the system's stop is recorded for Home", builder.contains("markSystemStop("));
    }

    /**
     * Catches (A20) the log of the run overwritten (the first four attempts lost), a Share log without the earlier
     * runs, the build's verdict at a level Share log drops, and the process exits not reaching the builder log.
     */
    @Test
    public void theLogsAreKeptSharedAndWarned() {
        String builder = Support.read(JAVA + "com/mh4u/port/BuilderService.java");
        assertTrue("the logs rotate before the run opens its own", builder.indexOf("KeepAlive.beginRun(this)") > 0
                && builder.indexOf("KeepAlive.beginRun(this)") < builder.indexOf("new FileOutputStream(logFile(this), false)"));
        assertTrue("a build's verdict is a warning", builder.contains("Log.w(TAG, \"builder: \" + status"));
        assertTrue("a process Android closed is recorded as the phone's", builder.contains("KeepAlive.markSystemStop(this, \"a process was closed by Android"));
        String update = Support.read(JAVA + "io/github/popzol/heavenfall/app/UpdateService.java");
        assertTrue("the job's lines are warnings", update.contains("line -> Log.w(TAG, line)"));
        String diag = Support.read(JAVA + "com/mh4u/port/Diag.java");
        assertTrue("Share log takes every kept run", diag.contains("RunLogs.existing(home, KeepAlive.LOG"));
        assertTrue("Diag keeps warnings", diag.contains("f[4].equals(\"W\")"));
        String keep = Support.read(JAVA + "com/mh4u/port/KeepAlive.java");
        assertTrue(keep.contains("getHistoricalProcessExitReasons"));
        assertTrue("the log keeps the number tuning.json says", keep.contains("keepAlive.logRuns"));
        String reader = Support.read(JAVA + "io/github/popzol/heavenfall/app/PhoneReader.java");
        assertTrue("the exits are noted at the start after a cut build", reader.contains("HeavenfallBridge.noteKilledBuild(c)"));
        assertTrue("Home reads the builder's last failure", reader.contains("HeavenfallBridge.lastBuildFailure(c)"));
    }

    /**
     * Catches the question put in only one of the ways in (Home's button, the resume, More's two entries) and a job that
     * waits for the answer to start (a refusal must never stop the build: both choices start it).
     */
    @Test
    public void theBatteryQuestionComesBeforeEveryJobThatBuilds() {
        String home = Support.read(JAVA + "io/github/popzol/heavenfall/app/HomeActivity.java");
        assertEquals("Install, Update, Build and Resume", 2, count(home, "Actions.askBatteryThen("));
        String more = Support.read(JAVA + "io/github/popzol/heavenfall/app/MoreActivity.java");
        assertEquals(1, count(more, "Actions.askBatteryThen("));
        String actions = Support.read(JAVA + "io/github/popzol/heavenfall/app/Actions.java");
        assertTrue(actions.contains("ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS"));
        assertTrue("a refusal starts the job as well", actions.contains("go::getAsBoolean"));
        assertTrue("Android's own request comes before the settings list", actions.indexOf("ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS")
                < actions.indexOf("ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS"));
    }

    /** Catches Home resuming without the checks that belong to a tap (the app's install permission, the game open). */
    @Test
    public void homeGoesOnByItselfOnlyThroughTheDecision() {
        String home = Support.read(JAVA + "io/github/popzol/heavenfall/app/HomeActivity.java");
        assertTrue(home.contains("AutoResume.decide("));
        assertTrue("it asks the app's install permission like the tap", home.contains("HomePresenter.asksToAllowInstalls(input, SelfUpdate.canInstall(this))"));
        assertTrue("once per opening of Home", home.contains("!autoResumeTried"));
        assertTrue(home.contains("input.gameOpen"));
        String phone = Support.read(JAVA + "io/github/popzol/heavenfall/PhoneFacts.java");
        assertTrue(phone.contains("buildStop"));
    }

    private static int count(String text, String what) {
        int n = 0;
        for (int at = text.indexOf(what); at >= 0; at = text.indexOf(what, at + 1)) n++;
        return n;
    }
}
