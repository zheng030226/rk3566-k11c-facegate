package com.k11c.facegate;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;
import android.util.Size;
import android.view.Surface;
import android.view.TextureView;

import androidx.annotation.NonNull;
import androidx.core.app.ActivityCompat;

import java.util.Arrays;
import java.util.concurrent.Semaphore;
import java.util.concurrent.TimeUnit;

/**
 * RK3566 K11C OV5647 Camera2 控制器
 * 双路输出：TextureView 实时预览 + ImageReader(YUV_420_888 -> NV21) 算法帧回调
 */
public class Camera2Helper {

    public static final String TAG = "K11C_CAM2";

    public interface CameraCallback {
        void onCameraOpened(String cameraId, Size previewSize, int sensorOrientation);
        void onNv21Frame(byte[] nv21, int width, int height, int avgLuma, float fps);
        void onCameraError(String msg);
    }

    private final Context context;
    private final TextureView textureView;
    private CameraCallback callback;
    private final YuvConverter yuvConverter = new YuvConverter();
    private final Semaphore openCloseLock = new Semaphore(1);

    private HandlerThread bgThread;
    private Handler bgHandler;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;

    private String cameraId;
    private Size previewSize = new Size(640, 480);
    private int sensorOrientation = 0;
    private int extraRotation = 180; // 手动旋转校准补偿: 0 / 90 / 180 / 270

    // 帧率统计
    private long fpsWindowStartMs = 0;
    private int fpsFrameCount = 0;
    private float currentFps = 0f;
    private long totalFrameCount = 0;

    public Camera2Helper(Context context, TextureView textureView, CameraCallback callback) {
        this.context = context.getApplicationContext();
        this.textureView = textureView;
        this.callback = callback;
    }

    public int rotateExtra90() {
        extraRotation = (extraRotation + 90) % 360;
        configureTransform(textureView.getWidth(), textureView.getHeight());
        Log.i(TAG, "Manual extraRotation set to " + extraRotation + " deg");
        return extraRotation;
    }

    public int getExtraRotation() {
        return extraRotation;
    }

    public int getSensorOrientation() {
        return sensorOrientation;
    }

    public void start() {
        startBackgroundThread();
        if (textureView.isAvailable()) {
            openCamera(textureView.getWidth(), textureView.getHeight());
        } else {
            textureView.setSurfaceTextureListener(surfaceTextureListener);
        }
    }

    public void stop() {
        closeCamera();
        stopBackgroundThread();
    }

    private final TextureView.SurfaceTextureListener surfaceTextureListener =
            new TextureView.SurfaceTextureListener() {
                @Override
                public void onSurfaceTextureAvailable(@NonNull SurfaceTexture surface, int width, int height) {
                    openCamera(width, height);
                }

                @Override
                public void onSurfaceTextureSizeChanged(@NonNull SurfaceTexture surface, int width, int height) {
                    configureTransform(width, height);
                }

                @Override
                public boolean onSurfaceTextureDestroyed(@NonNull SurfaceTexture surface) {
                    return true;
                }

                @Override
                public void onSurfaceTextureUpdated(@NonNull SurfaceTexture surface) {
                }
            };

    private void startBackgroundThread() {
        if (bgThread == null) {
            bgThread = new HandlerThread("K11cCamera2Bg");
            bgThread.start();
            bgHandler = new Handler(bgThread.getLooper());
        }
    }

    private void stopBackgroundThread() {
        if (bgThread != null) {
            bgThread.quitSafely();
            try {
                bgThread.join(1000);
            } catch (InterruptedException e) {
                Log.w(TAG, "stopBackgroundThread interrupted", e);
            }
            bgThread = null;
            bgHandler = null;
        }
    }

    private void openCamera(int viewWidth, int viewHeight) {
        if (ActivityCompat.checkSelfPermission(context, Manifest.permission.CAMERA)
                != PackageManager.PERMISSION_GRANTED) {
            if (callback != null) callback.onCameraError("缺少 CAMERA 权限");
            return;
        }

        CameraManager manager = (CameraManager) context.getSystemService(Context.CAMERA_SERVICE);
        if (manager == null) {
            if (callback != null) callback.onCameraError("无法获取 CameraManager");
            return;
        }

        try {
            if (!selectCameraAndSize(manager)) {
                if (callback != null) callback.onCameraError("未枚举到可用摄像头（请检查 OV5647 排线）");
                return;
            }

            // 创建 YUV_420_888 帧提取器（maxImages=2 防止积压，用完必须 close）
            imageReader = ImageReader.newInstance(
                    previewSize.getWidth(),
                    previewSize.getHeight(),
                    ImageFormat.YUV_420_888,
                    2);
            imageReader.setOnImageAvailableListener(onImageAvailableListener, bgHandler);

            textureView.post(() -> configureTransform(viewWidth, viewHeight));

            if (!openCloseLock.tryAcquire(2500, TimeUnit.MILLISECONDS)) {
                if (callback != null) callback.onCameraError("等待相机锁超时");
                return;
            }

            Log.i(TAG, "Opening cameraId=" + cameraId
                    + " size=" + previewSize.getWidth() + "x" + previewSize.getHeight()
                    + " sensorOrientation=" + sensorOrientation);
            manager.openCamera(cameraId, stateCallback, bgHandler);

        } catch (CameraAccessException | InterruptedException e) {
            Log.e(TAG, "openCamera failed", e);
            if (callback != null) callback.onCameraError("打开相机异常: " + e.getMessage());
        }
    }

    private boolean selectCameraAndSize(CameraManager manager) throws CameraAccessException {
        String[] idList = manager.getCameraIdList();
        if (idList.length == 0) {
            Log.e(TAG, "CameraIdList is empty!");
            return false;
        }

        String chosenId = idList[0];
        for (String id : idList) {
            CameraCharacteristics cc = manager.getCameraCharacteristics(id);
            Integer facing = cc.get(CameraCharacteristics.LENS_FACING);
            Integer orient = cc.get(CameraCharacteristics.SENSOR_ORIENTATION);
            Log.i(TAG, "Found camera id=" + id + " facing=" + facing + " orient=" + orient);
            if (facing != null && facing == CameraCharacteristics.LENS_FACING_BACK) {
                chosenId = id;
            }
        }

        this.cameraId = chosenId;
        CameraCharacteristics cc = manager.getCameraCharacteristics(chosenId);
        Integer orient = cc.get(CameraCharacteristics.SENSOR_ORIENTATION);
        this.sensorOrientation = (orient != null) ? orient : 0;

        StreamConfigurationMap map = cc.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        if (map == null) {
            return false;
        }

        Size[] yuvSizes = map.getOutputSizes(ImageFormat.YUV_420_888);
        Size[] texSizes = map.getOutputSizes(SurfaceTexture.class);
        Log.i(TAG, "Supported YUV_420_888 sizes: " + Arrays.toString(yuvSizes));

        // 优先选择 640x480（匹配 OV5647 原生 4:3 且最适合 RK3566 实时离线人脸识别）
        Size best = chooseOptimalSize(yuvSizes, texSizes, 640, 480);
        if (best != null) {
            this.previewSize = best;
        }
        return true;
    }

    private Size chooseOptimalSize(Size[] yuvSizes, Size[] texSizes, int targetW, int targetH) {
        if (yuvSizes == null || yuvSizes.length == 0) return null;
        Size best = null;
        int minScore = Integer.MAX_VALUE;
        for (Size ys : yuvSizes) {
            boolean alsoInTex = false;
            if (texSizes != null) {
                for (Size ts : texSizes) {
                    if (ts.getWidth() == ys.getWidth() && ts.getHeight() == ys.getHeight()) {
                        alsoInTex = true;
                        break;
                    }
                }
            }
            if (!alsoInTex) continue;
            if (ys.getWidth() == targetW && ys.getHeight() == targetH) {
                return ys;
            }
            int score = Math.abs(ys.getWidth() - targetW) + Math.abs(ys.getHeight() - targetH);
            if (score < minScore) {
                minScore = score;
                best = ys;
            }
        }
        return best != null ? best : yuvSizes[0];
    }

    private final CameraDevice.StateCallback stateCallback = new CameraDevice.StateCallback() {
        @Override
        public void onOpened(@NonNull CameraDevice camera) {
            openCloseLock.release();
            cameraDevice = camera;
            createPreviewSession();
            if (callback != null) {
                callback.onCameraOpened(cameraId, previewSize, sensorOrientation);
            }
        }

        @Override
        public void onDisconnected(@NonNull CameraDevice camera) {
            openCloseLock.release();
            camera.close();
            cameraDevice = null;
            Log.w(TAG, "Camera disconnected");
        }

        @Override
        public void onError(@NonNull CameraDevice camera, int error) {
            openCloseLock.release();
            camera.close();
            cameraDevice = null;
            Log.e(TAG, "Camera device error=" + error);
            if (callback != null) {
                callback.onCameraError("CameraDevice onError code=" + error);
            }
        }
    };

    @SuppressWarnings("deprecation")
    private void createPreviewSession() {
        try {
            SurfaceTexture texture = textureView.getSurfaceTexture();
            if (texture == null || cameraDevice == null || imageReader == null) {
                return;
            }
            texture.setDefaultBufferSize(previewSize.getWidth(), previewSize.getHeight());
            Surface previewSurface = new Surface(texture);
            Surface readerSurface = imageReader.getSurface();

            final CaptureRequest.Builder builder =
                    cameraDevice.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
            builder.addTarget(previewSurface);
            builder.addTarget(readerSurface);

            // 启用自动曝光与自动白平衡（触发 RKISP 3A 算法）
            builder.set(CaptureRequest.CONTROL_MODE, CaptureRequest.CONTROL_MODE_AUTO);
            builder.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
            builder.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);

            cameraDevice.createCaptureSession(
                    Arrays.asList(previewSurface, readerSurface),
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(@NonNull CameraCaptureSession session) {
                            if (cameraDevice == null) return;
                            captureSession = session;
                            try {
                                captureSession.setRepeatingRequest(builder.build(), null, bgHandler);
                                Log.i(TAG, "Repeating preview + ImageReader session started!");
                            } catch (CameraAccessException e) {
                                Log.e(TAG, "setRepeatingRequest failed", e);
                                if (callback != null) {
                                    callback.onCameraError("启动预览流失败: " + e.getMessage());
                                }
                            }
                        }

                        @Override
                        public void onConfigureFailed(@NonNull CameraCaptureSession session) {
                            Log.e(TAG, "CameraCaptureSession onConfigureFailed");
                            if (callback != null) {
                                callback.onCameraError("CaptureSession 配置失败");
                            }
                        }
                    },
                    bgHandler
            );
        } catch (CameraAccessException e) {
            Log.e(TAG, "createPreviewSession failed", e);
            if (callback != null) {
                callback.onCameraError("创建会话异常: " + e.getMessage());
            }
        }
    }

    private final ImageReader.OnImageAvailableListener onImageAvailableListener = reader -> {
        Image image = null;
        try {
            image = reader.acquireLatestImage();
            if (image == null) return;

            byte[] nv21 = yuvConverter.yuv420ToNv21(image);
            int avgLuma = yuvConverter.getLastAvgLuma();
            int w = image.getWidth();
            int h = image.getHeight();

            long now = System.currentTimeMillis();
            if (fpsWindowStartMs == 0) {
                fpsWindowStartMs = now;
            }
            fpsFrameCount++;
            totalFrameCount++;
            long elapsed = now - fpsWindowStartMs;
            if (elapsed >= 1000) {
                currentFps = fpsFrameCount * 1000f / elapsed;
                fpsFrameCount = 0;
                fpsWindowStartMs = now;
                Log.i(TAG, String.format("NV21 stream alive: %dx%d (%d bytes) | fps=%.1f | avgY=%d | total=%d",
                        w, h, nv21.length, currentFps, avgLuma, totalFrameCount));
            }

            if (callback != null) {
                callback.onNv21Frame(nv21, w, h, avgLuma, currentFps);
            }
        } catch (Exception e) {
            Log.e(TAG, "Frame processing error", e);
        } finally {
            if (image != null) {
                image.close(); // 铁律：无论如何必须归还缓冲，否则 2 帧后死锁
            }
        }
    };

    /**
     * 按原始比例自适应填充 TextureView，同时支持手动旋转 90° 校准，杜绝人脸拉伸变形
     */
    public void configureTransform(int viewW, int viewH) {
        if (viewW <= 0 || viewH <= 0 || previewSize == null) return;

        float cx = viewW / 2f;
        float cy = viewH / 2f;

        // HAL 按 sensorOrientation 送给 TextureView 后的基础宽高
        boolean halSwapped = (sensorOrientation == 90 || sensorOrientation == 270);
        float contentW = halSwapped ? previewSize.getHeight() : previewSize.getWidth();
        float contentH = halSwapped ? previewSize.getWidth() : previewSize.getHeight();

        Matrix matrix = new Matrix();
        if (extraRotation == 90 || extraRotation == 270) {
            float fitScale = Math.min(viewW / contentH, viewH / contentW);
            float targetScreenW = contentH * fitScale;
            float targetScreenH = contentW * fitScale;
            matrix.setScale(targetScreenH / viewW, targetScreenW / viewH, cx, cy);
            matrix.postRotate(extraRotation, cx, cy);
        } else {
            float fitScale = Math.min(viewW / contentW, viewH / contentH);
            float targetW = contentW * fitScale;
            float targetH = contentH * fitScale;
            matrix.setScale(targetW / viewW, targetH / viewH, cx, cy);
            if (extraRotation == 180) {
                matrix.postRotate(180, cx, cy);
            }
        }
        textureView.setTransform(matrix);
    }

    private void closeCamera() {
        try {
            openCloseLock.acquire();
            if (captureSession != null) {
                captureSession.close();
                captureSession = null;
            }
            if (cameraDevice != null) {
                cameraDevice.close();
                cameraDevice = null;
            }
            if (imageReader != null) {
                imageReader.close();
                imageReader = null;
            }
            Log.i(TAG, "Camera2 closed cleanly");
        } catch (InterruptedException e) {
            Log.w(TAG, "closeCamera interrupted", e);
        } finally {
            openCloseLock.release();
        }
    }
}