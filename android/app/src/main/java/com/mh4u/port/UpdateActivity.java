package com.mh4u.port;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;

/**
 * Upstream 4u-native's update screen is disabled in Heavenfall: Heavenfall uses its own launcher updater.
 */
public class UpdateActivity extends Activity {
    static final String EXTRA_MODE = "mode";
    static final String EXTRA_IN_GAME = "in_game";

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        finish();
    }

    static void askPlayer(Context c, Intent ask) {}

    static void installEnded(Context c, int status, String message) {}
}
