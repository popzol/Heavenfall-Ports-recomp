package com.mh4u.port;

import android.Manifest;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

/**
 * Settings -> Save folder (and the start gate's "Choose folder"): where the save is kept. The change is not made here:
 * the game holds the save in memory and could write it at any moment, so the choice waits in
 * save_folder_pending.txt and the app restarts; SaveFolder.applyPending copies the saves before the game runs again.
 * gate() is the start gate GameFolderActivity runs before the game: the folder gone, the permission lost, an empty
 * folder that had a save, two versions left by a sync app, the save open elsewhere. The same screens and texts as MHGU
 * for Android's. An imported save (SaveActivity) is applied there too, with a notice of what came in.
 */
public class SaveFolderActivity extends Activity {
    static final String EXTRA_GATE = "gate";  // (opened by the start gate: the game isn't running, Cancel goes back to it)
    private static final int PICK = 1, ACCESS = 2;

    private boolean es, waitingAccess, committed, gate;
    private TextView status, now;
    private Button choose, own;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        es = Look.es();
        gate = getIntent().getBooleanExtra(EXTRA_GATE, false);
        int pad = Look.dp(this, 14);
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setPadding(pad * 2, Look.dp(this, 8), pad * 2, Look.dp(this, 6));

        TextView title = Look.text(this, es ? "CARPETA DE PARTIDAS" : "SAVE FOLDER", 20, Look.GOLD, true);
        title.setGravity(Gravity.CENTER);
        page.addView(title);
        // (an SD card only from Android 11: before, Android lets no app write on a removable card outside its own folder,
        // and the folder browser offers a card only when the game can write in it)
        boolean card = Build.VERSION.SDK_INT >= 30;
        TextView intro = Look.text(this, es
                ? (card ? "Guarda tu partida en la carpeta que elijas: en este dispositivo, en su tarjeta SD o en una que una app de "
                          + "sincronización comparta con tus otros dispositivos."
                        : "Guarda tu partida en la carpeta que elijas: en este dispositivo o en una que una app de sincronización "
                          + "comparta con tus otros dispositivos.")
                : (card ? "Keep your save in a folder of your choice: on this device, on its SD card, or in one a sync app shares "
                          + "with your other devices."
                        : "Keep your save in a folder of your choice: on this device, or in one a sync app shares with your other "
                          + "devices."), 14, Look.TEXT, false);
        intro.setGravity(Gravity.CENTER);
        intro.setPadding(0, Look.dp(this, 2), 0, Look.dp(this, 4));
        page.addView(intro);
        now = Look.text(this, "", 14, Look.GOLD, true);
        now.setGravity(Gravity.CENTER);
        now.setPadding(0, 0, 0, Look.dp(this, 8));
        page.addView(now);

        LinearLayout columns = new LinearLayout(this);
        columns.setOrientation(LinearLayout.HORIZONTAL);
        columns.addView(column(es ? "CÓMO FUNCIONA" : "HOW IT WORKS", es
                ? "• Tu partida se copia a la carpeta antes de cambiar nada.\n"
                  + "• Si la carpeta ya tiene una partida, eliges cuál se queda; la otra queda guardada en una copia, en save_backups.\n"
                  + "• Las tarjetas de gremio, las misiones de evento y el Felyne van con ella.\n"
                  + "• El juego se reinicia para usar la carpeta: guarda antes."
                : "• Your save is copied to the folder before anything changes.\n"
                  + "• If the folder already has a save, you choose which one stays; the other is kept in a copy, in save_backups.\n"
                  + "• The guild cards, event quests and the Palico go with it.\n"
                  + "• The game restarts to use the folder: save first.", true),
                new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        columns.addView(column(es ? "EN DOS DISPOSITIVOS" : "ON TWO DEVICES", es
                ? "• Caza en uno a la vez.\n"
                  + "• Deja que la app de sincronización termine antes de abrir el juego en el otro.\n"
                  + "• Los dos comparten los mismos tres cazadores."
                : "• Hunt on one at a time.\n"
                  + "• Let the sync app finish before opening the game on the other.\n"
                  + "• Both share the same three hunters.", false),
                new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        page.addView(columns);

        ScrollView scroll = new ScrollView(this);
        scroll.setVerticalFadingEdgeEnabled(true);  // (1.2: a page taller than a 4:3 screen fades out above the buttons)
        scroll.setFadingEdgeLength(Look.dp(this, 28));
        scroll.addView(page);
        LinearLayout whole = new LinearLayout(this);
        whole.setOrientation(LinearLayout.VERTICAL);
        whole.setBackgroundColor(Look.PAGE);
        whole.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        status = Look.text(this, "", 14, Look.GOLD, false);
        status.setGravity(Gravity.CENTER);
        status.setPadding(pad * 2, Look.dp(this, 4), pad * 2, Look.dp(this, 4));
        status.setVisibility(View.GONE);  // (no room to lose on a 4:3 screen until there is a message)
        whole.addView(status);

        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER);
        row.setBaselineAligned(false);
        row.setPadding(pad, Look.dp(this, 8), pad, Look.dp(this, 10));  // (1.2: a gap above: the page scrolls under it, it isn't cut by it)
        choose = Look.button(this, "", true);
        choose.setOnClickListener(v -> choose());
        row.addView(choose, params(choose, 1.3f));
        own = Look.button(this, es ? "Usar la carpeta propia del juego" : "Use the game's own folder", false);
        own.setOnClickListener(v -> backToOwn());
        row.addView(own, params(own, 1.3f));
        Button leave = Look.button(this, es ? "Cancelar" : "Cancel", false);
        leave.setOnClickListener(v -> { if (gate) backToGate(); else finish(); });
        row.addView(leave, params(leave, 0.8f));
        whole.addView(row);
        whole.setOnApplyWindowInsetsListener((v, insets) -> {  // (the buttons stay above the system's bar)
            v.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(),
                    insets.getSystemWindowInsetBottom());
            return insets;
        });
        setContentView(whole);
        refresh();
        choose.requestFocus();  // (a console's pad: A presses it)
    }

    /** (1.2) A button's place that grows with its label (Look.fit: on a 4:3 screen a label of two lines was cut). */
    private LinearLayout.LayoutParams params(Button b, float weight) {
        LinearLayout.LayoutParams lp = Look.fit(this, b, weight > 0 ? 0 : LinearLayout.LayoutParams.WRAP_CONTENT, weight, 46);
        lp.setMargins(Look.dp(this, 6), 0, Look.dp(this, 6), 0);
        return lp;
    }

    private LinearLayout column(String title, String body, boolean framed) {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        if (framed) {
            c.setBackground(Look.plate(this, Look.PANEL, 6));
            c.setPadding(Look.dp(this, 14), Look.dp(this, 10), Look.dp(this, 14), Look.dp(this, 10));
        } else {
            c.setPadding(Look.dp(this, 18), 0, 0, 0);
        }
        c.addView(Look.text(this, title, 13, Look.GOLD, true));
        TextView t = Look.text(this, body, 13, Look.TEXT, false);
        t.setPadding(0, Look.dp(this, 4), 0, 0);
        t.setLineSpacing(Look.dp(this, 1), 1);
        c.addView(t);
        return c;
    }

    private void refresh() {
        File f = SaveFolder.chosen(this);
        now.setText(f == null ? (es ? "Ahora: la carpeta propia del juego" : "Now: the game's own folder")
                              : (es ? "Ahora: " : "Now: ") + shown(f));
        own.setVisibility(f == null ? View.GONE : View.VISIBLE);
        choose.setText(SaveFolder.hasAccess(this) ? (es ? "Elegir carpeta" : "Choose folder")
                                                  : (es ? "Dar permiso y elegir carpeta" : "Give permission and choose folder"));
    }

    /** A folder as the player knows it: from the storage's root. */
    private String shown(File f) {
        String p = f.getAbsolutePath(), root = android.os.Environment.getExternalStorageDirectory().getAbsolutePath();
        return p.startsWith(root + "/") ? p.substring(root.length() + 1) : p;
    }

    private void say(String s, boolean bad) {
        status.setTextColor(bad ? Look.ALERT : Look.GOLD);
        status.setText(s);
        status.setVisibility(View.VISIBLE);
    }

    // ---- the folder
    private void choose() {
        if (SaveFolder.hasAccess(this)) { browse(); return; }
        if (Build.VERSION.SDK_INT < 30) {
            requestPermissions(new String[] {Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE}, ACCESS);
            return;
        }
        waitingAccess = true;
        say(es ? "Activa el acceso a todos los archivos y vuelve. El juego solo escribe en la carpeta de partidas que elijas."
               : "Turn on access to all files and come back. The game only writes in the save folder you choose.", false);
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
        } catch (ActivityNotFoundException e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    /** From the start gate: the app opens again, and the gate looks at the folder again. */
    private void backToGate() {
        Intent launch = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (launch != null) {
            launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(launch);
        }
        finish();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (gate) backToGate();
        else super.onBackPressed();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
        // (the gate's "Give permission": once it is given and the folder is there, back to the game)
        File f = SaveFolder.chosen(this);
        if (gate && !committed && f != null && SaveFolder.hasAccess(this) && f.isDirectory() && f.canWrite()) {
            backToGate();
            return;
        }
        if (waitingAccess && SaveFolder.hasAccess(this)) {
            waitingAccess = false;
            status.setVisibility(View.GONE);
            browse();
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        refresh();
        if (code == ACCESS && SaveFolder.hasAccess(this)) browse();
    }

    private void browse() {
        File f = SaveFolder.chosen(this);
        File at = f != null ? (f.getName().equals(SaveFolder.SUB) ? f.getParentFile() : f) : null;
        FolderBrowser.open(this, at, es ? "ELIGE LA CARPETA DE PARTIDAS" : "CHOOSE THE SAVE FOLDER",
                SaveFolder::holdsSave,
                (dir, holds) -> holds ? (es ? "✓ Aquí hay una partida." : "✓ There is a save here.")
                                      : (es ? "Tu partida va en una carpeta llamada MH4U save, que se crea aquí."
                                            : "Your save goes in a folder named MH4U save, made here."),
                this::picked, this::systemPicker, true);
    }

    private void systemPicker() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK);
        } catch (ActivityNotFoundException e) {
            say(es ? "Este dispositivo no tiene selector de carpetas." : "This device has no folder picker.", true);
        }
    }

    @Override
    protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if (code != PICK || result != RESULT_OK || data == null || data.getData() == null) return;
        File dir = FolderBrowser.pathOf(data.getData());
        if (dir == null) {
            say(es ? "Ese lugar no tiene una carpeta real detrás. Usa una carpeta que tu app de sincronización mantenga en el teléfono."
                   : "That place has no real folder behind it. Use a folder your sync app keeps on the phone.", true);
            return;
        }
        picked(dir);
    }

    private void picked(File dir) {
        String no = SaveFolder.refusal(this, dir, es);
        if (no != null) { say(no, true); return; }
        File to = SaveFolder.resolve(dir), from = SaveFolder.active(this);
        if (to.equals(SaveFolder.chosen(this))) {
            say(es ? "Esa ya es tu carpeta de partidas." : "That is your save folder already.", false);
            return;
        }
        SaveFolder.Info there = SaveFolder.describe(to), here = SaveFolder.describe(from);
        String where = shown(to);
        if (there.valid && here.valid) {
            Look.notice(this, es ? "ESTA CARPETA YA TIENE UNA PARTIDA" : "THIS FOLDER ALREADY HAS A SAVE",
                    (es ? "En la carpeta: " : "In the folder: ") + SaveFolder.line(there, es) + "\n"
                    + (es ? "En este dispositivo: " : "On this device: ") + SaveFolder.line(here, es) + "\n\n"
                    + (es ? "La que no elijas queda guardada en una copia." : "The one you don't choose is kept in a copy."),
                    new Look.Choice(es ? "Usar la de la carpeta" : "Use the folder's", true, () -> commit(to, true)),
                    new Look.Choice(es ? "Usar la de este dispositivo" : "Use this device's", false, () -> commit(to, false)),
                    new Look.Choice(es ? "Cancelar" : "Cancel", false, null));
            return;
        }
        String body = there.valid
                ? (es ? "Se usa la partida de " + where + ": " + SaveFolder.line(there, es) + "."
                      : "The save in " + where + " is used: " + SaveFolder.line(there, es) + ".")
                : here.valid
                ? (es ? "Tu partida (" + SaveFolder.line(here, es) + ") se copia a " + where + ", y el juego la usa desde ahí."
                      : "Your save (" + SaveFolder.line(here, es) + ") is copied to " + where + ", and the game uses it from there.")
                : (es ? "El juego guardará tu partida en " + where + "." : "The game will keep your save in " + where + ".");
        Look.notice(this, es ? "CARPETA DE PARTIDAS" : "SAVE FOLDER",
                body + "\n\n" + (es ? "El juego se reinicia: guarda antes lo que no quieras perder."
                                    : "The game restarts: save first if you have progress to keep."),
                new Look.Choice(es ? "Usar y reiniciar" : "Use it and restart", true, () -> commit(to, there.valid)),
                new Look.Choice(es ? "Cancelar" : "Cancel", false, null));
    }

    private void backToOwn() {
        File f = SaveFolder.chosen(this);
        if (f == null) return;
        SaveFolder.Info there = f.isDirectory() ? SaveFolder.describe(f) : new SaveFolder.Info();
        SaveFolder.Info here = SaveFolder.describe(SaveFolder.local(this));
        String title = es ? "USAR LA CARPETA PROPIA DEL JUEGO" : "USE THE GAME'S OWN FOLDER";
        String note = es ? "Los archivos de la carpeta de partidas quedan como están." : "The files in the save folder stay as they are.";
        if (there.valid && here.valid) {
            Look.notice(this, title,
                    (es ? "En la carpeta: " : "In the folder: ") + SaveFolder.line(there, es) + "\n"
                    + (es ? "En este dispositivo: " : "On this device: ") + SaveFolder.line(here, es) + "\n\n"
                    + (es ? "La que no elijas queda guardada en una copia. " : "The one you don't choose is kept in a copy. ") + note,
                    new Look.Choice(es ? "Usar la de la carpeta" : "Use the folder's", true, () -> commit(null, true)),
                    new Look.Choice(es ? "Usar la de este dispositivo" : "Use this device's", false, () -> commit(null, false)),
                    new Look.Choice(es ? "Cancelar" : "Cancel", false, null));
            return;
        }
        String body = there.valid
                ? (es ? "La partida de la carpeta (" + SaveFolder.line(there, es) + ") se copia a la carpeta propia del juego."
                      : "The folder's save (" + SaveFolder.line(there, es) + ") is copied to the game's own folder.")
                : (es ? "El juego vuelve a guardar en su propia carpeta." : "The game keeps its save in its own folder again.");
        Look.notice(this, title, body + " " + note + "\n\n" + (es ? "El juego se reinicia: guarda antes lo que no quieras perder."
                                                                 : "The game restarts: save first if you have progress to keep."),
                new Look.Choice(es ? "Usar y reiniciar" : "Use it and restart", true, () -> commit(null, there.valid)),
                new Look.Choice(es ? "Cancelar" : "Cancel", false, null));
    }

    /** The choice waits for the next start; the app restarts (the game must not save over what comes next). */
    private void commit(File folder, boolean keepFolder) {
        if (io.github.popzol.heavenfall.app.SongGate.refuses(this)) return;  // BEGIN/END heavenfall: the restart would lose the song being made
        if (!SaveFolder.setPending(this, folder, keepFolder)) {
            say(es ? "No se pudo preparar el cambio. No se cambió nada." : "The change could not be prepared. Nothing was changed.", true);
            return;
        }
        committed = true;
        choose.setEnabled(false);
        own.setEnabled(false);
        say(es ? "Reiniciando..." : "Restarting...", false);
        restart(this);
    }

    /** The app opens again (PhoenixActivity waits for this process, which is killed: the game is paused behind it). */
    static void restart(Activity a) {
        Intent intent = new Intent(a, PhoenixActivity.class);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        intent.putExtra(PhoenixActivity.EXTRA_PID, Process.myPid());
        a.startActivity(intent);
        Diag.ownEnd(a, "restart after changing the save folder");
        new Handler(Looper.getMainLooper()).postDelayed(() -> Process.killProcess(Process.myPid()), 200);
    }

    // ================================================================== the start gate
    /**
     * Before the game starts (GameFolderActivity): a change chosen last time is applied, then the folder is checked;
     * each problem is shown in the game's style until there is none (or the player leaves), then `then` runs.
     */
    static void gate(Activity a, Runnable then) {
        boolean es = Look.es();
        String failed = SaveFolder.applyPending(a);
        if (failed != null) {
            Look.notice(a, es ? "CAMBIO DE CARPETA PENDIENTE" : "SAVE FOLDER CHANGE PENDING", failed,
                    new Look.Choice(es ? "Reintentar" : "Retry", true, () -> gate(a, then)),
                    new Look.Choice(es ? "Salir" : "Exit", false, a::finish));
            return;
        }
        String[] imported = SaveActivity.applyPending(a);  // (Import save: before the game reads the save, once; what came in, or why not)
        if (imported != null) {
            Look.notice(a, imported[0], imported[1], new Look.Choice(es ? "Continuar" : "Continue", true, () -> gate(a, then)),
                    new Look.Choice(es ? "Salir" : "Exit", false, a::finish));
            return;
        }
        try {
            SaveFolder.prepareStart(a);
            ExtraImportActivity.applyPending(a);
            if (new File(SaveFolder.home(a), "save_import_extra/ready").exists())
                throw new java.io.IOException(es ? "Importación de misiones pendiente" : "Quest import pending");
        } catch (java.io.IOException e) {
            Look.notice(a, es ? "PARTIDA NO DISPONIBLE" : "SAVE UNAVAILABLE", e.toString(),
                    new Look.Choice(es ? "Reintentar" : "Retry", true, () -> gate(a, then)),
                    new Look.Choice(es ? "Salir" : "Exit", false, a::finish));
            return;
        }
        check(a, then, false);
    }

    /** 1.2 (GameActivity.onStart): what SaveFolder.back found, over the game. */
    static void backNotice(Activity a, int what) {
        boolean es = Look.es();
        if (what == SaveFolder.BACK_OPEN)
            Look.notice(a, es ? "LA PARTIDA ESTÁ ABIERTA EN OTRO DISPOSITIVO" : "THE SAVE IS OPEN ON ANOTHER DEVICE",
                    es ? SaveFolder.otherDevice + " la abrió mientras el juego estaba en segundo plano. Juega en un dispositivo a la vez: "
                         + "si guardas aquí y allá, se perderá una de las dos partidas."
                       : SaveFolder.otherDevice + " opened it while the game was in the background. Play on one device at a time: if you "
                         + "save here and there, one of the two saves will be lost.",
                    new Look.Choice(es ? "Entendido" : "OK", true, null));
        else if (what == SaveFolder.BACK_CHANGED)
            Look.notice(a, es ? "LA PARTIDA CAMBIÓ EN OTRO DISPOSITIVO" : "THE SAVE CHANGED ON ANOTHER DEVICE",
                    es ? "Mientras el juego estaba en segundo plano, otro dispositivo guardó la partida. Si guardas aquí, la pisarás: sal "
                         + "del juego sin guardar y ábrelo de nuevo para seguir con la nueva."
                       : "While the game was in the background, another device saved. If you save here you will overwrite that save: "
                         + "quit without saving and open the game again to go on with the new one.",
                    new Look.Choice(es ? "Entendido" : "OK", true, null));
    }

    private static void check(Activity a, Runnable then, boolean ignoreInUse) {
        boolean es = Look.es();
        SaveFolder.Problem p = SaveFolder.check(a, ignoreInUse);
        if (p == null) {
            // (1.2) before this device marks it: the save came from another device (a short notice over the game), and the
            // sync app's copies of the save's folders (told once each, never deleted)
            if (SaveFolder.updatedElsewhere(a)) {
                SaveFolder.Info i = SaveFolder.describe(SaveFolder.chosen(a));
                SaveFolder.inGame(a, "Save updated from another device (saved " + SaveFolder.when(i.time) + ").",
                        "Partida actualizada desde otro dispositivo (guardada el " + SaveFolder.when(i.time) + ").");
                android.util.Log.i("MH4U", "save folder: the save was updated from another device");
            }
            List<File> copies = SaveFolder.newSyncCopies(a);
            SaveFolder.started(a);
            SaveFolder.remember(a);
            if (copies.isEmpty()) {
                then.run();
                return;
            }
            StringBuilder names = new StringBuilder();
            String root = SaveFolder.chosen(a).getParent();
            for (int k = 0; k < copies.size() && k < 5; k++)
                names.append("\n• ").append(copies.get(k).getAbsolutePath().substring(root == null ? 0 : root.length() + 1));
            if (copies.size() > 5) names.append("\n• ...");
            Look.notice(a, es ? "COPIAS DE LA APP DE SINCRONIZACIÓN" : "THE SYNC APP'S COPIES",
                    (es ? "Tu app de sincronización dejó copias de conflicto en la carpeta de partidas:" : "Your sync app left conflict copies in the save folder:")
                    + names + "\n\n"
                    + (es ? "No se borró nada: el juego sigue con la partida de siempre. Si alguna copia es la buena, revísala con tu app de sincronización."
                          : "Nothing was deleted: the game goes on with the save as it is. If a copy is the right one, look at it with your sync app."),
                    new Look.Choice(es ? "Continuar" : "Continue", true, then));
            return;
        }
        Runnable again = () -> check(a, then, ignoreInUse);
        String path = p.folder.getAbsolutePath();
        String root = android.os.Environment.getExternalStorageDirectory().getAbsolutePath();
        if (path.startsWith(root + "/")) path = path.substring(root.length() + 1);
        SaveFolder.Info mine = SaveFolder.describe(SaveFolder.local(a));
        Look.Choice useMine = new Look.Choice(mine.valid ? (es ? "Usar la partida de este dispositivo (" + SaveFolder.when(mine.time) + ")"
                                                               : "Use this device's save (" + SaveFolder.when(mine.time) + ")")
                                                         : (es ? "Usar la carpeta propia del juego" : "Use the game's own folder"), false,
                () -> { SaveFolder.forget(a); check(a, then, ignoreInUse); });
        Look.Choice exit = new Look.Choice(es ? "Salir" : "Exit", false, a::finish);
        switch (p.kind) {
        case SaveFolder.NOT_FOUND:
            Look.notice(a, es ? "NO SE ENCUENTRA LA CARPETA DE PARTIDAS" : "SAVE FOLDER NOT FOUND",
                    es ? "El juego no llega a " + path + ": una tarjeta SD quitada, o una carpeta movida o renombrada. No se cambió nada."
                       : "The game can't reach " + path + ": an SD card taken out, or a folder moved or renamed. Nothing was changed.",
                    new Look.Choice(es ? "Reintentar" : "Try again", true, again),
                    new Look.Choice(es ? "Elegir carpeta" : "Choose folder", false, () -> {
                        a.startActivity(new Intent(a, SaveFolderActivity.class).putExtra(EXTRA_GATE, true));
                        a.finish();
                    }),
                    useMine, exit);
            break;
        case SaveFolder.NO_PERMISSION:
            Look.notice(a, es ? "EL JUEGO PERDIÓ EL PERMISO" : "THE GAME LOST ITS PERMISSION",
                    es ? "Para usar tu carpeta de partidas necesita de nuevo el acceso a todos los archivos."
                       : "To use your save folder it needs access to all files again.",
                    new Look.Choice(es ? "Dar permiso" : "Give permission", true, () -> {
                        a.startActivity(new Intent(a, SaveFolderActivity.class).putExtra(EXTRA_GATE, true));
                        a.finish();
                    }),
                    useMine, exit);
            break;
        case SaveFolder.EMPTY: {
            List<Look.Choice> c = new ArrayList<>();
            c.add(new Look.Choice(es ? "Reintentar" : "Try again", true, again));
            if (mine.valid)
                c.add(new Look.Choice(es ? "Poner ahí la partida de este dispositivo (" + SaveFolder.when(mine.time) + ")"
                                         : "Put this device's save there (" + SaveFolder.when(mine.time) + ")", false, () -> {
                    try {
                        SaveFolder.backup(a, p.folder, "folder");
                        SaveFolder.copySave(SaveFolder.local(a), p.folder, () -> {});
                    } catch (IOException e) {
                        android.util.Log.e("MH4U", "save folder: " + e.getMessage());
                    }
                    again.run();
                }));
            c.add(exit);
            long had = 0;
            for (String l : AppHome.read(new File(SaveFolder.home(a), "save_folder_state.txt")).split("\n"))
                if (l.startsWith("time=")) try { had = Long.parseLong(l.substring(5).trim()); } catch (NumberFormatException ignored) {}
            String date = had > 0 ? SaveFolder.when(had) : "?";
            Look.notice(a, es ? "LA CARPETA DE PARTIDAS ESTÁ VACÍA" : "THE SAVE FOLDER IS EMPTY",
                    es ? "No hay ninguna partida en " + path + ", pero había una (" + date + "). Puede que tu app de sincronización "
                         + "todavía la esté trayendo: espera y vuelve a intentar."
                       : "There is no save in " + path + ", but there was one (" + date + "). Your sync app may still be bringing it: "
                         + "wait and try again.",
                    c.toArray(new Look.Choice[0]));
            break;
        }
        case SaveFolder.CONFLICT: {
            long[] t = SaveFolder.conflictTimes(p.folder);
            Look.notice(a, es ? "DOS PARTIDAS EN LA CARPETA" : "TWO SAVES IN THE FOLDER",
                    es ? "Tu app de sincronización guardó dos versiones de la partida. Elige con cuál cazar; la otra queda guardada en una copia."
                       : "Your sync app kept two versions of the save. Choose the one to hunt with; the other is kept in a copy.",
                    new Look.Choice((es ? "La partida como está (" : "The save as it is (") + SaveFolder.when(t[0]) + ")", true,
                            () -> conflict(a, p.folder, false, again)),
                    new Look.Choice((es ? "La otra versión (" : "The other version (") + SaveFolder.when(t[1]) + ")", false,
                            () -> conflict(a, p.folder, true, again)),
                    exit);
            break;
        }
        case SaveFolder.IN_USE:
            Look.notice(a, es ? "LA PARTIDA ESTÁ ABIERTA EN OTRO DISPOSITIVO" : "THE SAVE IS OPEN ON ANOTHER DEVICE",
                    es ? p.device + " la abrió a las " + SaveFolder.when(p.since).substring(11) + " y no la cerró. Cierra el juego ahí y "
                         + "deja que termine la sincronización, o se perderá una de las dos partidas."
                       : p.device + " opened it at " + SaveFolder.when(p.since).substring(11) + " and hasn't closed it. Close the game "
                         + "there and let the sync finish, or one of the two saves will be lost.",
                    new Look.Choice(es ? "Jugar igual" : "Play anyway", false, () -> check(a, then, true)),
                    exit);
            break;
        default:
            then.run();
        }
    }

    private static void conflict(Activity a, File folder, boolean other, Runnable again) {
        try {
            SaveFolder.settleConflict(a, folder, other);
        } catch (IOException e) {
            android.util.Log.e("MH4U", "save folder: " + e.getMessage());
        }
        again.run();
    }

}
