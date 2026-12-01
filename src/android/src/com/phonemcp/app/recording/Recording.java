package com.phonemcp.app.recording;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.content.Context;
import android.media.MediaRecorder;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Base64;
import com.phonemcp.app.McpForegroundService;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.UUID;

public abstract class Recording {
    private static final int MAX_BYTES = 8 * 1024 * 1024;
    private static final long RETAIN_MS = 120000;
    private final Handler timers = new Handler(Looper.getMainLooper());
    private final Runnable expire = this::discard;
    private final Runnable deadline = () -> finish(true);
    private Session active;
    private Session completed;

    private static final class Session {
        final String id = UUID.randomUUID().toString();
        final Context context;
        final int serviceTypes;
        final File file;
        final MediaRecorder recorder;
        long startedMs;
        long durationMs;

        Session(Context context, int serviceTypes, File file, MediaRecorder recorder) {
            this.context = context;
            this.serviceTypes = serviceTypes;
            this.file = file;
            this.recorder = recorder;
        }
    }

    protected abstract String extension();
    protected abstract void configure(Context context, MediaRecorder recorder) throws IOException;
    protected void prepare(Context context, MediaRecorder recorder) throws IOException { recorder.prepare(); }
    protected void closeInput() {}

    protected synchronized String start(Context context, int serviceTypes, int seconds) {
        if (active != null) return error("A recording is already active. Stop it with its session ID.");
        if (!McpForegroundService.acquire(context, serviceTypes))
            return error("Open Phone MCP in the foreground and grant the required capture permissions.");
        File file = null;
        MediaRecorder recorder = null;
        boolean started = false;
        try {
            file = File.createTempFile("phonemcp-recording-", extension(), context.getCacheDir());
            recorder = Build.VERSION.SDK_INT >= 31 ? new MediaRecorder(context) : new MediaRecorder();
            configure(context, recorder);
            recorder.setOutputFile(file.getAbsolutePath());
            Session session = new Session(context, serviceTypes, file, recorder);
            recorder.setOnErrorListener((source, what, extra) -> finishIfCurrent(session, false));
            recorder.setOnInfoListener((source, what, extra) -> {
                if (what == MediaRecorder.MEDIA_RECORDER_INFO_MAX_FILESIZE_REACHED)
                    finishIfCurrent(session, true);
            });
            recorder.setMaxFileSize(MAX_BYTES - 65536);
            prepare(context, recorder);
            recorder.start();
            session.startedMs = SystemClock.elapsedRealtime();
            active = session;
            started = true;
            timers.postDelayed(deadline, seconds * 1000L);
            return object("session_id", session.id, "max_duration_seconds", seconds).toString();
        } catch (IOException | RuntimeException unavailable) {
            return error("Could not start capture. Open Phone MCP, check permissions and close other apps using the sensor. "
                + unavailable.getClass().getSimpleName() + ": " + unavailable.getMessage());
        } finally {
            if (!started) {
                closeInput();
                if (recorder != null) recorder.release();
                if (file != null) file.delete();
                McpForegroundService.release(context, serviceTypes);
            }
        }
    }

    public synchronized String stop(String id) {
        if (active != null && active.id.equals(id)) {
            finish(true);
            if (completed == null || !completed.id.equals(id))
                return error("Recording failed to finalize. Record for at least one second before stopping.");
        }
        if (completed == null || !completed.id.equals(id))
            return error("Unknown or expired recording session.");
        try {
            long bytes = completed.file.length();
            if (bytes == 0 || bytes > MAX_BYTES)
                return error("Recording is empty or exceeds the 8 MiB output limit.");
            return object("session_id", id, "duration_ms", completed.durationMs, "bytes", bytes,
                "blob", Base64.encodeToString(Files.readAllBytes(completed.file.toPath()), Base64.NO_WRAP)).toString();
        } catch (IOException unavailable) {
            return error("Could not read the recording.");
        }
    }

    private synchronized void finishIfCurrent(Session session, boolean save) {
        if (active == session) finish(save);
    }

    private synchronized void finish(boolean save) {
        Session session = active;
        if (session == null) return;
        active = null;
        timers.removeCallbacks(deadline);
        try {
            session.recorder.stop();
            if (save) {
                discard();
                session.durationMs = SystemClock.elapsedRealtime() - session.startedMs;
                completed = session;
                timers.postDelayed(expire, RETAIN_MS);
            }
        } catch (RuntimeException incomplete) {
            // Android discards recordings that end before the first usable frame.
        } finally {
            closeInput();
            session.recorder.release();
            McpForegroundService.release(session.context, session.serviceTypes);
            if (completed != session) session.file.delete();
        }
    }

    private synchronized void discard() {
        timers.removeCallbacks(expire);
        if (completed != null) {
            completed.file.delete();
            completed = null;
        }
    }

    public synchronized void close() {
        finish(false);
        discard();
    }
}
