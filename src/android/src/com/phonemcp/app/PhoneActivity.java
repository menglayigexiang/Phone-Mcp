package com.phonemcp.app;

import android.os.Bundle;
import org.qtproject.qt.android.bindings.QtActivity;

/** Hosts the system runtime-permission dialog. No permission is granted by the app. */
public class PhoneActivity extends QtActivity {
    private static final int PERMISSIONS_REQUEST = 0x504d;
    private static final String PENDING = "phoneMcpPermissionRequest";
    private volatile boolean permissionRequestPending;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        permissionRequestPending = state != null && state.getBoolean(PENDING);
    }

    @Override public void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putBoolean(PENDING, permissionRequestPending);
    }

    /** @param keys Comma-separated manifest permission suffixes from the C++ allowlist. */
    public boolean requestMissing(String keys) {
        if (keys.isEmpty() || permissionRequestPending || isFinishing()) return false;
        String[] names = keys.split(",");
        for (int i = 0; i < names.length; ++i) names[i] = "android.permission." + names[i];
        permissionRequestPending = true;
        runOnUiThread(() -> {
            try {
                requestPermissions(names, PERMISSIONS_REQUEST);
            } catch (RuntimeException unavailable) {
                permissionRequestPending = false;
            }
        });
        return true;
    }

    /** Returns false after the user answers, including dismissal or denial. */
    public boolean permissionRequestPending() { return permissionRequestPending; }

    @Override public void onRequestPermissionsResult(int requestCode, String[] names, int[] results) {
        super.onRequestPermissionsResult(requestCode, names, results);
        if (requestCode == PERMISSIONS_REQUEST) permissionRequestPending = false;
    }
}
