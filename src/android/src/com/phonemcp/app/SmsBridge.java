package com.phonemcp.app;

import android.Manifest;
import android.app.Activity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.os.Build;
import android.provider.Telephony;
import android.telephony.SmsManager;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.UUID;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;

public final class SmsBridge {
    private SmsBridge() {}

    public static void requestPermissions(Activity activity) {
        activity.runOnUiThread(() -> {
            ArrayList<String> missing = new ArrayList<>();
            for (String permission : new String[]{Manifest.permission.READ_SMS, Manifest.permission.SEND_SMS}) {
                if (activity.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED)
                    missing.add(permission);
            }
            if (!missing.isEmpty())
                activity.requestPermissions(missing.toArray(new String[0]), 210);
        });
    }

    public static String list(Context context, String json) {
        if (context.checkSelfPermission(Manifest.permission.READ_SMS) != PackageManager.PERMISSION_GRANTED)
            return result("failed", "READ_SMS permission not granted", null);
        try {
            JSONObject filters = new JSONObject(json);
            ArrayList<String> clauses = new ArrayList<>();
            ArrayList<String> values = new ArrayList<>();
            if (filters.has("sender")) {
                clauses.add("address = ?");
                values.add(filters.getString("sender"));
            }
            if (filters.has("from")) {
                clauses.add("date >= ?");
                values.add(Long.toString(filters.getLong("from")));
            }
            if (filters.has("to")) {
                clauses.add("date <= ?");
                values.add(Long.toString(filters.getLong("to")));
            }

            JSONArray messages = new JSONArray();
            try (Cursor cursor = context.getContentResolver().query(Telephony.Sms.Inbox.CONTENT_URI,
                    new String[]{"address", "date", "body"}, String.join(" AND ", clauses),
                    values.toArray(new String[0]), "date DESC, _id DESC")) {
                if (cursor == null)
                    return result("failed", "Inbox unavailable", null);
                int limit = filters.getInt("limit");
                while (messages.length() < limit && cursor.moveToNext()) {
                    messages.put(new JSONObject()
                            .put("sender", cursor.getString(0))
                            .put("receivedAtMs", cursor.getLong(1))
                            .put("body", cursor.getString(2)));
                }
            }
            return new JSONObject().put("status", "success").put("messages", messages).toString();
        } catch (JSONException | RuntimeException failure) {
            return result("failed", "Inbox query failed", null);
        }
    }

    public static String send(Context context, String json) {
        if (context.checkSelfPermission(Manifest.permission.SEND_SMS) != PackageManager.PERMISSION_GRANTED)
            return result("failed", "SEND_SMS permission not granted", null);

        String action = context.getPackageName() + ".SMS_SENT." + UUID.randomUUID();
        ArrayList<PendingIntent> callbacks = new ArrayList<>();
        BroadcastReceiver receiver = null;
        boolean registered = false;
        try {
            JSONObject arguments = new JSONObject(json);
            String recipient = arguments.getString("recipient");
            SmsManager manager = Build.VERSION.SDK_INT >= 31
                    ? context.getSystemService(SmsManager.class) : SmsManager.getDefault();
            if (manager == null)
                return result("failed", "SMS service unavailable", null);

            ArrayList<String> parts = manager.divideMessage(arguments.getString("body"));
            CountDownLatch pending = new CountDownLatch(parts.size());
            AtomicInteger failureCode = new AtomicInteger(Activity.RESULT_OK);
            receiver = new BroadcastReceiver() {
                @Override public void onReceive(Context receiverContext, Intent intent) {
                    int code = getResultCode();
                    if (code != Activity.RESULT_OK)
                        failureCode.compareAndSet(Activity.RESULT_OK, code);
                    pending.countDown();
                }
            };
            IntentFilter filter = new IntentFilter(action);
            if (Build.VERSION.SDK_INT >= 33)
                context.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
            else
                context.registerReceiver(receiver, filter);
            registered = true;

            for (int i = 0; i < parts.size(); i++) {
                Intent intent = new Intent(action).setPackage(context.getPackageName());
                callbacks.add(PendingIntent.getBroadcast(context, i, intent,
                        PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_ONE_SHOT));
            }
            if (parts.size() == 1)
                manager.sendTextMessage(recipient, null, parts.get(0), callbacks.get(0), null);
            else
                manager.sendMultipartTextMessage(recipient, null, parts, callbacks, null);

            boolean completed = pending.await(30, TimeUnit.SECONDS);
            int code = failureCode.get();
            if (code != Activity.RESULT_OK)
                return result("failed", "Android reported an SMS send failure", code);
            return completed ? result("success", null, null) : result("timeout", null, null);
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            return result("timeout", null, null);
        } catch (JSONException | RuntimeException failure) {
            return result("failed", "SMS submission failed", null);
        } finally {
            for (PendingIntent callback : callbacks)
                callback.cancel();
            if (registered)
                context.unregisterReceiver(receiver);
        }
    }

    private static String result(String status, String error, Integer androidCode) {
        try {
            return new JSONObject().put("status", status).put("error", error)
                    .put("androidCode", androidCode).toString();
        } catch (JSONException impossible) {
            throw new IllegalStateException(impossible);
        }
    }
}
