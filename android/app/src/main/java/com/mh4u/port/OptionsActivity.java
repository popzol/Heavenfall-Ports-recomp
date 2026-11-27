package com.mh4u.port;

import io.github.popzol.heavenfall.OptionsLaunch;

/**
 * Home's Options: the game's screen without a game. It runs in a process of its own (:options), so the game's process
 * (Home's) stays free for a Play later; SDL starts the native main with {@link OptionsLaunch#ARGUMENT}, which sets up the
 * options and the content, opens the settings panel over a plain background and ends when the panel closes (GameEnd:
 * the screen closes and the process ends, and Home reads the options again). (A16) The intent may name a page and a row
 * to open the panel on ({@link OptionsLaunch#EXTRA_PAGE}).
 */
public class OptionsActivity extends GameActivity {
    @Override
    protected String[] getArguments() {
        android.content.Intent intent = getIntent();
        return OptionsLaunch.arguments(intent == null ? null : intent.getStringExtra(OptionsLaunch.EXTRA_PAGE),
                intent == null ? null : intent.getStringExtra(OptionsLaunch.EXTRA_ROW));
    }

    /** Nothing here starts the game: the entry's checks and the save-moving steps of its start are not run. */
    @Override
    protected boolean optionsOnly() {
        return true;
    }
}
