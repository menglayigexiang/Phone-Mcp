package com.phonemcp.app;

import org.json.JSONException;
import org.json.JSONObject;

public final class AndroidResult {
    private AndroidResult() {}

    public static JSONObject object(Object... entries) {
        JSONObject result = new JSONObject();
        try {
            for (int i = 0; i < entries.length; i += 2)
                result.put((String) entries[i], entries[i + 1]);
        } catch (JSONException invalidValue) {
            throw new IllegalArgumentException(invalidValue);
        }
        return result;
    }

    public static String error(String message) {
        return object("error", message).toString();
    }
}
