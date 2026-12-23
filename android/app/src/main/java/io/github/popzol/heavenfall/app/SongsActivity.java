package io.github.popzol.heavenfall.app;

import android.app.Activity;
import android.app.Dialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.OpenableColumns;
import android.text.InputFilter;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.mh4u.port.HeavenfallScreens;
import com.mh4u.port.R;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import io.github.popzol.heavenfall.GameOpen;
import io.github.popzol.heavenfall.LauncherMod;
import io.github.popzol.heavenfall.ModOrder;
import io.github.popzol.heavenfall.ModSongs;
import io.github.popzol.heavenfall.ScreenTexts;
import io.github.popzol.heavenfall.SongLibrary;
import io.github.popzol.heavenfall.SongNames;
import io.github.popzol.heavenfall.SongProblem;
import io.github.popzol.heavenfall.SongSettings;
import io.github.popzol.heavenfall.SongsPresenter;
import io.github.popzol.heavenfall.Text;

/**
 * More > My songs: the player's own songs, each with Rename and Remove, how many of the slots they take, and Add: the
 * system's picker for an audio file or a video, how the song repeats, then its making under a bar with Cancel
 * ({@link SongJob}, which goes on if the player leaves the page). The library is read and changed off the main thread.
 */
public final class SongsActivity extends ScreenActivity implements SongJob.Listener {
    private static final int PICK = 1;
    private static final String PICKED = "picked", PICKED_TITLE = "picked_title", NAMING = "naming", TYPED = "typed";
    private static final ExecutorService LIBRARY = Executors.newSingleThreadExecutor();

    private final Handler main = new Handler(Looper.getMainLooper());
    private final List<Button> rowButtons = new ArrayList<>();
    private SongSettings settings;
    private List<SongLibrary.Song> songs;   // null until read
    private Text damaged;                   // why the record of the songs cannot be read or changed; null when it can
    private Boolean modPlays;               // whether the installed mod plays songs; null until read
    private boolean off, destroyed;
    // what is being asked, kept when Android makes the page again (a dark theme, a font size, a language)
    private Uri picked;                     // the file whose loop is asked
    private String pickedTitle;
    private int naming = -1;                // the slot whose title is typed
    private EditText typed;
    private Dialog asking;

    private TextView count, warning, state;
    private LinearLayout list, jobRow;
    private BarView bar;
    private ProgressBar busy;
    private Button cancel, add, back;

    /** A change of the library; the sentence it answers with, or null. */
    private interface Change {
        Text run(SongLibrary library) throws IOException;
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        settings = Config.songs(this);
        LinearLayout page = column();
        int pad = dp(14);
        page.setPadding(pad * 2, pad, pad * 2, pad);
        LinearLayout head = row();
        TextView title = title(str(SongsPresenter.TITLE));
        title.setId(R.id.hf_title);
        head.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        count = text("", 15, HeavenfallScreens.CREAM, false);
        head.addView(count);
        page.addView(head);
        page.addView(text(str(SongsPresenter.NEXT_START), 13, HeavenfallScreens.CREAM, false), wide(-1, 2));
        warning = text("", 13, HeavenfallScreens.ALERT, false);
        page.addView(warning, wide(-1, 2));

        list = column();
        list.setId(R.id.hf_songs_list);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(list);
        LinearLayout.LayoutParams rest = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1);
        rest.topMargin = dp(8);
        page.addView(scroll, rest);

        state = text("", 14, HeavenfallScreens.GOLD, false);
        state.setId(R.id.hf_songs_state);
        page.addView(state, wide(-1, 6));
        jobRow = row();
        bar = new BarView(this);
        busy = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        busy.setIndeterminate(true);
        jobRow.addView(bar, new LinearLayout.LayoutParams(0, dp(16), 1));
        jobRow.addView(busy, new LinearLayout.LayoutParams(0, dp(16), 1));
        cancel = button(str(ScreenTexts.CANCEL), false);
        cancel.setOnClickListener(v -> SongJob.get().cancel());
        LinearLayout.LayoutParams side = new LinearLayout.LayoutParams(dp(140), dp(46));
        side.leftMargin = dp(12);
        jobRow.addView(cancel, side);
        page.addView(jobRow, wide(-1, 4));

        LinearLayout buttons = row();
        buttons.setGravity(Gravity.CENTER);
        add = button(str(SongsPresenter.ADD), true);
        add.setId(R.id.hf_songs_add);
        add.setOnClickListener(v -> pick());
        back = button(str(ScreenTexts.BACK), false);
        back.setId(R.id.hf_back);
        back.setOnClickListener(v -> finish());
        for (Button b : new Button[] {add, back}) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(dp(200), dp(48));
            lp.setMargins(dp(6), 0, dp(6), 0);
            buttons.addView(b, lp);
        }
        page.addView(buttons, wide(-1, 8));
        showPage(page);
        render();
        if (saved == null) return;
        Uri file = saved.getParcelable(PICKED);
        if (file != null) askAbout(file, saved.getString(PICKED_TITLE));
        else if (saved.getInt(NAMING, -1) >= 0) askName(saved.getInt(NAMING), saved.getString(TYPED));
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putParcelable(PICKED, picked);
        out.putString(PICKED_TITLE, pickedTitle);
        out.putInt(NAMING, naming);
        if (typed != null) out.putString(TYPED, typed.getText().toString());
    }

    @Override
    protected void onResume() {
        super.onResume();
        SongJob.get().listen(this);
        onSongJob();   // (idle, it reads the songs too)
        if (SongJob.get().stage() != SongJob.Stage.IDLE) change(null);
    }

    @Override
    protected void onPause() {
        SongJob.get().forget(this);
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        if (asking != null) asking.dismiss();
        if (isFinishing()) SongJob.get().say(null);
        super.onDestroy();
    }

    // ---- the list

    /**
     * Runs {@code change} (null: none), puts right what a stop left ({@link SongJob#tidy}) and reads the songs again, off
     * the main thread. No change with the game open: it may have been opened since the question.
     */
    private void change(Change change) {
        if (change != null && gameOpen()) return;
        Context c = getApplicationContext();
        Boolean plays = modPlays;
        LIBRARY.execute(() -> {
            SongLibrary library = SongJob.library(c);
            Text said = null, unread = null, lost = null;
            List<SongLibrary.Song> now;
            try {
                if (change != null) said = change.run(library);
            } catch (SongLibrary.DamagedException e) {
                Log.w("Heavenfall", "songs: " + e.getMessage());   // (said by the page below)
            } catch (IOException | RuntimeException e) {
                Log.e("Heavenfall", "songs: the change was not kept", e);
                said = SongProblem.FAILED.text(settings);
            }
            try {
                now = SongJob.tidy(c);
                lost = SongJob.takeCut(c, now);
            } catch (SongLibrary.DamagedException e) {
                Log.w("Heavenfall", "songs: " + e.getMessage());
                unread = SongsPresenter.damaged(e.later);
                now = library.played();
            } catch (IOException | RuntimeException e) {
                Log.e("Heavenfall", "songs: what a stop left was not put right", e);
                said = SongProblem.FAILED.text(settings);
                now = library.played();
            }
            File home = Locations.home(c);
            boolean isOff = ModOrder.isOff(LauncherMod.modsFolder(home), LauncherMod.SONGS);
            boolean modReads = plays != null ? plays : ModSongs.plays(LauncherMod.modDir(home), settings);
            Text told = said, why = unread, cut = lost;
            List<SongLibrary.Song> read = now;
            main.post(() -> {
                if (cut != null && SongJob.get().stage() == SongJob.Stage.IDLE) SongJob.get().say(cut);
                if (destroyed) return;
                songs = read;
                damaged = why;
                off = isOff;
                modPlays = modReads;
                if (cut != null) showJob();
                if (told != null) Toast.makeText(this, str(told), Toast.LENGTH_LONG).show();
                render();
            });
        });
    }

    private void render() {
        boolean idle = SongJob.get().stage() == SongJob.Stage.IDLE;
        int focused = rowButtons.indexOf(getCurrentFocus());   // (a pad keeps its place across a redraw)
        rowButtons.clear();
        list.removeAllViews();
        List<SongLibrary.Song> shown = songs == null ? new ArrayList<>() : songs;
        count.setText(songs == null ? "" : str(SongsPresenter.count(shown, settings)));
        boolean full = SongsPresenter.full(shown, settings);
        List<String> warnings = new ArrayList<>();
        if (damaged != null) warnings.add(str(damaged));
        if (modPlays != null && !modPlays) warnings.add(str(SongsPresenter.OLD_MOD));
        if (off) warnings.add(str(SongsPresenter.OFF));
        if (full) warnings.add(str(SongProblem.FULL.text(settings)));
        warning.setText(String.join("\n", warnings));
        warning.setVisibility(warnings.isEmpty() ? View.GONE : View.VISIBLE);
        if (songs != null && shown.isEmpty() && damaged == null) list.addView(text(str(SongsPresenter.NONE), 15, HeavenfallScreens.CREAM, false));
        for (SongLibrary.Song song : shown) list.addView(songRow(song), wide(-1, 6));
        enable(add, idle && songs != null && damaged == null && !full);
        List<View> order = new ArrayList<>();
        if (focused >= 0 && focused < rowButtons.size()) order.add(rowButtons.get(focused));
        order.add(add);
        order.add(cancel);
        order.add(back);
        focusFirstUsable(order.toArray(new View[0]));
    }

    private View songRow(SongLibrary.Song song) {
        LinearLayout row = row();
        row.setBackground(HeavenfallScreens.plate(this, HeavenfallScreens.PANEL, 6));
        row.setPadding(dp(12), dp(6), dp(8), dp(6));
        LinearLayout names = column();
        names.addView(text(song.name, 16, HeavenfallScreens.CREAM, true));
        if (song.broken) names.addView(text(str(SongsPresenter.BROKEN), 12, HeavenfallScreens.ALERT, false));
        else if (!song.title.equals(song.name)) names.addView(text(song.title, 12, HeavenfallScreens.CREAM, false));
        row.addView(names, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        if (damaged != null) return row;   // (nothing that would write over the record)
        Button rename = button(str(SongsPresenter.RENAME), false), remove = button(str(SongsPresenter.REMOVE), false);
        rename.setOnClickListener(v -> askName(song.slot, song.title));
        remove.setOnClickListener(v -> askRemove(song));
        for (Button b : new Button[] {rename, remove}) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(dp(130), dp(46));
            lp.leftMargin = dp(8);
            row.addView(b, lp);
            rowButtons.add(b);
        }
        return row;
    }

    private void askRemove(SongLibrary.Song song) {
        if (gameOpen()) return;
        HeavenfallScreens.notice(this, str(SongsPresenter.REMOVE_TITLE), str(SongsPresenter.removeText(song)),
                new HeavenfallScreens.Choice(str(SongsPresenter.REMOVE), true, () -> change(library -> {
                    library.remove(song.slot);
                    return null;
                })),
                new HeavenfallScreens.Choice(str(ScreenTexts.CANCEL), false, null));
    }

    private void askName(int slot, String title) {
        if (gameOpen()) return;
        Dialog dialog = new Dialog(this);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout box = column();
        box.setBackground(HeavenfallScreens.plate(this, HeavenfallScreens.WINE, 8));
        box.setPadding(dp(22), dp(14), dp(22), dp(16));
        box.addView(title(str(SongsPresenter.RENAME)));
        EditText name = new EditText(this);
        name.setSingleLine(true);
        name.setFilters(new InputFilter[] {new InputFilter.LengthFilter(SongNames.MAX_TITLE)});
        name.setTextColor(HeavenfallScreens.CREAM);
        name.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        name.setBackground(HeavenfallScreens.plate(this, HeavenfallScreens.PANEL, 6));
        name.setPadding(dp(10), dp(8), dp(10), dp(8));
        name.setText(title);
        name.selectAll();
        box.addView(name, wide(-1, 10));
        LinearLayout buttons = row();
        Button save = button(str(SongsPresenter.SAVE), true), no = button(str(ScreenTexts.CANCEL), false);
        save.setOnClickListener(v -> {
            dialog.dismiss();
            String now = name.getText().toString();
            change(library -> {
                library.rename(slot, now);
                return null;
            });
        });
        no.setOnClickListener(v -> dialog.dismiss());
        for (Button b : new Button[] {save, no}) {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(48), 1);
            lp.setMargins(dp(5), 0, dp(5), 0);
            buttons.addView(b, lp);
        }
        box.addView(buttons, wide(-1, 12));
        dialog.setContentView(box);
        Window w = dialog.getWindow();
        if (w != null) {
            w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            w.setLayout(Math.min(dp(600), (int) (getResources().getDisplayMetrics().widthPixels * .92f)),
                    WindowManager.LayoutParams.WRAP_CONTENT);
            w.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        }
        naming = slot;
        typed = name;
        asking = dialog;
        dialog.setOnDismissListener(d -> {
            if (destroyed) return;   // (the page is made again: what was typed is kept)
            naming = -1;
            typed = null;
        });
        dialog.show();
        name.requestFocus();
    }

    // ---- adding

    private void pick() {
        if (gameOpen()) return;
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"audio/*", "video/*", "application/ogg"});
        try {
            startActivityForResult(i, PICK);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, str(SongsPresenter.NO_PICKER), Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK || result != Activity.RESULT_OK || data == null || data.getData() == null) return;
        askAbout(data.getData(), null);
    }

    /** Asks how {@code file} repeats; {@code title} null: its name is read first. */
    private void askAbout(Uri file, String title) {
        picked = file;
        pickedTitle = title;
        if (title != null) {
            askLoop(file, title);
            return;
        }
        LIBRARY.execute(() -> {
            String name = SongNames.titleOfFile(nameOf(file));
            main.post(() -> {
                if (destroyed || !file.equals(picked)) return;
                pickedTitle = name;
                askLoop(file, name);
            });
        });
    }

    private void askLoop(Uri file, String title) {
        asking = HeavenfallScreens.notice(this, str(SongsPresenter.LOOP_TITLE), str(SongsPresenter.LOOP_TEXT),
                new HeavenfallScreens.Choice(str(SongsPresenter.LOOP_WHOLE), true, () -> start(file, title, false)),
                new HeavenfallScreens.Choice(str(SongsPresenter.LOOP_AUTO), false, () -> start(file, title, true)),
                new HeavenfallScreens.Choice(str(ScreenTexts.CANCEL), false, () -> picked = null));
    }

    private void start(Uri file, String title, boolean auto) {
        picked = null;
        Text why = SongJob.get().start(this, file, title, auto);
        if (why != null) Toast.makeText(this, str(why), Toast.LENGTH_LONG).show();
    }

    /** The file's name as its provider shows it; the address' last part when it gives none. */
    private String nameOf(Uri file) {
        try (Cursor c = getContentResolver().query(file, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0);
        } catch (RuntimeException e) {
            Log.w("Heavenfall", "songs: the file has no name: " + e);
        }
        return file.getLastPathSegment();
    }

    @Override
    public void onSongJob() {
        showJob();
        if (SongJob.get().stage() == SongJob.Stage.IDLE) change(null);
        else enable(add, false);
    }

    private void showJob() {
        SongJob job = SongJob.get();
        SongJob.Stage stage = job.stage();
        boolean idle = stage == SongJob.Stage.IDLE, known = stage == SongJob.Stage.READING && job.permille() >= 0;
        jobRow.setVisibility(idle ? View.GONE : View.VISIBLE);
        bar.setVisibility(known ? View.VISIBLE : View.GONE);
        busy.setVisibility(known ? View.GONE : View.VISIBLE);
        if (known) bar.setPermille(job.permille());
        enable(cancel, stage == SongJob.Stage.READING || stage == SongJob.Stage.MAKING);
        if (stage == SongJob.Stage.READING) state.setText(str(SongsPresenter.READING));
        if (stage == SongJob.Stage.MAKING) state.setText(str(SongsPresenter.MAKING));
        if (stage == SongJob.Stage.STOPPING) state.setText(str(SongsPresenter.STOPPING));
        if (idle) state.setText(job.outcome() == null ? "" : str(job.outcome()));
        state.setVisibility(state.length() == 0 ? View.GONE : View.VISIBLE);
    }

    // ---- small things

    private boolean gameOpen() {
        if (!GameOpen.isOpen()) return false;
        Toast.makeText(this, str(SongsPresenter.GAME_OPEN), Toast.LENGTH_LONG).show();
        return true;
    }

    private static void enable(Button b, boolean on) {
        b.setEnabled(on);
        b.setAlpha(on ? 1f : 0.5f);
    }

    private LinearLayout row() {
        LinearLayout l = new LinearLayout(this);
        l.setGravity(Gravity.CENTER_VERTICAL);
        return l;
    }
}
