package com.phonemcp.app.telephony;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.content.Context;
import android.os.Build;
import android.telephony.SubscriptionInfo;
import android.telephony.SubscriptionManager;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONObject;

public final class TelephonyBridge {
    private TelephonyBridge() {}

    public static String numbers(Context context) { return subscriptions(context, true); }
    public static String list(Context context) { return subscriptions(context, false); }

    private static String subscriptions(Context context, boolean includeNumber) {
        SubscriptionManager manager = context.getSystemService(SubscriptionManager.class);
        if (manager == null) return error("This phone does not expose cellular subscriptions.");
        try {
            List<SubscriptionInfo> active = manager.getActiveSubscriptionInfoList();
            JSONArray records = new JSONArray();
            if (active != null) {
                for (SubscriptionInfo info : active) {
                    int id = info.getSubscriptionId();
                    String number = null;
                    if (includeNumber) {
                        number = Build.VERSION.SDK_INT >= 33 ? manager.getPhoneNumber(id) : info.getNumber();
                    }
                    Object[] fields = {"subscription_id", id, "slot_index", nullableId(info.getSimSlotIndex()),
                        "carrier", info.getCarrierName().toString(), "embedded", Build.VERSION.SDK_INT >= 28
                            && info.isEmbedded()};
                    records.put(includeNumber ? withNumber(fields, number) : object(fields));
                }
            }
            if (includeNumber) return object("subscriptions", records).toString();
            return object("subscriptions", records,
                "default_voice_id", nullableId(SubscriptionManager.getDefaultVoiceSubscriptionId()),
                "default_sms_id", nullableId(SubscriptionManager.getDefaultSmsSubscriptionId()),
                "default_data_id", nullableId(SubscriptionManager.getDefaultDataSubscriptionId())).toString();
        } catch (SecurityException denied) {
            return error("Grant Phone MCP access to phone state or phone numbers in Android settings.");
        } catch (UnsupportedOperationException unsupported) {
            return error("This phone does not support cellular subscriptions.");
        }
    }

    private static JSONObject withNumber(Object[] fields, String number) {
        Object[] result = java.util.Arrays.copyOf(fields, fields.length + 2);
        result[fields.length] = "number";
        result[fields.length + 1] = number == null || number.isEmpty() ? JSONObject.NULL : number;
        return object(result);
    }

    private static Object nullableId(int id) {
        return id < 0 || id == Integer.MAX_VALUE ? JSONObject.NULL : id;
    }
}
