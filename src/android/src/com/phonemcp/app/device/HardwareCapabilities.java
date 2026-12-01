package com.phonemcp.app.device;

import static com.phonemcp.app.AndroidResult.object;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.speech.tts.TextToSpeech;
import org.json.JSONObject;

public final class HardwareCapabilities {
    private HardwareCapabilities() {}

    public static String snapshot(Context context) {
        PackageManager packages = context.getPackageManager();
        SensorManager manager = context.getSystemService(SensorManager.class);
        boolean back = packages.hasSystemFeature(PackageManager.FEATURE_CAMERA);
        boolean front = packages.hasSystemFeature(PackageManager.FEATURE_CAMERA_FRONT);
        boolean gps = packages.hasSystemFeature(PackageManager.FEATURE_LOCATION_GPS);
        boolean network = packages.hasSystemFeature(PackageManager.FEATURE_LOCATION_NETWORK);
        Object sensorCount = manager == null ? JSONObject.NULL : manager.getSensorList(Sensor.TYPE_ALL).size();
        return object("camera", back || front || packages.hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY),
            "camera_front", front, "camera_back", back,
            "flashlight", packages.hasSystemFeature(PackageManager.FEATURE_CAMERA_FLASH),
            "microphone", packages.hasSystemFeature(PackageManager.FEATURE_MICROPHONE),
            "location", gps || network || packages.hasSystemFeature(PackageManager.FEATURE_LOCATION),
            "location_gps", gps, "location_network", network,
            "telephony", packages.hasSystemFeature(PackageManager.FEATURE_TELEPHONY),
            "tts_engine", !packages.queryIntentServices(new Intent(TextToSpeech.Engine.INTENT_ACTION_TTS_SERVICE), 0).isEmpty(),
            "sensors", manager != null, "static_sensor_count", sensorCount).toString();
    }
}
