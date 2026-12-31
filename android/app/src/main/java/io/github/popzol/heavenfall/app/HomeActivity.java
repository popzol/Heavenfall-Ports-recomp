package io.github.popzol.heavenfall.app;

import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.mh4u.port.HeavenfallBridge;
import com.mh4u.port.HeavenfallScreens;
import com.mh4u.port.R;

import io.github.popzol.heavenfall.AutoLeave;
import io.github.popzol.heavenfall.AutoPlay;
import io.github.popzol.heavenfall.AutoResume;
import io.github.popzol.heavenfall.CleanerTip;
import io.github.popzol.heavenfall.GameOpen;
import io.github.popzol.heavenfall.HomeModel;
import io.github.popzol.heavenfall.HomePresenter;
import io.github.popzol.heavenfall.HomeRequest;
import io.github.popzol.heavenfall.JobProgress;
import io.github.popzol.heavenfall.PhoneFacts;
import io.github.popzol.heavenfall.ScreenTexts;
import io.github.popzol.heavenfall.Skipped;
import io.github.popzol.heavenfall.StartChoice;
import io.github.popzol.heavenfall.Text;
import io.github.popzol.heavenfall.UpdateCheck;

/**
 * The app's entry: one state line, one big button (Set up, Install, Update to X, Build, Resume or Play), what blocks
 * it with its advice, Play beside it when the installed game can start, and More. While a job runs the button gives
 * way to the one bar (the step, the time left, Cancel) and the screen stays on. What is shown is
 * {@link HomePresenter}'s; this class reads the phone, draws, and runs the command a tap hands back.
 */
public final class HomeActivity extends ScreenActivity implements UpdateService.Observer, SongJob.Listener {
    private final HomeModel.Input input = new HomeModel.Input();
    private PhoneFacts facts = new PhoneFacts();
    private HomeModel.Output output;
    private HomePresenter.Screen screen;
    private boolean loaded;
    private boolean checked;
    private boolean cancelling;
    private boolean destroyed;
    /** The assistant opens by itself once per process, on a first run (nothing installed, setup not right). */
    private static boolean assistantOffered;
    private String language;
    private boolean resumed;
    /** The app was relaunched by its own pages (PhoenixActivity): the game starts at once when it can. */
    private boolean autoPlay;
    /** The page is about to take the player out for the app's install (leaveForTheInstall). */
    private boolean leaving;
    /** Home looked, once since it opened, whether to go on with a build the phone cut (AutoResume). */
    private boolean autoResumeTried;
    /** The tip about the phone's cleaner was on the screen: it is done when the job ends. */
    private boolean tipSeen;
    /** The running job was started by Home itself after the phone cut a build (kept across Home's reopenings in the process). */
    private static boolean resumedByItself;

    private TextView title, versions, state, failureReason, failureAdvice, jobStep, jobTime, jobHint, jobTip;
    private LinearLayout blocks, notes, jobBox, cost;
    private BarView bar;
    private Button main, play, discard, cancel, more, skip, options, shareLog;
    // BEGIN heavenfall: the controllers connected (A22)
    private TextView padLine;
    private ConnectedPads.Watch padWatch;
    // END heavenfall

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        language = LanguageSetting.get(this);
        // the relaunch's ask counts with the one-time token of the private storage only (AutoPlay)
        autoPlay = AutoPlay.consume(getFilesDir(), getIntent().getStringExtra(HeavenfallBridge.EXTRA_AUTO_PLAY),
                System.currentTimeMillis());
        getIntent().removeExtra(HeavenfallBridge.EXTRA_AUTO_PLAY);
        input.cleanerTip = CleanerTip.due(Config.tuning(this).keepAlive, KeepAliveState.tipShown(this), Build.MANUFACTURER,
                Build.BRAND);
        build();
        render();
    }

    private HomeModel model() {
        return new HomeModel(Config.tuning(this), Config.buildNeeds(this));
    }

    private void build() {
        LinearLayout page = column();
        int pad = dp(14);
        page.setPadding(pad * 2, pad, pad * 2, pad);

        LinearLayout head = new LinearLayout(this);
        head.setGravity(Gravity.CENTER_VERTICAL);
        title = title(Config.editions(this).first().name);
        title.setId(R.id.hf_title);
        head.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        versions = text("", 12, HeavenfallScreens.CREAM, false);
        versions.setId(R.id.hf_versions);
        head.addView(versions);
        page.addView(head);

        LinearLayout body = new LinearLayout(this);
        body.setPadding(0, dp(8), 0, 0);

        LinearLayout left = column();
        state = text("", 17, HeavenfallScreens.CREAM, true);
        state.setId(R.id.hf_state);
        left.addView(state);
        // BEGIN heavenfall (A22): "Controller: <name>" while one is connected
        padLine = text("", 13, HeavenfallScreens.GOLD, false);
        padLine.setId(R.id.hf_pad_line);
        left.addView(padLine, wide(-1, 2));
        // END heavenfall

        failureReason = text("", 15, HeavenfallScreens.ALERT, true);
        failureReason.setId(R.id.hf_failure_reason);
        failureAdvice = text("", 14, HeavenfallScreens.CREAM, false);
        failureAdvice.setId(R.id.hf_failure_advice);
        left.addView(failureReason, wide(-1, 10));
        left.addView(failureAdvice, wide(-1, 2));
        // BEGIN heavenfall: Share the log, under a failure (the log was only in More)
        shareLog = button("", false);
        shareLog.setOnClickListener(v -> tap(screen == null || screen.shareLog == null ? HomePresenter.Command.NONE
                : screen.shareLog.press()));
        LinearLayout.LayoutParams logAt = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        logAt.topMargin = dp(6);
        left.addView(shareLog, logAt);
        // END heavenfall

        blocks = column();
        blocks.setId(R.id.hf_blocks);
        left.addView(blocks, wide(-1, 8));
        notes = column();
        notes.setId(R.id.hf_notes);
        left.addView(notes, wide(-1, 8));
        // BEGIN heavenfall: what "Update to X" costs, and why to skip it when it is heavy
        cost = column();
        cost.setId(R.id.hf_cost);
        left.addView(cost, wide(-1, 8));
        // END heavenfall

        jobBox = column();
        jobStep = text("", 15, HeavenfallScreens.GOLD, true);
        jobStep.setId(R.id.hf_job_step);
        jobBox.addView(jobStep);
        bar = new BarView(this);
        bar.setId(R.id.hf_bar);
        jobBox.addView(bar, wide(22, 8));
        jobTime = text("", 14, HeavenfallScreens.CREAM, false);
        jobTime.setId(R.id.hf_job_time);
        jobBox.addView(jobTime, wide(-1, 6));
        jobHint = text("", 13, HeavenfallScreens.CREAM, false);
        jobHint.setId(R.id.hf_job_hint);
        jobBox.addView(jobHint, wide(-1, 8));
        jobTip = text("", 13, HeavenfallScreens.GOLD, false);
        jobTip.setId(R.id.hf_job_tip);
        jobBox.addView(jobTip, wide(-1, 6));
        left.addView(jobBox, wide(-1, 12));

        ScrollView scroll = new ScrollView(this);
        scroll.addView(left);
        body.addView(scroll, weight(3));

        LinearLayout right = column();
        right.setGravity(Gravity.CENTER_VERTICAL);
        right.setPadding(dp(18), 0, 0, 0);
        main = button("", true);
        main.setId(R.id.hf_main);
        main.setTextSize(18);
        main.setOnClickListener(v -> tap(screen == null || screen.main == null ? HomePresenter.Command.NONE : screen.main.press()));
        main.setMinHeight(dp(64));
        right.addView(main, wide(-1, 0));
        play = button("", false);
        play.setId(R.id.hf_play);
        play.setOnClickListener(v -> tap(screen == null || screen.play == null ? HomePresenter.Command.NONE : screen.play.press()));
        right.addView(play, wide(-1, 8));
        // BEGIN heavenfall: "Skip this update"
        skip = button("", false);
        skip.setId(R.id.hf_skip);
        skip.setOnClickListener(v -> tap(screen == null || screen.skip == null ? HomePresenter.Command.NONE : screen.skip.press()));
        right.addView(skip, wide(-1, 8));
        // END heavenfall
        discard = button("", false);
        discard.setId(R.id.hf_discard);
        discard.setOnClickListener(v -> tap(screen == null || screen.discard == null ? HomePresenter.Command.NONE
                : screen.discard.press()));
        right.addView(discard, wide(-1, 8));
        cancel = button("", false);
        cancel.setId(R.id.hf_cancel);
        cancel.setOnClickListener(v -> tap(screen == null || screen.cancel == null ? HomePresenter.Command.NONE : screen.cancel.press()));
        right.addView(cancel, wide(-1, 8));
        options = button("", false);   // (A15: the settings, with no game running)
        options.setId(R.id.hf_options);
        options.setOnClickListener(v -> tap(screen == null || screen.options == null ? HomePresenter.Command.NONE
                : screen.options.press()));
        right.addView(options, wide(-1, 8));
        more = button("", false);
        more.setId(R.id.hf_more);
        more.setOnClickListener(v -> tap(HomePresenter.Command.OPEN_MORE));
        right.addView(more, wide(-1, 8));
        body.addView(right, weight(2));

        page.addView(body, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        showPage(page);
        main.requestFocus();   // a pad: A presses the big button
    }

    // ---- reading the phone

    @Override
    protected void onStart() {
        super.onStart();
        UpdateService.observe(this);
        // BEGIN heavenfall (A22)
        padWatch = new ConnectedPads.Watch(this, this::showPads);
        showPads();
        // END heavenfall
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!language.equals(LanguageSetting.get(this))) {
            recreate();   // the language was changed in More
            return;
        }
        resumed = true;
        SongJob.get().listen(this);
        com.mh4u.port.Snapshots.enter(this, this::ready);
    }

    private void ready() {
        if (!resumed) return;
        Actions.backFromTheInstaller(facts.appVersion);   // heavenfall (B367): a cancel in Android's installer is logged
        refresh();
        openRequest();   // heavenfall: what the options left for Home
        boolean asked = UpdateChecker.takeRecheck();   // (More > Check for updates)
        if (!checked || asked) {
            checked = true;
            if (UpdateChecker.check(this, input, this::recompute, asked)) recompute();
        }
    }

    @Override
    protected void onPause() {
        resumed = false;
        SongJob.get().forget(this);
        super.onPause();
    }

    @Override
    protected void onStop() {
        if (padWatch != null) padWatch.stop();   // heavenfall (A22)
        UpdateService.unobserve(this);
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        super.onDestroy();
    }

    /** One of the player's songs is done: the buttons it held back are looked at again. */
    @Override
    public void onSongJob() {
        if (SongJob.get().stage() == SongJob.Stage.IDLE) refresh();
    }

    private void refresh() {
        PhoneReader.readAsync(this, f -> {
            if (destroyed) return;
            facts = f;
            loaded = true;
            recompute();
        });
    }

    private void recompute() {
        if (!loaded) return;
        facts.applyTo(input, Config.editions(this).first().offersMh4g());
        // The folder can change region after the network answer arrived.
        if (UpdateChecker.last() != null) UpdateCheck.fill(UpdateChecker.last(), Config.editions(this), input);
        if (UpdateService.running()) input.job = HomeModel.Job.RUNNING;
        output = model().compute(input);
        input.autoResumed = resumedByItself && UpdateService.running();
        AutoResume.Decision resume = autoResumeDecision();
        input.resumeHeld = resume.held;
        offerAssistant();
        offerRegionNotice();
        if (resumed && UpdateService.running()) Actions.askNotifications(this);
        render();
        leaveForTheInstall();
        if (autoPlay && resumed) {   // the first reading after a relaunch of the app's own: it starts the game as the entry did
            autoPlay = false;
            if (AutoPlay.start(true, output)) Actions.play(this, facts);
        }
        if (resume.go && resumed && !autoResumeTried) goOnByItself();
    }

    @Override
    public void onProgress(JobProgress p) {
        if (p.phase == JobProgress.Phase.DONE || p.phase == JobProgress.Phase.FAILED
                || p.phase == JobProgress.Phase.CANCELLED) {
            cancelling = false;
            resumedByItself = false;
            if (tipSeen) KeepAliveState.tipDone(this);   // (the tip went through a whole build: not shown again)
            input.cleanerTip = input.cleanerTip && !tipSeen;
            refresh();
        } else {
            recompute();
        }
    }

    /**
     * Only the app's install is left and it waits for the app to be off the screen: the bar says the app closes, and
     * after the tuning's moment this page goes to the phone's home screen by itself (AutoLeave). Never with the game
     * open; a player who comes back while the install still waits is taken out again.
     */
    private void leaveForTheInstall() {
        if (leaving || !AutoLeave.now(UpdateService.progress(), resumed, GameOpen.isOpen())) return;
        leaving = true;
        main.postDelayed(() -> {
            leaving = false;
            if (destroyed || !AutoLeave.now(UpdateService.progress(), resumed, GameOpen.isOpen())) return;
            startActivity(new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        }, Config.tuning(this).appLeaveShowSeconds * 1000L);
    }

    /**
     * Whether Home goes on by itself with a build the phone cut ({@link AutoResume}): the builder's records say the
     * phone ended it, the build's space, battery and memory are right, the game is not open, the app may install (a
     * resume that asks for that waits for the player) and it did not happen too many times in a row. What stops the
     * build is shown above Resume.
     */
    private AutoResume.Decision autoResumeDecision() {
        if (UpdateService.running() || HomePresenter.asksToAllowInstalls(input, SelfUpdate.canInstall(this))) {
            return AutoResume.decide(HomeModel.Action.NONE, false, AutoResume.Stop.NONE, 0, 0, java.util.Collections.<HomeModel.Block>emptyList());
        }
        return AutoResume.decide(output.action, input.gameOpen || input.songBusy, facts.buildStop, KeepAliveState.autoResumes(this),
                Config.tuning(this).keepAlive.autoResumeMax, model().buildStops(input));
    }

    /** Starts the resume without a tap, once per opening of Home; the bar says the phone stopped the build. */
    private void goOnByItself() {
        autoResumeTried = true;
        KeepAliveState.countAutoResume(this);   // (before the start: a job cut every time is left to the player after a few)
        if (UpdateService.resume(this)) {
            resumedByItself = true;
            recompute();
        } else {
            refresh();
        }
    }

    /**
     * BEGIN heavenfall: the options' System › Game code › Build the game code and System › Your game › Game folder lead
     * here (HomeRequest): More opens on its own entry for it, once; an old or unknown request is let go.
     */
    private void openRequest() {
        java.io.File file = HeavenfallScreens.homeRequestFile(this);
        if (!file.isFile()) return;
        HomeRequest.Kind kind = HomeRequest.read(HeavenfallScreens.readText(file), System.currentTimeMillis(),
                Config.tuning(this).homeRequestFreshSeconds * 1000);
        if (!file.delete()) return;   // (never twice)
        if (kind != null) startActivity(new Intent(this, MoreActivity.class).putExtra(MoreActivity.EXTRA_REQUEST, kind.name()));
    }
    // END heavenfall

    // BEGIN heavenfall (E3): the one notice after the save moved with the game's region (or stayed with each game)
    private boolean noticeShowing;

    private void offerRegionNotice() {
        if (!resumed || noticeShowing || facts.regionNotice == null || UpdateService.running()) return;
        noticeShowing = true;
        String key = facts.regionNotice;
        android.app.AlertDialog.Builder b = new android.app.AlertDialog.Builder(this);
        b.setMessage(str(new Text(key)));
        b.setPositiveButton(str(new Text("hf_btn_close")), (d, which) -> d.dismiss());
        b.setOnDismissListener(d -> {
            // (shown once: the file goes when the player has read it)
            Locations.regionNoticeFile(this).delete();
            facts.regionNotice = null;
            noticeShowing = false;
        });
        b.show();
    }
    // END heavenfall

    private void offerAssistant() {
        if (!resumed || assistantOffered || output == null || output.action != HomeModel.Action.SET_UP || input.installed != null) return;
        assistantOffered = true;
        startActivity(new Intent(this, AssistantActivity.class));
    }

    // BEGIN heavenfall (A22): a controller on Home
    private void showPads() {
        Text line = io.github.popzol.heavenfall.PadDevices.homeLine(ConnectedPads.names());
        padLine.setText(line == null ? "" : str(line));
        padLine.setVisibility(line == null ? View.GONE : View.VISIBLE);
    }

    /** B on Home: there is nowhere to go back to (the game is left with Play and the phone's own Back). */
    @Override
    boolean onPadBack() {
        return true;
    }
    // END heavenfall

    // ---- drawing

    private void render() {
        boolean known = output != null;
        screen = known ? HomePresenter.present(output, input, UpdateService.progress(), SelfUpdate.canInstall(this), cancelling)
                : null;
        if (screen == null) {
            state.setText(str(new Text("hf_state_checking")));
            versions.setText("");
            failureReason.setVisibility(View.GONE);
            failureAdvice.setVisibility(View.GONE);
            blocks.removeAllViews();
            notes.removeAllViews();
            jobBox.setVisibility(View.GONE);
            for (Button b : new Button[] {main, play, discard, cancel, skip, options, shareLog}) b.setVisibility(View.GONE);
            cost.removeAllViews();
            more.setText(str(new Text("hf_btn_more")));
            more.setEnabled(false);
            return;
        }
        versions.setText(str(screen.versions));
        state.setText(str(screen.state));
        if (screen.failure != null) {
            failureReason.setText(str(screen.failure.reason));
            failureAdvice.setText(str(screen.failure.advice));
            failureReason.setVisibility(View.VISIBLE);
            failureAdvice.setVisibility(View.VISIBLE);
        } else {
            failureReason.setVisibility(View.GONE);
            failureAdvice.setVisibility(View.GONE);
        }
        blocks.removeAllViews();
        for (HomeModel.Block b : screen.blocks) {
            // the first thing to do on Set up is also the state line: only its advice is added
            if (!b.reason.equals(screen.state)) {
                TextView reason = text(str(b.reason), 15, HeavenfallScreens.ALERT, true);
                blocks.addView(reason, wide(-1, 4));
            }
            if (b.file != null) blocks.addView(text(str(b.fileLine()), 14, HeavenfallScreens.CREAM, false), wide(-1, 2));
            blocks.addView(text(str(b.advice), 14, HeavenfallScreens.CREAM, false), wide(-1, 2));
        }
        notes.removeAllViews();
        for (Text n : screen.notes) notes.addView(text(str(n), 13, HeavenfallScreens.CREAM, false), wide(-1, 2));
        // BEGIN heavenfall: the update's cost, and the reasons to skip it when it is heavy
        cost.removeAllViews();
        for (Text c : screen.cost) cost.addView(text(str(c), 14, HeavenfallScreens.CREAM, false), wide(-1, 2));
        for (Text r : screen.skipReasons) cost.addView(text(str(r), 14, HeavenfallScreens.GOLD, true), wide(-1, 6));
        // END heavenfall

        if (screen.bar != null) {
            jobBox.setVisibility(View.VISIBLE);
            jobStep.setText(str(screen.bar.step));
            bar.setPermille(screen.bar.permille);
            StringBuilder line = new StringBuilder();
            if (screen.bar.counter != null) line.append(str(screen.bar.counter));
            if (screen.bar.timeLeft != null) line.append(line.length() > 0 ? "  ·  " : "").append(str(screen.bar.timeLeft));
            jobTime.setText(line);
            jobHint.setText(screen.hint == null ? "" : str(screen.hint));
            jobTip.setText(screen.tip == null ? "" : str(screen.tip));
            jobTip.setVisibility(screen.tip == null ? View.GONE : View.VISIBLE);
            tipSeen |= screen.tip != null;
        } else {
            jobBox.setVisibility(View.GONE);
        }
        show(main, screen.main);
        show(play, screen.play);
        show(skip, screen.skip);
        show(discard, screen.discard);
        show(cancel, screen.cancel);
        show(options, screen.options);
        show(shareLog, screen.shareLog);   // heavenfall
        more.setVisibility(View.VISIBLE);
        apply(more, screen.more);
        if (screen.keepScreenOn) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        focusFirstUsable(main, play, discard, cancel, more);   // heavenfall (A22): a pad's focus stays on a usable button
    }

    private void show(Button view, HomePresenter.Button button) {
        if (button == null) {
            view.setVisibility(View.GONE);
            return;
        }
        view.setVisibility(View.VISIBLE);
        apply(view, button);
    }

    // ---- what a tap does

    private void tap(HomePresenter.Command command) {
        switch (command) {
            case OPEN_ASSISTANT:
                startActivity(new Intent(this, AssistantActivity.class));
                break;
            case ASK_ALLOW_INSTALLS:
                Actions.askAllowInstalls(this);
                break;
            case START_JOB:
                if (output == null) break;
                StartChoice choice = StartChoice.forAction(output.action, input);
                PhoneFacts selected = facts;
                boolean builds = output.includesBuild;
                // (a job that builds: Android's request to leave the app out of battery optimisation first, once)
                Runnable start = () -> Actions.askBatteryThen(this, builds, () -> {
                    boolean started = Actions.start(this, selected, choice);
                    if (started) recompute();
                    return started;
                });
                if (output.optionsQuestion == null) start.run();
                else HeavenfallScreens.notice(this, str(output.button), str(output.optionsQuestion),
                        new HeavenfallScreens.Choice(str(ScreenTexts.CONTINUE), true, start),
                        new HeavenfallScreens.Choice(str(ScreenTexts.CANCEL), false, null));
                break;
            case RESUME_JOB:
                Actions.askBatteryThen(this, true, () -> {
                    boolean started = UpdateService.resume(this);
                    if (started) recompute();
                    else refresh();
                    return started;
                });
                break;
            case DISCARD_JOB:
                Actions.askDiscard(this, () -> {
                    android.content.Context app = getApplicationContext();
                    new Thread(() -> {   // (thousands of files: never on the main thread)
                        boolean ok = UpdateService.discard(app);
                        runOnUiThread(() -> {
                            if (isFinishing() || isDestroyed()) return;
                            if (!ok) {
                                android.widget.Toast.makeText(this, str(ScreenTexts.DISCARD_FAILED),
                                        android.widget.Toast.LENGTH_LONG).show();
                            }
                            refresh();
                        });
                    }, "heavenfall-discard").start();
                });
                break;
            case PLAY:
                Actions.play(this, facts);
                break;
            case INSTALL_BY_HAND:   // B367: the phone refused the app's silent install: Android's own installer, Home stays
                Actions.installByHand(this, facts.appVersion);
                break;
            case OPEN_OPTIONS:
                Actions.options(this);
                break;
            case SHARE_LOG:   // heavenfall: under a failure
                startActivity(HeavenfallScreens.logShareIntent(this));
                break;
            case SKIP_UPDATE:
                // BEGIN heavenfall: the update on offer is recorded as skipped; Home goes back to Play
                if (output == null || output.skipRecord == null) break;
                try {
                    Skipped.write(Locations.skippedFile(this), output.skipRecord);
                } catch (java.io.IOException e) {
                    break;   // not recorded: the update is still on offer
                }
                refresh();
                // END heavenfall
                break;
            case OPEN_MORE:
                startActivity(new Intent(this, MoreActivity.class));
                break;
            case CANCEL_JOB:
                cancelling = true;
                UpdateService.cancel(this);
                render();
                break;
            default:
                break;
        }
    }
}
