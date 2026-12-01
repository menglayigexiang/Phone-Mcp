package com.phonemcp.app;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Binder;
import android.os.IBinder;
import org.qtproject.qt.android.bindings.QtService;

/** The Android binding ties the audio worker to the foreground MCP service. */
public class AudioWorkerService extends QtService {
    private final IBinder lifetime = new Binder();

    @Override public IBinder onBind(Intent intent) {
        return lifetime;
    }

    private static final ServiceConnection connection = new ServiceConnection() {
        @Override public void onServiceConnected(ComponentName name, IBinder service) {}
        @Override public void onServiceDisconnected(ComponentName name) {}
    };
    private static boolean bound;

    public static synchronized boolean setBound(Context context, boolean bind) {
        try {
            if (bind && !bound) {
                bound = context.bindService(new Intent(context, AudioWorkerService.class),
                        connection, Context.BIND_AUTO_CREATE);
            } else if (!bind && bound) {
                bound = false;
                context.unbindService(connection);
            }
            return bound;
        } catch (RuntimeException unavailable) {
            bound = false;
            return false;
        }
    }
}
