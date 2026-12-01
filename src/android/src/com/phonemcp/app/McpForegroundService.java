package com.phonemcp.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import org.qtproject.qt.android.bindings.QtService;

/** Visible, user-stoppable foreground host for the native LAN listener in :mcp. */
public class McpForegroundService extends QtService {
    private static final String CHANNEL = "mcp-service";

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
        startForeground(1, builder.setSmallIcon(android.R.drawable.stat_notify_sync)
                .setContentTitle("Phone MCP").setContentText("局域网服务已启动，打开应用可停止")
                .setOngoing(true).build());
        super.onCreate();
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        // No boot receiver or restart loop. Force-stop means stop until the user opens the app.
        return START_NOT_STICKY;
    }
}
