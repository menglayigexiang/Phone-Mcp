package com.phonemcp.app.sensors;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.hardware.TriggerEvent;
import android.hardware.TriggerEventListener;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import org.json.JSONArray;
import org.json.JSONObject;

public final class SensorBridge {
    private static Map<Integer, Sensor> sensors = new LinkedHashMap<>();
    private static int nextId = 1;

    private SensorBridge() {}

    private static synchronized Map<Integer, Sensor> inventory(SensorManager manager) {
        List<Sensor> available = new java.util.ArrayList<>(manager.getSensorList(Sensor.TYPE_ALL));
        if (Build.VERSION.SDK_INT >= 24) {
            for (Sensor sensor : manager.getDynamicSensorList(Sensor.TYPE_ALL)) {
                if (!available.contains(sensor)) available.add(sensor);
            }
        }
        Map<Integer, Sensor> updated = new LinkedHashMap<>();
        for (Sensor sensor : available) {
            Integer id = null;
            for (Map.Entry<Integer, Sensor> entry : sensors.entrySet()) {
                if (entry.getValue() == sensor) {
                    id = entry.getKey();
                    break;
                }
            }
            updated.put(id == null ? nextId++ : id, sensor);
        }
        sensors = updated;
        return updated;
    }

    private static boolean allowed(Context context, Sensor sensor) {
        int type = sensor.getType();
        String permission;
        if ((type == Sensor.TYPE_STEP_COUNTER || type == Sensor.TYPE_STEP_DETECTOR) && Build.VERSION.SDK_INT >= 29) {
            permission = Manifest.permission.ACTIVITY_RECOGNITION;
        } else if (type == Sensor.TYPE_HEART_RATE || type == Sensor.TYPE_HEART_BEAT) {
            permission = Build.VERSION.SDK_INT >= 36 ? "android.permission.health.READ_HEART_RATE"
                : Manifest.permission.BODY_SENSORS;
        } else {
            return true;
        }
        return context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED;
    }

    private static String unit(int type) {
        switch (type) {
            case Sensor.TYPE_ACCELEROMETER:
            case Sensor.TYPE_ACCELEROMETER_UNCALIBRATED:
            case Sensor.TYPE_GRAVITY:
            case Sensor.TYPE_LINEAR_ACCELERATION: return "m/s²";
            case Sensor.TYPE_GYROSCOPE:
            case Sensor.TYPE_GYROSCOPE_UNCALIBRATED: return "rad/s";
            case Sensor.TYPE_MAGNETIC_FIELD:
            case Sensor.TYPE_MAGNETIC_FIELD_UNCALIBRATED: return "µT";
            case Sensor.TYPE_PRESSURE: return "hPa";
            case Sensor.TYPE_LIGHT: return "lux";
            case Sensor.TYPE_PROXIMITY: return "cm";
            case Sensor.TYPE_AMBIENT_TEMPERATURE: return "°C";
            case Sensor.TYPE_RELATIVE_HUMIDITY: return "%";
            case Sensor.TYPE_STEP_COUNTER: return "steps";
            case Sensor.TYPE_HEART_RATE: return "beats/min";
            case Sensor.TYPE_ORIENTATION: return "degrees";
            case Sensor.TYPE_ROTATION_VECTOR:
            case Sensor.TYPE_GAME_ROTATION_VECTOR:
            case Sensor.TYPE_GEOMAGNETIC_ROTATION_VECTOR: return "rotation_vector";
            default: return "sensor_defined";
        }
    }

    public static String list(Context context) {
        SensorManager manager = context.getSystemService(SensorManager.class);
        if (manager == null) return error("This phone has no Android sensor manager.");
        JSONArray result = new JSONArray();
        inventory(manager).forEach((id, sensor) -> result.put(object("id", id, "type", sensor.getType(),
            "name", sensor.getName(), "android_type", sensor.getStringType(), "vendor", sensor.getVendor(),
            "reporting_mode", sensor.getReportingMode(), "wake_up", sensor.isWakeUpSensor(),
            "maximum_range", sensor.getMaximumRange(), "resolution", sensor.getResolution(),
            "min_delay_us", sensor.getMinDelay(), "unit", unit(sensor.getType()),
            "status", allowed(context, sensor) ? "available" : "permission_required")));
        return object("sensors", result).toString();
    }

    private static final class Reading implements SensorEventListener {
        private final CountDownLatch ready;
        private final long intervalNs;
        private final boolean firstOnly;
        private final JSONArray events = new JSONArray();
        private long last = Long.MIN_VALUE;

        Reading(CountDownLatch ready, int intervalMs, boolean firstOnly) {
            this.ready = ready;
            this.intervalNs = TimeUnit.MILLISECONDS.toNanos(intervalMs);
            this.firstOnly = firstOnly;
        }

        synchronized void add(long timestamp, float[] values, int accuracy) {
            if (events.length() >= 500 || (firstOnly && events.length() > 0)
                || (last != Long.MIN_VALUE && timestamp - last < intervalNs)) return;
            JSONArray data = new JSONArray();
            for (float value : values) data.put(Float.isFinite(value) ? value : JSONObject.NULL);
            events.put(object("timestamp_ns", Long.toString(timestamp), "values", data, "accuracy", accuracy));
            if (events.length() == 1) ready.countDown();
            last = timestamp;
        }

        synchronized JSONArray snapshot() {
            JSONArray result = new JSONArray();
            for (int i = 0; i < events.length(); i++) result.put(events.opt(i));
            return result;
        }

        @Override public void onSensorChanged(SensorEvent event) {
            add(event.timestamp, event.values, event.accuracy);
        }

        @Override public void onAccuracyChanged(Sensor sensor, int accuracy) {}
    }

    public static String sample(Context context, String ids, int duration, int interval, boolean firstOnly) {
        SensorManager manager = context.getSystemService(SensorManager.class);
        if (manager == null) return error("This phone has no Android sensor manager.");
        Map<Integer, Sensor> available = inventory(manager);
        JSONArray result = new JSONArray();
        String[] requested = ids.split(",");
        CountDownLatch done = new CountDownLatch(requested.length);
        Map<Integer, Reading> readings = new LinkedHashMap<>();
        Map<Sensor, TriggerEventListener> triggers = new LinkedHashMap<>();
        HandlerThread thread = new HandlerThread("PhoneMcpSensors");
        thread.start();
        Handler handler = new Handler(thread.getLooper());
        PowerManager power = context.getSystemService(PowerManager.class);
        PowerManager.WakeLock wake = power == null ? null
            : power.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "PhoneMcp:sensors");
        boolean awake = false;
        try {
            if (wake != null) {
                wake.acquire(duration + 2000L);
                awake = true;
            }
            for (String key : requested) {
                int id = Integer.parseInt(key);
                Sensor sensor = available.get(id);
                if (sensor == null || !allowed(context, sensor)) {
                    result.put(object("id", id, "status", sensor == null ? "unavailable" : "permission_required"));
                    done.countDown();
                    continue;
                }
                Reading reading = new Reading(done, interval, firstOnly);
                boolean registered = false;
                try {
                    if (sensor.getReportingMode() == Sensor.REPORTING_MODE_ONE_SHOT) {
                        TriggerEventListener listener = new TriggerEventListener() {
                            @Override public void onTrigger(TriggerEvent event) {
                                reading.add(event.timestamp, event.values, SensorManager.SENSOR_STATUS_UNRELIABLE);
                            }
                        };
                        registered = manager.requestTriggerSensor(listener, sensor);
                        if (registered) triggers.put(sensor, listener);
                    } else {
                        registered = manager.registerListener(reading, sensor, interval * 1000, handler);
                    }
                } catch (SecurityException denied) {
                    result.put(object("id", id, "status", "permission_required"));
                    done.countDown();
                    continue;
                }
                if (registered) {
                    readings.put(id, reading);
                } else {
                    result.put(object("id", id, "status", "registration_failed"));
                    done.countDown();
                }
            }
            if (!readings.isEmpty()) {
                if (firstOnly) done.await(duration, TimeUnit.MILLISECONDS);
                else Thread.sleep(duration);
            }
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            return error("Sensor sampling was interrupted.");
        } finally {
            readings.values().forEach(manager::unregisterListener);
            triggers.forEach((sensor, listener) -> manager.cancelTriggerSensor(listener, sensor));
            thread.quitSafely();
            if (awake) wake.release();
        }
        readings.forEach((id, reading) -> {
            JSONArray events = reading.snapshot();
            result.put(object("id", id, "unit", unit(available.get(id).getType()),
                "status", events.length() == 0 ? "no_event" : "success", "events", events));
        });
        return object("timebase", "elapsed_realtime_ns", "sensors", result).toString();
    }

    public static String orientation(Context context) {
        SensorManager manager = context.getSystemService(SensorManager.class);
        if (manager == null) return error("This phone has no Android sensor manager.");
        Sensor rotation = manager.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR);
        if (rotation == null) rotation = manager.getDefaultSensor(Sensor.TYPE_GEOMAGNETIC_ROTATION_VECTOR);
        Sensor gravity = manager.getDefaultSensor(Sensor.TYPE_ACCELEROMETER);
        Sensor magnetic = manager.getDefaultSensor(Sensor.TYPE_MAGNETIC_FIELD);
        if (rotation == null && (gravity == null || magnetic == null))
            return error("This phone cannot measure absolute orientation.");
        Map<Integer, Sensor> available = inventory(manager);
        Integer rotationId = idOf(available, rotation);
        Integer gravityId = idOf(available, gravity);
        Integer magneticId = idOf(available, magnetic);
        boolean fused = rotationId != null;
        if (!fused && (gravityId == null || magneticId == null))
            return error("Orientation sensors are unavailable.");
        try {
            JSONObject samples = new JSONObject(sample(context, fused ? rotationId.toString()
                : gravityId + "," + magneticId, 2000, 50, true));
            JSONArray rows = samples.getJSONArray("sensors");
            float[] matrix = new float[9];
            if (fused) {
                SensorManager.getRotationMatrixFromVector(matrix, values(rows, rotationId, 3));
            } else if (!SensorManager.getRotationMatrix(matrix, null,
                                                       values(rows, gravityId, 3), values(rows, magneticId, 3))) {
                return error("Could not derive an orientation. Hold the phone steady and retry.");
            }
            float[] angles = SensorManager.getOrientation(matrix, new float[3]);
            return object("heading_degrees", (Math.toDegrees(angles[0]) + 360) % 360,
                "pitch_degrees", Math.toDegrees(angles[1]), "roll_degrees", Math.toDegrees(angles[2]),
                "north_reference", "magnetic", "coordinate_frame", "device_natural_orientation").toString();
        } catch (org.json.JSONException | IllegalArgumentException unavailable) {
            return error("No valid orientation sample. Open Phone MCP if Android is suspending sensor delivery.");
        }
    }

    private static Integer idOf(Map<Integer, Sensor> available, Sensor sensor) {
        for (Map.Entry<Integer, Sensor> entry : available.entrySet()) {
            if (entry.getValue() == sensor) return entry.getKey();
        }
        return null;
    }

    private static float[] values(JSONArray rows, int id, int minimum) throws org.json.JSONException {
        for (int i = 0; i < rows.length(); i++) {
            JSONObject row = rows.getJSONObject(i);
            if (row.getInt("id") != id) continue;
            JSONArray array = row.getJSONArray("events").getJSONObject(0).getJSONArray("values");
            if (array.length() < minimum) break;
            float[] result = new float[array.length()];
            for (int j = 0; j < result.length; j++) result[j] = (float) array.getDouble(j);
            return result;
        }
        throw new IllegalArgumentException("Missing sensor sample");
    }
}
