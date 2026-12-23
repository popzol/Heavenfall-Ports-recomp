package io.github.popzol.heavenfall.app;

import android.app.Activity;
import android.widget.Toast;

import io.github.popzol.heavenfall.SongWork;
import io.github.popzol.heavenfall.SongsPresenter;

/** What would end this process, or start the game in it, asks here first: refused in words while a song is being made. */
public final class SongGate {
    private SongGate() {
    }

    /** True, and the player is told, while one of their songs is being made. */
    public static boolean refuses(Activity a) {
        if (!SongWork.isBusy()) return false;
        Toast.makeText(a, Texts.resolve(a, SongsPresenter.BUSY), Toast.LENGTH_LONG).show();
        return true;
    }
}
