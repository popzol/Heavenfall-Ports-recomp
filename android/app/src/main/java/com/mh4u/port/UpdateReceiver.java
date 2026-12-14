package com.mh4u.port;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/**
 * Upstream 4u-native's update receiver is disabled in Heavenfall: Heavenfall uses its own InstallResultReceiver.
 */
public class UpdateReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context c, Intent intent) {}
}
