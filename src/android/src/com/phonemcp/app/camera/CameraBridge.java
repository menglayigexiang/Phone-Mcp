package com.phonemcp.app.camera;

import static com.phonemcp.app.AndroidResult.error;
import static com.phonemcp.app.AndroidResult.object;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.MediaRecorder;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Size;
import android.view.Surface;
import com.phonemcp.app.recording.Recording;
import java.io.IOException;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public final class CameraBridge extends Recording {
    private static final CameraBridge video = new CameraBridge();
    private static final Map<String, Boolean> torchStates = new HashMap<>();
    private static final Object torchLock = new Object();
    private static CameraManager torchManager;
    private static HandlerThread torchThread;
    private static CameraManager.TorchCallback torchCallback;

    private boolean front;
    private boolean audio;
    private String cameraId;
    private CameraManager manager;
    private HandlerThread thread;
    private final Object inputLock = new Object();
    private CameraDevice device;
    private CameraCaptureSession captureSession;
    private Surface surface;

    private CameraBridge() {}

    public static String record(Context context, boolean front, boolean audio, int seconds) {
        if (audio && context.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
            return error("Grant Phone MCP microphone permission or request a silent video.");
        synchronized (video) {
            video.front = front;
            video.audio = audio;
            return video.start(context, ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA
                | (audio ? ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE : 0), seconds);
        }
    }

    public static String finish(String id) { return video.stop(id); }
    public static String recordStatus(String id) { return video.status(id); }

    public static void shutdown() {
        video.close();
        synchronized (torchLock) {
            if (torchManager != null) torchManager.unregisterTorchCallback(torchCallback);
            if (torchThread != null) torchThread.quitSafely();
            torchManager = null;
            torchStates.clear();
        }
    }

    public static String flashlight(Context context, Boolean enabled) {
        synchronized (torchLock) {
            CameraManager manager = context.getSystemService(CameraManager.class);
            if (manager == null) return error("This phone has no camera manager.");
            try {
                String id = findTorch(manager);
                if (id == null) return error("This phone has no Android-accessible flashlight.");
                if (torchManager == null) {
                    torchThread = new HandlerThread("PhoneMcpTorch");
                    torchThread.start();
                    torchCallback = new CameraManager.TorchCallback() {
                        @Override public void onTorchModeChanged(String id, boolean enabled) {
                            updateTorch(id, enabled);
                        }
                        @Override public void onTorchModeUnavailable(String id) { updateTorch(id, null); }
                    };
                    manager.registerTorchCallback(torchCallback, new Handler(torchThread.getLooper()));
                    torchManager = manager;
                }
                if (enabled != null) {
                    manager.setTorchMode(id, enabled);
                    return object("enabled", enabled, "camera_id", id).toString();
                }
                long deadline = android.os.SystemClock.elapsedRealtime() + 1000;
                while (!torchStates.containsKey(id)) {
                    long remaining = deadline - android.os.SystemClock.elapsedRealtime();
                    if (remaining <= 0) break;
                    torchLock.wait(remaining);
                }
                Boolean state = torchStates.get(id);
                if (state == null) return error("Flashlight state unavailable. The camera may be in use.");
                return object("enabled", state, "camera_id", id).toString();
            } catch (CameraAccessException | IllegalArgumentException | SecurityException unavailable) {
                return error("Flashlight unavailable. Check camera permissions and whether another app is using it.");
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
                return error("Flashlight request interrupted.");
            }
        }
    }

    private static void updateTorch(String id, Boolean enabled) {
        synchronized (torchLock) {
            torchStates.put(id, enabled);
            torchLock.notifyAll();
        }
    }

    private static String findTorch(CameraManager manager) throws CameraAccessException {
        String fallback = null;
        for (String id : manager.getCameraIdList()) {
            CameraCharacteristics camera = manager.getCameraCharacteristics(id);
            if (!Boolean.TRUE.equals(camera.get(CameraCharacteristics.FLASH_INFO_AVAILABLE))) continue;
            if (Integer.valueOf(CameraCharacteristics.LENS_FACING_BACK).equals(camera.get(CameraCharacteristics.LENS_FACING)))
                return id;
            if (fallback == null) fallback = id;
        }
        return fallback;
    }

    @Override protected String extension() { return ".mp4"; }

    @Override protected void configure(Context context, MediaRecorder recorder) throws IOException {
        manager = context.getSystemService(CameraManager.class);
        cameraId = null;
        if (manager == null) throw new IOException("No camera manager");
        try {
            int facing = front ? CameraCharacteristics.LENS_FACING_FRONT : CameraCharacteristics.LENS_FACING_BACK;
            for (String id : manager.getCameraIdList()) {
                CameraCharacteristics camera = manager.getCameraCharacteristics(id);
                if (!Integer.valueOf(facing).equals(camera.get(CameraCharacteristics.LENS_FACING))) continue;
                StreamConfigurationMap streams = camera.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
                Size size = streams == null ? null : recordingSize(streams.getOutputSizes(MediaRecorder.class));
                if (size == null) continue;
                cameraId = id;
                if (audio) recorder.setAudioSource(MediaRecorder.AudioSource.MIC);
                recorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
                recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
                recorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
                recorder.setVideoEncodingBitRate(1250000);
                recorder.setVideoFrameRate(30);
                recorder.setVideoSize(size.getWidth(), size.getHeight());
                Integer orientation = camera.get(CameraCharacteristics.SENSOR_ORIENTATION);
                if (orientation != null) recorder.setOrientationHint(orientation);
                if (audio) {
                    recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC);
                    recorder.setAudioSamplingRate(44100);
                    recorder.setAudioChannels(1);
                    recorder.setAudioEncodingBitRate(64000);
                }
                return;
            }
        } catch (CameraAccessException unavailable) {
            throw new IOException(unavailable);
        }
        throw new IOException("No compatible camera for requested facing");
    }

    private static Size recordingSize(Size[] sizes) {
        if (sizes == null) return null;
        Size chosen = null;
        long closest = Long.MAX_VALUE;
        for (Size size : sizes) {
            long difference = Math.abs((long) size.getWidth() * size.getHeight() - 640 * 480);
            if (difference < closest) {
                chosen = size;
                closest = difference;
            }
        }
        return chosen;
    }

    @Override protected void prepare(Context context, MediaRecorder recorder) throws IOException {
        super.prepare(context, recorder);
        surface = recorder.getSurface();
        HandlerThread cameraThread = new HandlerThread("PhoneMcpVideo");
        thread = cameraThread;
        thread.start();
        Handler handler = new Handler(thread.getLooper());
        CountDownLatch ready = new CountDownLatch(1);
        try {
            manager.openCamera(cameraId, new CameraDevice.StateCallback() {
                @Override public void onOpened(CameraDevice camera) {
                    synchronized (inputLock) {
                        if (thread != cameraThread) {
                            camera.close();
                            return;
                        }
                        device = camera;
                        openSession(camera, handler, ready, cameraThread);
                    }
                }
                @Override public void onDisconnected(CameraDevice camera) { fail(camera); }
                @Override public void onError(CameraDevice camera, int code) { fail(camera); }

                private void fail(CameraDevice camera) {
                    synchronized (inputLock) {
                        camera.close();
                        if (device == camera) device = null;
                    }
                    ready.countDown();
                }
            }, handler);
            if (!ready.await(8000, TimeUnit.MILLISECONDS))
                throw new IOException("Camera configuration timed out");
            synchronized (inputLock) {
                if (captureSession == null || device == null) throw new IOException("Camera disconnected or busy");
            }
        } catch (CameraAccessException unavailable) {
            throw new IOException(unavailable);
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            throw new IOException(interrupted);
        }
    }

    private void openSession(CameraDevice camera, Handler handler, CountDownLatch ready, HandlerThread owner) {
        try {
            CaptureRequest.Builder request = camera.createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
            request.addTarget(surface);
            camera.createCaptureSession(Collections.singletonList(surface), new CameraCaptureSession.StateCallback() {
                @Override public void onConfigured(CameraCaptureSession session) {
                    synchronized (inputLock) {
                        try {
                            if (thread != owner || device != camera) {
                                session.close();
                            } else {
                                session.setRepeatingRequest(request.build(), null, handler);
                                captureSession = session;
                            }
                        } catch (CameraAccessException | RuntimeException unavailable) {
                            session.close();
                        } finally {
                            ready.countDown();
                        }
                    }
                }
                @Override public void onConfigureFailed(CameraCaptureSession session) {
                    session.close();
                    ready.countDown();
                }
            }, handler);
        } catch (CameraAccessException | RuntimeException unavailable) {
            ready.countDown();
        }
    }

    @Override protected void closeInput() {
        synchronized (inputLock) {
            if (captureSession != null) captureSession.close();
            if (device != null) device.close();
            if (surface != null) surface.release();
            if (thread != null) thread.quitSafely();
            captureSession = null;
            device = null;
            surface = null;
            thread = null;
        }
    }
}
