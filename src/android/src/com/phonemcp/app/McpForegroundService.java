package com.phonemcp.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.content.pm.ServiceInfo;
import org.qtproject.qt.android.bindings.QtService;

/** Visible, user-stoppable foreground host for the native LAN listener in :mcp. */
public class McpForegroundService extends QtService {
    private static final String CHANNEL = "mcp-service";

    private Notification notification;
    private int activeTypes;
    private final java.util.Map<Integer, Integer> typeReferences = new java.util.HashMap<>();
    private boolean closing;

    public static boolean acquire(Context context, int types) {
        return context instanceof McpForegroundService
            && ((McpForegroundService) context).changeTypes(types, true);
    }

    public static void release(Context context, int types) {
        if (context instanceof McpForegroundService)
            ((McpForegroundService) context).changeTypes(types, false);
    }

    private synchronized boolean changeTypes(int types, boolean acquire) {
        if (closing) return false;
        if (Build.VERSION.SDK_INT < 29) return true;
        int supported = Build.VERSION.SDK_INT >= 30 ? types
            : types & ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION;
        java.util.Map<Integer, Integer> updated = new java.util.HashMap<>(typeReferences);
        for (int bit = 1; bit <= supported; bit <<= 1) {
            if ((supported & bit) == 0) continue;
            int count = updated.getOrDefault(bit, 0) + (acquire ? 1 : -1);
            if (count > 0) updated.put(bit, count);
            else updated.remove(bit);
        }
        int newTypes = Build.VERSION.SDK_INT >= 34 ? ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE : 0;
        for (int bit : updated.keySet()) newTypes |= bit;
        try {
            if (newTypes != activeTypes) startForeground(1, notification, newTypes);
            activeTypes = newTypes;
            typeReferences.clear();
            typeReferences.putAll(updated);
            return true;
        } catch (RuntimeException unavailable) {
            if (!acquire) {
                typeReferences.clear();
                typeReferences.putAll(updated);
            }
            return false;
        }
    }

    /** @param context UI context; Android permits foreground-service launch from a visible activity. */
    public static boolean setRunning(Context context, boolean running) {
        if (context == null) return false;
        Intent intent = new Intent(context, McpForegroundService.class);
        try {
            if (!running) return context.stopService(intent);
            if (Build.VERSION.SDK_INT >= 26) context.startForegroundService(intent);
            else context.startService(intent);
            return true;
        } catch (RuntimeException unavailable) {
            return false;
        }
    }

    @Override public void onCreate() {
        // Promote before loading Qt libraries, which may take several seconds on cold start.
        Notification.Builder builder;
        if (Build.VERSION.SDK_INT >= 26) {
            getSystemService(NotificationManager.class).createNotificationChannel(
                new NotificationChannel(CHANNEL, "MCP 服务", NotificationManager.IMPORTANCE_LOW));
            builder = new Notification.Builder(this, CHANNEL);
        } else {
            builder = new Notification.Builder(this);
        }
        Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (open != null) builder.setContentIntent(PendingIntent.getActivity(this, 0, open,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
        notification = builder.setSmallIcon(android.R.drawable.stat_notify_sync)
                .setContentTitle("Phone MCP").setContentText("局域网服务已启动，打开应用可停止")
                .setOngoing(true).build();
        if (Build.VERSION.SDK_INT >= 29) {
            activeTypes = Build.VERSION.SDK_INT >= 34 ? ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE : 0;
            startForeground(1, notification, activeTypes);
        } else {
            startForeground(1, notification);
        }
        java.io.File[] abandoned = getCacheDir().listFiles((directory, name) -> name.startsWith("phonemcp-recording-"));
        if (abandoned != null) for (java.io.File file : abandoned) file.delete();
        super.onCreate();
    }

    @Override public void onDestroy() {
        synchronized (this) {
            closing = true;
        }
        new Thread(() -> {
            com.phonemcp.app.camera.CameraBridge.shutdown();
            com.phonemcp.app.audio.AudioBridge.shutdown();
        }, "PhoneMcpCaptureCleanup").start();
        super.onDestroy();
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        // No boot receiver or restart loop. Force-stop means stop until the user opens the app.
        return START_NOT_STICKY;
    }
}
