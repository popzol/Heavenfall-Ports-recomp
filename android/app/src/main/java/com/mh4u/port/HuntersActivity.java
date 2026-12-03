package com.mh4u.port;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import io.github.popzol.heavenfall.SavesText;
import io.github.popzol.heavenfall.app.HeavenfallNative;

/**
 * heavenfall: More, MH4U saves. The edition's own save and MH4U's, slot by slot: Bring a hunter of MH4U's into the own
 * save, Take one of the own save to MH4U (MH4U's files get only what MH4U knows, the rest waits in the sidecars beside
 * them and comes back with a Bring), the shared files both ways, and Restore MH4U's save (the last Take undone). The
 * work is the native saves layer's (SaveMove, heavenfall/jni/hf_saves.h): every file replaced is copied first, a
 * failure puts back what was written. A hunter is never replaced without the player's yes.
 */
public class HuntersActivity extends Activity {
    private static final int WINE = Color.rgb(38, 18, 14), PANEL = Color.rgb(26, 12, 9), CREAM = Color.rgb(240, 228, 200);
    private static final int GOLD = Color.rgb(226, 182, 92), BRONZE = Color.rgb(62, 38, 22), EDGE = Color.rgb(196, 150, 70);
    private static final int ALERT = Color.rgb(255, 150, 120);

    private boolean es, working;
    private LinearLayout list;
    private TextView status;

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
    }

    private TextView text(String s, int size, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private GradientDrawable plate(int fill, int r) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setStroke(dp(2), EDGE);
        d.setCornerRadius(dp(r));
        return d;
    }

    private Button button(String s, boolean main, boolean enabled, Runnable action) {
        Button b = new Button(this);
        b.setText(s);
        b.setAllCaps(false);
        b.setTextColor(enabled ? (main ? GOLD : CREAM) : Color.GRAY);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        if (main) b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setBackground(plate(BRONZE, 6));
        b.setPadding(dp(14), 0, dp(14), 0);
        b.setEnabled(enabled);
        b.setOnClickListener(v -> {
            if (!working) action.run();
        });
        return b;
    }

    private LinearLayout.LayoutParams row(float weight) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(weight > 0 ? 0 : LinearLayout.LayoutParams.MATCH_PARENT,
                dp(44), weight);
        lp.setMargins(dp(3), dp(3), dp(3), dp(3));
        return lp;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        es = Look.es();
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(plate(PANEL, 8));
        box.setPadding(dp(16), dp(12), dp(16), dp(12));
        TextView title = text(es ? "PARTIDAS DE MH4U" : "MH4U SAVES", 19, GOLD, true);
        title.setGravity(Gravity.CENTER);
        box.addView(title);
        TextView intro = text(es
                ? "Heavenfall guarda su propia partida. Trae un cazador de la partida de MH4U, o lleva uno a MH4U: MH4U recibe solo lo que conoce, lo demás espera junto a su partida y vuelve al traerlo. Todo lo que se reemplaza se copia antes."
                : "Heavenfall keeps its own save. Bring a hunter from MH4U's save, or take one to MH4U: MH4U gets only what it knows, the rest waits beside its save and comes back when you bring it. Everything replaced is copied first.",
                14, CREAM, false);
        intro.setPadding(0, dp(6), 0, dp(8));
        box.addView(intro);
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        box.addView(list);
        status = text("", 14, GOLD, false);
        status.setPadding(0, dp(8), 0, dp(4));
        box.addView(status);
        Button back = button(es ? "Volver" : "Back", false, true, this::finish);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(44));
        lp.gravity = Gravity.CENTER_HORIZONTAL;
        box.addView(back, lp);

        ScrollView scroll = new ScrollView(this);
        LinearLayout page = new LinearLayout(this);
        page.setGravity(Gravity.CENTER);
        page.setBackgroundColor(WINE);
        page.setPadding(dp(32), dp(16), dp(32), dp(16));
        int room = getResources().getDisplayMetrics().widthPixels - dp(64);
        page.addView(box, new LinearLayout.LayoutParams(Math.min(dp(680), room), LinearLayout.LayoutParams.WRAP_CONTENT));
        scroll.addView(page);
        scroll.setBackgroundColor(WINE);
        setContentView(scroll);
        refresh();
    }

    /** The slots read again (off the screen's thread) and the list made from them. */
    private void refresh() {
        working = true;
        status.setTextColor(GOLD);
        status.setText(es ? "Leyendo las partidas..." : "Reading the saves...");
        new Thread(() -> {
            SavesText slots = SaveFolder.installedOwnId(this) < 0 ? null
                    : SaveMove.run(this, HeavenfallNative.SAVES_SLOTS, 0, false);
            runOnUiThread(() -> {
                working = false;
                if (!isFinishing()) show(slots);
            });
        }).start();
    }

    private void show(SavesText s) {
        list.removeAllViews();
        status.setText("");
        if (s == null) {
            say(es ? "El mod instalado juega en la partida de MH4U: no hay nada que traer ni llevar."
                   : "The installed mod plays on MH4U's save: there is nothing to bring or take.", true);
            return;
        }
        if (s.code() != 0) {
            say((es ? "No se pudieron leer las partidas (" : "The saves could not be read (") + s.code() + ").", true);
            return;
        }
        boolean world = s.number("world", 0) == 1, mh4u = s.number("mh4u", 0) == 1;
        for (int slot = 1; slot <= 3; slot++) {
            final int n = slot;
            SavesText.Side theirs = s.side(slot, "mh4u"), ours = s.side(slot, "own");
            TextView head = text((es ? "Ranura " : "Slot ") + slot, 16, GOLD, true);
            head.setPadding(0, dp(8), 0, 0);
            list.addView(head);
            list.addView(text("MH4U: " + theirs.line(es) + "\nHeavenfall: " + ours.line(es), 14, CREAM, false));
            LinearLayout buttons = new LinearLayout(this);
            buttons.setOrientation(LinearLayout.HORIZONTAL);
            buttons.addView(button(es ? "Traer de MH4U" : "Bring from MH4U", true, theirs.hunter(),
                    () -> bring(n, theirs, ours)), row(1));
            buttons.addView(button(es ? "Llevar a MH4U" : "Take to MH4U", false, ours.hunter() && mh4u,
                    () -> take(n, ours, false)), row(1));
            list.addView(buttons);
        }
        TextView shared = text(es ? "Misiones, tarjetas y Felyne" : "Quests, cards and Palico", 16, GOLD, true);
        shared.setPadding(0, dp(10), 0, 0);
        list.addView(shared);
        LinearLayout common = new LinearLayout(this);
        common.setOrientation(LinearLayout.HORIZONTAL);
        common.addView(button(es ? "Traer de MH4U" : "Bring from MH4U", false, world && mh4u,
                () -> ask(es ? "TRAER DE MH4U" : "BRING FROM MH4U",
                        es ? "Las misiones de evento, las tarjetas de gremio, el Felyne y el sistema de MH4U reemplazan los de Heavenfall. Lo que se reemplaza se copia antes."
                           : "MH4U's event quests, guild cards, Palico and system file replace Heavenfall's. What is replaced is copied first.",
                        () -> work(HeavenfallNative.SAVES_BRING_COMMON, 0, false))), row(1));
        common.addView(button(es ? "Llevar a MH4U" : "Take to MH4U", false, world && mh4u,
                () -> ask(es ? "LLEVAR A MH4U" : "TAKE TO MH4U",
                        es ? "Las misiones de evento, las tarjetas de gremio, el Felyne y el sistema de Heavenfall reemplazan los de MH4U. Restaurar la partida de MH4U lo deshace."
                           : "Heavenfall's event quests, guild cards, Palico and system file replace MH4U's. Restore MH4U's save undoes it.",
                        () -> work(HeavenfallNative.SAVES_EXPORT_COMMON, 0, false))), row(1));
        list.addView(common);
        boolean undo = !s.get("undo").isEmpty();
        list.addView(button(es ? "Restaurar la partida de MH4U" : "Restore MH4U's save", false, undo,
                () -> ask(es ? "RESTAURAR LA PARTIDA DE MH4U" : "RESTORE MH4U'S SAVE",
                        es ? "La partida de MH4U vuelve a como estaba antes de la última vez que llevaste algo (" + s.get("undo")
                             + "). Lo que tiene ahora se copia antes."
                           : "MH4U's save goes back to how it was before the last time you took something to it (" + s.get("undo")
                             + "). What it holds now is copied first.",
                        () -> work(HeavenfallNative.SAVES_UNDO, 0, false))), row(0));
    }

    private void bring(int slot, SavesText.Side theirs, SavesText.Side ours) {
        if (!"empty".equals(ours.state)) {   // a hunter (or a file that does not read) is replaced only with a yes
            ask(es ? "¿REEMPLAZAR EL CAZADOR?" : "REPLACE THE HUNTER?",
                    (es ? "La ranura " + slot + " de Heavenfall tiene " + ours.line(es) + ". ¿Reemplazarlo por " + theirs.line(es)
                          + " de MH4U? Se copia antes."
                        : "Heavenfall's slot " + slot + " holds " + ours.line(es) + ". Replace it with MH4U's " + theirs.line(es)
                          + "? It is copied first."),
                    () -> work(HeavenfallNative.SAVES_BRING, slot, true));
            return;
        }
        work(HeavenfallNative.SAVES_BRING, slot, false);
    }

    private void take(int slot, SavesText.Side ours, boolean yes) {
        working = true;
        status.setTextColor(GOLD);
        status.setText(es ? "Trabajando..." : "Working...");
        new Thread(() -> {
            SavesText t = SaveMove.run(this, HeavenfallNative.SAVES_EXPORT, slot, yes);
            runOnUiThread(() -> {
                working = false;
                if (isFinishing()) return;
                if (t.code() == SavesText.TAKEN && !yes) {   // MH4U's slot holds a hunter: asked, then going back asked
                    String what = t.number("other", 0) == 1
                            ? (es ? "La ranura " + slot + " de MH4U tiene otro cazador. ¿Reemplazarlo por " + ours.line(es)
                                    + "? Se copia antes, y Restaurar la partida de MH4U lo devuelve."
                                  : "MH4U's slot " + slot + " holds another hunter. Replace it with " + ours.line(es)
                                    + "? It is copied first, and Restore MH4U's save brings it back.")
                            : (es ? "La ranura " + slot + " de MH4U tiene a este cazador. ¿Reemplazarlo por el de Heavenfall?"
                                  : "MH4U's slot " + slot + " holds this hunter. Replace it with Heavenfall's?");
                    if (t.number("newer", 0) == 1)
                        what += es ? "\n\nEl de MH4U tiene más tiempo de juego: llevarlo es volver atrás en MH4U."
                                   : "\n\nMH4U's has more play time: taking this one is going back in time in MH4U.";
                    status.setText("");
                    ask(es ? "¿REEMPLAZAR EL CAZADOR DE MH4U?" : "REPLACE MH4U'S HUNTER?", what, () -> take(slot, ours, true));
                    return;
                }
                said(t.exportNotice(false, es));
            });
        }).start();
    }

    /** An operation off the screen's thread, what it ended with said, the slots read again. */
    private void work(int op, int slot, boolean yes) {
        working = true;
        status.setTextColor(GOLD);
        status.setText(es ? "Trabajando..." : "Working...");
        new Thread(() -> {
            SavesText t = SaveMove.run(this, op, slot, yes);
            runOnUiThread(() -> {
                working = false;
                if (isFinishing()) return;
                boolean bring = op == HeavenfallNative.SAVES_BRING || op == HeavenfallNative.SAVES_BRING_COMMON;
                said(bring ? t.bringNotice(op == HeavenfallNative.SAVES_BRING_COMMON, es)
                           : t.exportNotice(op == HeavenfallNative.SAVES_UNDO, es));
            });
        }).start();
    }

    private void said(String[] notice) {
        status.setText("");
        Look.notice(this, notice[0], notice[1], new Look.Choice(es ? "Entendido" : "OK", true, this::refresh));
    }

    private void ask(String title, String body, Runnable yes) {
        Look.notice(this, title, body, new Look.Choice(es ? "Sí" : "Yes", true, yes),
                new Look.Choice(es ? "Cancelar" : "Cancel", false, null));
    }

    private void say(String text, boolean bad) {
        status.setTextColor(bad ? ALERT : GOLD);
        status.setText(text);
    }
}
