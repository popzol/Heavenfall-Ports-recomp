package com.mh4u.port;

import android.content.Context;

/**
 * Upstream 4u-native's self-updater is disabled in Heavenfall: Heavenfall uses its own launcher updater
 * (io.github.popzol.heavenfall.app.SelfUpdate / UpdateService) and never checks or installs upstream releases.
 */
final class Updater {
    static final String ACTION_STATUS = "com.mh4u.port.UPDATE_STATUS";

    private Updater() {}

    static boolean testing() { return false; }

    static boolean official(Context c) { return false; }

    static void clean(Context c) {}
}
