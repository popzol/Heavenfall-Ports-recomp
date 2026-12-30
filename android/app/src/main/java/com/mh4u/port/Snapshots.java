package com.mh4u.port;

import android.app.Activity;
import java.io.File;
import java.io.IOException;

public final class Snapshots {
    static { System.loadLibrary("heavenfall"); }
    private static native String run(String action, String root, String home, String file) throws IOException;
    static String apply(String action, File root, File home, File file) throws IOException {
        return run(action, root.getAbsolutePath(), home.getAbsolutePath(), file == null ? null : file.getAbsolutePath());
    }
    static String status(File home, File root) {
        try { return " " + apply(Look.es() ? "status-es" : "status",root,home,null); }
        catch (IOException e) { return e.toString(); }
    }

    private static boolean answered;
    private static Activity asking;
    public static void enter(Activity a, Runnable next) {
        if (answered) { next.run(); return; }
        if (asking == a) return;
        asking = a;
        boolean es = Look.es();
        new Thread(() -> {
            AppHome.ensure(a);
            File home = SaveFolder.home(a), root = SaveFolder.active(a);
            String[] q;
            try { q = apply(es ? "offer-es" : "offer",root,home,null).split("\n"); }
            catch (IOException e) {
                android.util.Log.w("MH4U",e.toString());
                a.runOnUiThread(() -> android.widget.Toast.makeText(a,
                        es ? "No se pudieron comprobar las copias de la partida." : "Could not check the save backups.",
                        android.widget.Toast.LENGTH_LONG).show());
                q = new String[0];
            }
            String[] prompt = q;
            Runnable finish = () -> {
                if (asking != a) return;
                asking = null;
                if (!a.isDestroyed()) { answered = true; next.run(); }
            };
            if (prompt.length != 4) a.runOnUiThread(finish);  // (the game makes its own copy before it opens the save)
            else a.runOnUiThread(() -> {
                if (asking != a || a.isDestroyed()) return;
                Look.Choice[] choices = new Look.Choice[2];
                for (int i=0; i<2; ++i) {
                    String action = i==0 ? "restore" : "keep";
                    choices[i] = new Look.Choice(prompt[i+2], i==1, () -> new Thread(() -> {
                        try {
                            boolean migration = AppHome.read(new File(home,"save_backups/auto/operation")).startsWith("migration\n");
                            apply(action,root,home,new File(prompt[0]));
                            if (migration) AppHome.keepHunters(a);
                        }
                        catch (IOException e) {
                            String message = (es ? "No se pudo completar el cambio." : "The change could not be completed.") + status(home,SaveFolder.active(a));
                            a.runOnUiThread(() -> android.widget.Toast.makeText(a,message,android.widget.Toast.LENGTH_LONG).show());
                        }
                        a.runOnUiThread(finish);
                    }).start());
                }
                // Back is no answer: nothing changes, the app closes and the next start asks again.
                Look.notice(a,es ? "PARTIDA" : "SAVE DATA",prompt[1],() -> { asking = null; a.finishAffinity(); },choices);
            });
        }).start();
    }
}
