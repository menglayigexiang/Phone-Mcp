package com.phonemcp.app.audio;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.content.Context;
import android.content.pm.ServiceInfo;
import android.media.MediaRecorder;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import com.phonemcp.app.recording.Recording;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import org.json.JSONObject;

public final class AudioBridge extends Recording {
    private static final AudioBridge recording = new AudioBridge();
    private static final Object speechLock = new Object();
    private static TextToSpeech tts;
    private static final Map<String, JSONObject> utterances = new LinkedHashMap<>();

    public static String speechStatus(String id) {
        synchronized (utterances) {
            JSONObject status = utterances.get(id);
            return status == null ? object("utterance_id", id, "status", "unknown").toString()
                                  : status.toString();
        }
    }

    private static boolean pending(JSONObject state) {
        String status = state.optString("status");
        return status.equals("queued") || status.equals("playing");
    }

    private static boolean queue(String id) {
        synchronized (utterances) {
            if (utterances.size() >= 128) {
                Iterator<JSONObject> iterator = utterances.values().iterator();
                while (iterator.hasNext()) {
                    if (!pending(iterator.next())) {
                        iterator.remove();
                        break;
                    }
                }
                if (utterances.size() >= 128) return false;
            }
            utterances.put(id, object("utterance_id", id, "status", "queued"));
            return true;
        }
    }

    private static void update(String id, String status, Integer errorCode) {
        synchronized (utterances) {
            JSONObject previous = utterances.get(id);
            if (previous != null && pending(previous))
                utterances.put(id, object("utterance_id", id, "status", status, "engine_error_code", errorCode));
        }
    }

    private static final UtteranceProgressListener progress = new UtteranceProgressListener() {
        @Override public void onStart(String id) { update(id, "playing", null); }
        @Override public void onDone(String id) { update(id, "completed", null); }
        @Override public void onError(String id) { update(id, "failed", TextToSpeech.ERROR); }
        @Override public void onError(String id, int code) { update(id, "failed", code); }
        @Override public void onStop(String id, boolean interrupted) { update(id, "cancelled", null); }
    };

    private AudioBridge() {}

    public static String record(Context context, int seconds) {
        return recording.start(context, ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE, seconds);
    }

    public static String finish(String id) { return recording.stop(id); }
    public static String recordStatus(String id) { return recording.status(id); }

    public static void shutdown() {
        recording.close();
        synchronized (speechLock) {
            synchronized (utterances) {
                utterances.replaceAll((id, state) -> pending(state)
                    ? object("utterance_id", id, "status", "cancelled") : state);
            }
            if (tts != null) {
                tts.stop();
                tts.shutdown();
                tts = null;
            }
        }
    }

    @Override protected String extension() { return ".m4a"; }

    @Override protected void configure(Context context, MediaRecorder recorder) {
        recorder.setAudioSource(MediaRecorder.AudioSource.MIC);
        recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
        recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC);
        recorder.setAudioSamplingRate(44100);
        recorder.setAudioChannels(1);
        recorder.setAudioEncodingBitRate(64000);
    }

    public static String speak(Context context, String text, String language) {
        synchronized (speechLock) {
            try {
                if (tts == null) {
                    CountDownLatch ready = new CountDownLatch(1);
                    int[] status = {TextToSpeech.ERROR};
                    tts = new TextToSpeech(context.getApplicationContext(), result -> {
                        status[0] = result;
                        ready.countDown();
                    });
                    if (!ready.await(8000, TimeUnit.MILLISECONDS) || status[0] != TextToSpeech.SUCCESS
                        || tts.setOnUtteranceProgressListener(progress) != TextToSpeech.SUCCESS) {
                        tts.shutdown();
                        tts = null;
                        return error("Android speech synthesis is unavailable. Check the phone's text-to-speech settings.");
                    }
                }
                Locale locale = language.isEmpty() ? Locale.getDefault() : Locale.forLanguageTag(language);
                if (locale.getLanguage().isEmpty() || tts.setLanguage(locale) < 0)
                    return error("The selected language is unavailable in the Android speech engine.");
                String id = UUID.randomUUID().toString();
                if (!queue(id)) return error("The speech queue is full.");
                if (tts.speak(text, TextToSpeech.QUEUE_ADD, null, id) != TextToSpeech.SUCCESS) {
                    synchronized (utterances) { utterances.remove(id); }
                    return error("The Android speech engine did not accept the request.");
                }
                return object("status", "queued", "utterance_id", id).toString();
            } catch (InterruptedException interrupted) {
                if (tts != null) tts.shutdown();
                tts = null;
                Thread.currentThread().interrupt();
                return error("Speech initialization was interrupted.");
            }
        }
    }
}
