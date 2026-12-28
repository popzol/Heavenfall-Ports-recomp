package io.github.popzol.heavenfall.app;

import android.content.Intent;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.mh4u.port.HeavenfallScreens;
import com.mh4u.port.R;

import java.util.List;

import io.github.popzol.heavenfall.HomeModel;
import io.github.popzol.heavenfall.HomePresenter;
import io.github.popzol.heavenfall.HomeRequest;
import io.github.popzol.heavenfall.Languages;
import io.github.popzol.heavenfall.MorePresenter;
import io.github.popzol.heavenfall.ScreenTexts;
import io.github.popzol.heavenfall.Skipped;
import io.github.popzol.heavenfall.StartChoice;
import io.github.popzol.heavenfall.Text;

/**
 * More, in three groups side by side, each under its title: Your save (Import save, Export save, Undo the import while
 * its copy is there, Save folder, DLC and event quests), Game and mod (the game folder, MH XX, MH4G, My songs, Check for updates,
 * Reinstall, Build again) and App (the language, the controllers, Share the log, Credits and licences). Only the
 * entries the home model enables take a tap; the others are drawn dim with why. Reinstall, Build again and Undo the
 * import ask first; the first two start the update job and leave the screen for Home's bar. Home may open it with a
 * request the options left ({@link #EXTRA_REQUEST}): that entry runs at once, as a tap on it.
 */
public final class MoreActivity extends ScreenActivity implements SongJob.Listener {
    /** The entry to run as the screen opens (a {@link HomeRequest.Kind}'s name). */
    static final String EXTRA_REQUEST = "io.github.popzol.heavenfall.MORE_REQUEST";
    private Snapshot snapshot;
    private LinearLayout columns;
    private boolean destroyed;
    private String request;
    private Button back;   // heavenfall (A22): the rows' buttons and Back are the pad's focus
    private final java.util.List<Button> rowButtons = new java.util.ArrayList<>();

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        request = getIntent().getStringExtra(EXTRA_REQUEST);
        getIntent().removeExtra(EXTRA_REQUEST);
        LinearLayout page = column();
        int pad = dp(14);
        page.setPadding(pad * 2, pad, pad * 2, pad);
        TextView title = title(str(ScreenTexts.MORE_TITLE));
        title.setId(R.id.hf_title);
        page.addView(title);

        columns = new LinearLayout(this);
        columns.setId(R.id.hf_more_list);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(columns);
        page.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        back = button(str(ScreenTexts.BACK), false);
        back.setId(R.id.hf_back);
        back.setOnClickListener(v -> finish());
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER);
        row.addView(back, new LinearLayout.LayoutParams(dp(160), dp(48)));
        row.setPadding(0, dp(8), 0, 0);
        page.addView(row);
        showPage(page);
    }

    @Override
    protected void onResume() {
        super.onResume();
        SongJob.get().listen(this);
        refresh();
    }

    @Override
    protected void onPause() {
        SongJob.get().forget(this);
        super.onPause();
    }

    /** A song being made holds back the entries that end the app: they come back when it is done. */
    @Override
    public void onSongJob() {
        if (SongJob.get().stage() == SongJob.Stage.IDLE) refresh();
    }

    private void refresh() {
        Snapshot.load(this, s -> {
            if (destroyed) return;
            snapshot = s;
            render();
            runRequest();
        });
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        super.onDestroy();
    }

    private void render() {
        int focused = rowButtons.indexOf(getCurrentFocus());   // heavenfall (A22): the pad keeps its place across a redraw
        rowButtons.clear();
        columns.removeAllViews();
        List<MorePresenter.Group> groups = MorePresenter.groups(snapshot.output);
        for (int g = 0; g < groups.size(); g++) {
            MorePresenter.Group group = groups.get(g);
            LinearLayout column = column();
            column.setPadding(g == 0 ? 0 : dp(10), 0, g == groups.size() - 1 ? 0 : dp(10), 0);
            column.addView(text(str(group.title), 15, HeavenfallScreens.GOLD, true), wide(-1, 4));
            for (MorePresenter.Row r : group.rows) {
                String label = str(r.label);
                if (r.entry == HomeModel.More.LANGUAGE) {
                    label += ": " + str(Languages.label(LanguageSetting.get(this)));
                }
                Button b = button(label, false);
                b.setEnabled(r.enabled);
                b.setAlpha(r.enabled ? 1f : 0.5f);
                b.setOnClickListener(v -> run(r.press()));
                rowButtons.add(b);
                column.addView(b, wide(-1, 8));
                if (r.unavailable != null) {
                    column.addView(text(str(r.unavailable), 12, HeavenfallScreens.CREAM, false), wide(-1, 2));
                }
            }
            columns.addView(column, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        }
        // BEGIN heavenfall (A22): the focus: the row the pad was on, else the first row that takes a tap, else Back
        java.util.List<Button> order = new java.util.ArrayList<>();
        if (focused >= 0 && focused < rowButtons.size()) order.add(rowButtons.get(focused));
        order.addAll(rowButtons);
        order.add(back);
        focusFirstUsable(order.toArray(new View[0]));
        // END heavenfall
    }

    /** Home's request (the options' Build the game code or Game folder): its entry, once, if it takes a tap now. */
    private void runRequest() {
        if (request == null) return;
        HomeModel.More entry = null;
        for (HomeRequest.Kind k : HomeRequest.Kind.values()) if (k.name().equals(request)) entry = MorePresenter.entryFor(k);
        request = null;
        if (entry == null) return;
        for (MorePresenter.Row r : MorePresenter.rows(snapshot.output)) {
            if (r.entry != entry) continue;
            if (r.enabled) run(r.press());
            else Toast.makeText(this, str(r.label) + ": " + str(r.unavailable), Toast.LENGTH_LONG).show();
        }
    }

    private void run(MorePresenter.Command command) {
        switch (command) {
            case IMPORT_SAVE:
                startActivity(HeavenfallScreens.saveImportIntent(this));
                break;
            case EXPORT_SAVE:
                startActivity(HeavenfallScreens.saveExportIntent(this));
                break;
            case SAVE_FOLDER:
                startActivity(HeavenfallScreens.saveFolderIntent(this));
                break;
            case EVENT_QUESTS:
                startActivity(HeavenfallScreens.eventQuestsIntent(this));
                break;
            case CONFIRM_UNDO_IMPORT:
                HeavenfallScreens.notice(this, str(MorePresenter.confirmTitle(command)), str(MorePresenter.confirmText(command)),
                        new HeavenfallScreens.Choice(str(ScreenTexts.CONTINUE), true, () -> {
                            String why = HeavenfallScreens.undoImport(this);
                            if (why != null) Toast.makeText(this, why, Toast.LENGTH_LONG).show();
                        }),
                        new HeavenfallScreens.Choice(str(ScreenTexts.CANCEL), false, null));
                break;
            case CHOOSE_FOLDER:
                Actions.chooseFolder(this, this::refresh);
                break;
            case OPEN_XX:
            case OPEN_MH4G:
                startActivity(new Intent(this, OptionalGameActivity.class)
                        .putExtra(OptionalGameActivity.MH4G, command == MorePresenter.Command.OPEN_MH4G));
                break;
            case OPEN_SONGS:
                startActivity(new Intent(this, SongsActivity.class));
                break;
            case CONFIRM_REINSTALL:
            case CONFIRM_REBUILD:
                confirm(command);
                break;
            case CHOOSE_LANGUAGE:
                LanguageSetting.set(this, LanguageSetting.next(LanguageSetting.get(this)));
                recreate();
                break;
            case OPEN_CONTROLLERS:
                Actions.openControllerOptions(this);   // heavenfall (A22): the one place A15 / A16 point at the options
                break;
            case OPEN_CREDITS:
                startActivity(HeavenfallScreens.licensesIntent(this));
                break;
            case SHARE_LOG:
                startActivity(HeavenfallScreens.logShareIntent(this));
                break;
            case CHECK_UPDATES:
                // BEGIN heavenfall: a skipped update is offered again, and Home asks for the latest releases once more
                Skipped.clear(Locations.skippedFile(this));
                UpdateChecker.requestRecheck();
                finish();
                // END heavenfall
                break;
            default:
                break;
        }
    }

    private void confirm(MorePresenter.Command command) {
        if (snapshot == null) return;
        Snapshot selected = snapshot;
        StartChoice choice = command == MorePresenter.Command.CONFIRM_REINSTALL ? StartChoice.reinstall(selected.input)
                : StartChoice.rebuild(selected.input);
        String message = str(MorePresenter.confirmText(command));
        for (Text note : choice.removals(selected.input)) message += "\n\n" + str(note);
        HeavenfallScreens.notice(this, str(MorePresenter.confirmTitle(command)), message,
                new HeavenfallScreens.Choice(str(ScreenTexts.CONTINUE), true, () -> start(selected, choice)),
                new HeavenfallScreens.Choice(str(ScreenTexts.CANCEL), false, null));
    }

    private void start(Snapshot selected, StartChoice choice) {
        if (!choice.forceBuild && HomePresenter.asksToAllowInstalls(selected.input, SelfUpdate.canInstall(this))) {
            Actions.askAllowInstalls(this);
            return;
        }
        // (both entries build: Android's request to leave the app out of battery optimisation comes first, once)
        Actions.askBatteryThen(this, true, () -> {
            boolean started = Actions.start(this, selected.facts, choice);
            if (started) finish();
            return started;
        });
    }
}
