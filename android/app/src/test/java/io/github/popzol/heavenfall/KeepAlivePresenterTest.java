package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.HomeModel.Action;
import static io.github.popzol.heavenfall.HomeModel.Job;
import static io.github.popzol.heavenfall.HomeModel.Library;
import static io.github.popzol.heavenfall.HomeModel.Source;
import static io.github.popzol.heavenfall.Support.sha;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.Collections;

import org.junit.Test;

/** What Home shows for the build the phone cut: the line, the tip, the failure the builder recorded, what holds it back. */
public class KeepAlivePresenterTest {
    private static final long GB = 1L << 30;
    private final HomeModel model = Support.model();

    private static HomeModel.Input halfDone() {
        HomeModel.Input in = new HomeModel.Input();
        in.game = Source.GOOD;
        in.update = Source.GOOD;
        in.installed = Support.installed("beta", "0.2.3", "s.hfpatch", sha('a'), false, sha('b'), "tools-7", sha('b'));
        in.library = Library.GOOD;
        in.appVersion = "1.0.0";
        in.latestApp = "v1.0.0";
        in.latestMod = "v0.2.3";
        in.freeBytes = 50 * GB;
        in.memoryInAllMb = 6000;
        in.batteryPercent = 80;
        in.job = Job.HALF_DONE;
        return in;
    }

    private static JobProgress building() {
        return new JobProgress(JobProgress.Phase.RUNNING, 500, new Text("hf_step_build"), 60_000, UpdatePlan.StepKind.BUILD, 3, 4,
                null, null);
    }

    private HomePresenter.Screen screen(HomeModel.Input in, JobProgress progress) {
        if (progress.active()) in.job = Job.RUNNING;
        return HomePresenter.present(model.compute(in), in, progress, true, false);
    }

    /**
     * Catches (A20) the phone's cut not being named: Home resuming by itself without saying why the bar is moving again.
     */
    @Test
    public void theBarSaysThePhoneStoppedTheBuild() {
        HomeModel.Input in = halfDone();
        in.autoResumed = true;
        HomePresenter.Screen s = screen(in, building());
        assertTrue(s.notes.contains(ScreenTexts.JOB_RESUMED));
        assertEquals("hf_job_resumed", ScreenTexts.JOB_RESUMED.key);
        in.autoResumed = false;
        assertFalse(screen(in, building()).notes.contains(ScreenTexts.JOB_RESUMED));
    }

    /** Catches the tip shown when it is not due, shown outside the build step, or not shown during the first build. */
    @Test
    public void theTipIsUnderTheBuildOfAPhoneThatNeedsIt() {
        HomeModel.Input in = halfDone();
        in.cleanerTip = true;
        assertEquals(ScreenTexts.JOB_TIP_LOCK, screen(in, building()).tip);
        JobProgress downloading = new JobProgress(JobProgress.Phase.RUNNING, 100, new Text("hf_step_set"), 60_000,
                UpdatePlan.StepKind.SET, 1, 4, null, null);
        assertNull("only while it builds", screen(in, downloading).tip);
        in.cleanerTip = false;
        assertNull(screen(in, building()).tip);
    }

    /** Catches the builder's own record of its failure not reaching Home after the app was started again. */
    @Test
    public void theBuildersLastFailureIsHomesFailureText() {
        HomeModel.Input in = halfDone();
        in.lastBuildFailure = "compile 8";
        HomePresenter.Screen s = screen(in, JobProgress.IDLE);
        assertEquals(Action.RESUME, model.compute(in).action);
        assertNotNull(s.failure);
        assertEquals("hf_fail_last_build_compile", s.failure.reason.key);
        assertEquals(Collections.singletonList("8"), s.failure.reason.args);
        assertEquals("hf_advice_resume", s.failure.advice.key);
        in.lastBuildFailure = "";
        assertNull(screen(in, JobProgress.IDLE).failure);
        in.lastBuildFailure = "something an older build wrote";
        assertNull("a record this app does not know is not shown", screen(in, JobProgress.IDLE).failure);
    }

    /** The job's own failure in this process wins over the record of an earlier one. */
    @Test
    public void aFailureOfThisProcessIsShownFirst() {
        HomeModel.Input in = halfDone();
        in.lastBuildFailure = "compile 8";
        UpdateException e = new UpdateException(UpdateFailure.BUILD_BATTERY, "battery 3");
        HomePresenter.Screen s = screen(in, JobProgress.failed(e, 0));
        assertEquals(UpdateFailure.BUILD_BATTERY.reasonKey(), s.failure.reason.key);
    }

    /** Catches Resume showing nothing of why Home did not go on by itself (no space, no battery), or showing it elsewhere. */
    @Test
    public void whatHeldTheResumeBackIsAboveIt() {
        HomeModel.Input in = halfDone();
        in.batteryPercent = 1;
        in.resumeHeld = model.buildStops(in);
        assertFalse(in.resumeHeld.isEmpty());
        HomePresenter.Screen s = screen(in, JobProgress.IDLE);
        assertTrue(s.blocks.containsAll(in.resumeHeld));
        assertTrue("Resume is still there to tap", s.main.enabled);
        in.installed = null;
        in.job = Job.NONE;
        assertFalse("only on a Resume", screen(in, JobProgress.IDLE).blocks.containsAll(in.resumeHeld));
    }
}
