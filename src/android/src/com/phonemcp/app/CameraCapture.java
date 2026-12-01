package com.phonemcp.app;

import android.app.Activity;
import android.content.Context;
import android.graphics.ImageFormat;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureFailure;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Size;

import java.nio.ByteBuffer;
import java.util.Collections;

/** Executes one still capture in the visible app process. */
public final class CameraCapture {
    private static final Handler worker = createWorker();
    private static final long MAX_PIXELS = 2_500_000;
    private volatile byte[] jpeg;
    private volatile String error;
    private boolean finished;
    private CameraDevice device;
    private CameraCaptureSession session;
    private ImageReader reader;

    public CameraCapture(Context context, boolean front) {
        CameraManager manager = context.getSystemService(CameraManager.class);
        int rotation = context instanceof Activity
            ? ((Activity) context).getWindowManager().getDefaultDisplay().getRotation() * 90 : 0;
        worker.post(() -> open(manager, front, rotation));
    }

    public byte[] jpeg() { return jpeg; }
    public String error() { return error; }
    public void cancel() { worker.post(() -> finish(null, "Camera capture cancelled.")); }

    private static Handler createWorker() {
        HandlerThread thread = new HandlerThread("PhoneMcpCamera");
        thread.start();
        return new Handler(thread.getLooper());
    }

    private void open(CameraManager manager, boolean front, int rotation) {
        try {
            int facing = front ? CameraCharacteristics.LENS_FACING_FRONT : CameraCharacteristics.LENS_FACING_BACK;
            for (String id : manager.getCameraIdList()) {
                CameraCharacteristics info = manager.getCameraCharacteristics(id);
                Integer lens = info.get(CameraCharacteristics.LENS_FACING);
                if (lens == null || lens != facing) continue;
                StreamConfigurationMap streams = info.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
                Size size = streams == null ? null : jpegSize(streams.getOutputSizes(ImageFormat.JPEG));
                if (size == null) continue;
                Integer sensor = info.get(CameraCharacteristics.SENSOR_ORIENTATION);
                int orientation = ((sensor == null ? 0 : sensor) + (front ? rotation : -rotation) + 360) % 360;
                reader = ImageReader.newInstance(size.getWidth(), size.getHeight(), ImageFormat.JPEG, 2);
                reader.setOnImageAvailableListener(this::readImage, worker);
                manager.openCamera(id, new CameraDevice.StateCallback() {
                    @Override public void onOpened(CameraDevice camera) {
                        if (finished) { camera.close(); return; }
                        device = camera;
                        configure(orientation);
                    }
                    @Override public void onDisconnected(CameraDevice camera) {
                        camera.close();
                        finish(null, "Camera disconnected.");
                    }
                    @Override public void onError(CameraDevice camera, int code) {
                        camera.close();
                        finish(null, "Android camera error " + code + ".");
                    }
                }, worker);
                return;
            }
            finish(null, "The requested camera is unavailable.");
        } catch (CameraAccessException | RuntimeException exception) {
            finish(null, "Could not open camera: " + exception.getMessage());
        }
    }

    private static Size jpegSize(Size[] sizes) {
        if (sizes == null) return null;
        Size best = null;
        long selected = 0;
        for (Size candidate : sizes) {
            long pixels = (long) candidate.getWidth() * candidate.getHeight();
            if (best == null || (selected > MAX_PIXELS ? pixels < selected : pixels <= MAX_PIXELS && pixels > selected)) {
                best = candidate;
                selected = pixels;
            }
        }
        return best;
    }

    private void configure(int orientation) {
        try {
            device.createCaptureSession(Collections.singletonList(reader.getSurface()),
                new CameraCaptureSession.StateCallback() {
                    @Override public void onConfigured(CameraCaptureSession configured) {
                        if (finished) { configured.close(); return; }
                        session = configured;
                        takePhoto(orientation);
                    }
                    @Override public void onConfigureFailed(CameraCaptureSession failed) {
                        failed.close();
                        finish(null, "Could not configure camera capture.");
                    }
                }, worker);
        } catch (CameraAccessException | RuntimeException exception) {
            finish(null, "Could not configure camera: " + exception.getMessage());
        }
    }

    private void takePhoto(int orientation) {
        try {
            CaptureRequest.Builder request = device.createCaptureRequest(CameraDevice.TEMPLATE_STILL_CAPTURE);
            request.addTarget(reader.getSurface());
            request.set(CaptureRequest.JPEG_ORIENTATION, orientation);
            request.set(CaptureRequest.JPEG_QUALITY, (byte) 90);
            session.capture(request.build(), new CameraCaptureSession.CaptureCallback() {
                @Override public void onCaptureFailed(CameraCaptureSession source,
                                                       CaptureRequest capture, CaptureFailure failure) {
                    finish(null, "Android camera could not take the photo.");
                }
            }, worker);
        } catch (CameraAccessException | RuntimeException exception) {
            finish(null, "Could not take photo: " + exception.getMessage());
        }
    }

    private void readImage(ImageReader source) {
        if (finished) return;
        byte[] data;
        try (Image image = source.acquireNextImage()) {
            if (image == null) return;
            ByteBuffer buffer = image.getPlanes()[0].getBuffer();
            data = new byte[buffer.remaining()];
            buffer.get(data);
        } catch (RuntimeException exception) {
            finish(null, "Could not read photo: " + exception.getMessage());
            return;
        }
        finish(data, null);
    }

    private void finish(byte[] data, String failure) {
        if (finished) return;
        finished = true;
        if (session != null) session.close();
        if (device != null) device.close();
        if (reader != null) reader.close();
        jpeg = data;
        error = failure;
    }
}
