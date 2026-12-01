package com.phonemcp.app.location;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import com.phonemcp.app.McpForegroundService;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;
import org.json.JSONObject;

public final class LocationBridge {
    private LocationBridge() {}

    public static String get(Context context) {
        LocationManager manager = context.getSystemService(LocationManager.class);
        if (manager == null) return error("This phone has no location service.");
        boolean precise = context.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)
            == PackageManager.PERMISSION_GRANTED;
        long requestTime = SystemClock.elapsedRealtimeNanos();
        AtomicReference<Location> fix = new AtomicReference<>();
        CountDownLatch ready = new CountDownLatch(1);
        LocationListener listener = new LocationListener() {
            @Override public void onLocationChanged(Location location) {
                if (location.getElapsedRealtimeNanos() >= requestTime && fix.compareAndSet(null, location))
                    ready.countDown();
            }
            @Override public void onProviderEnabled(String provider) {}
            @Override public void onProviderDisabled(String provider) {}
            @Override public void onStatusChanged(String provider, int status, Bundle extras) {}
        };
        int serviceType = ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION;
        boolean acquired = false;
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                acquired = McpForegroundService.acquire(context, serviceType);
                if (!acquired)
                    return error("Open Phone MCP in the foreground and check its location permission.");
            }
            boolean registered = false;
            for (String provider : manager.getProviders(true)) {
                if (provider.equals(LocationManager.PASSIVE_PROVIDER)
                    || (!precise && provider.equals(LocationManager.GPS_PROVIDER))) continue;
                try {
                    manager.requestLocationUpdates(provider, 0, 0, listener, Looper.getMainLooper());
                    registered = true;
                } catch (SecurityException | IllegalArgumentException unavailable) {
                    // A different enabled provider may support the granted precision.
                }
            }
            if (!registered) return error("Enable Android Location and grant Phone MCP access to a location provider.");
            if (!ready.await(16000, TimeUnit.MILLISECONDS))
                return error("No fresh location fix. Check location settings, open Phone MCP, or move outdoors.");
            Location location = fix.get();
            return object("latitude", location.getLatitude(), "longitude", location.getLongitude(),
                "accuracy_m", location.hasAccuracy() ? location.getAccuracy() : JSONObject.NULL,
                "timestamp_ms", location.getTime(), "provider", location.getProvider(),
                "permission_accuracy", precise ? "precise" : "approximate").toString();
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            return error("Location request interrupted.");
        } finally {
            manager.removeUpdates(listener);
            if (acquired) McpForegroundService.release(context, serviceType);
        }
    }
}
