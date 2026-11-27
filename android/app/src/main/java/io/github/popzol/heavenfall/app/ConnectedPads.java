package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.hardware.input.InputManager;
import android.os.Build;
import android.view.InputDevice;

import java.util.ArrayList;
import java.util.List;

import io.github.popzol.heavenfall.PadDevices;

/**
 * The controllers connected to the phone now (Android's input devices that {@link PadDevices} counts), and a watch that
 * says when one comes or goes: Home's "Controller: ..." line and More's Controllers notice use them.
 */
final class ConnectedPads {
    private ConnectedPads() {
    }

    /** The names of the controllers connected now, in Android's order. */
    static List<String> names() {
        List<String> names = new ArrayList<>();
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null) continue;
            boolean external = Build.VERSION.SDK_INT < 29 || d.isExternal();
            if (PadDevices.isController(d.getSources(), d.isVirtual(), external, d.getName())) names.add(d.getName());
        }
        return names;
    }

    /** A watch that runs {@code changed} on the main thread when an input device comes, goes or changes. */
    static final class Watch implements InputManager.InputDeviceListener {
        private final InputManager manager;
        private final Runnable changed;

        Watch(Context c, Runnable changed) {
            this.manager = (InputManager) c.getSystemService(Context.INPUT_SERVICE);
            this.changed = changed;
            if (manager != null) manager.registerInputDeviceListener(this, null);
        }

        void stop() {
            if (manager != null) manager.unregisterInputDeviceListener(this);
        }

        @Override public void onInputDeviceAdded(int deviceId) { changed.run(); }
        @Override public void onInputDeviceRemoved(int deviceId) { changed.run(); }
        @Override public void onInputDeviceChanged(int deviceId) { changed.run(); }
    }
}