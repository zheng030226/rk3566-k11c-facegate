package com.k11c.facegate;

import android.graphics.Rect;
import android.util.Log;

import com.google.android.gms.tasks.Tasks;
import com.google.mlkit.vision.common.InputImage;
import com.google.mlkit.vision.face.Face;
import com.google.mlkit.vision.face.FaceDetection;
import com.google.mlkit.vision.face.FaceDetector;
import com.google.mlkit.vision.face.FaceDetectorOptions;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/**
 * 100% 离线、原生兼容 Android 13 的人脸检测与眨眼动作活体控制器
 * 基于 Google ML Kit Bundled 模型，无需联网激活，不依赖 GMS。
 */
public class MlKitFaceHelper {

    public static final String TAG = "K11C_MLKIT";

    private static final long TRACK_TTL_MS = 1500L; // 1.5 秒宽限期，防单帧漏检重置活体

    // 眼睛睁开/闭合概率阈值（适配 15.6 FPS 下的自然眨眼）
    private static final float EYE_OPEN_THRESHOLD = 0.60f;
    private static final float EYE_CLOSED_THRESHOLD = 0.40f;

    public static class FaceItem {
        public final int trackingId;
        public final Rect boundingBox;
        public final boolean livenessPassed;
        public final float leftEyeOpen;
        public final float rightEyeOpen;

        public FaceItem(int trackingId, Rect boundingBox, boolean livenessPassed,
                        float leftEyeOpen, float rightEyeOpen) {
            this.trackingId = trackingId;
            this.boundingBox = boundingBox;
            this.livenessPassed = livenessPassed;
            this.leftEyeOpen = leftEyeOpen;
            this.rightEyeOpen = rightEyeOpen;
        }
    }

    public static class DetectResult {
        public final List<FaceItem> faces;
        public final long costMs;

        public DetectResult(List<FaceItem> faces, long costMs) {
            this.faces = faces;
            this.costMs = costMs;
        }
    }

    private static class BlinkState {
        boolean sawOpen = false;
        boolean sawClosedAfterOpen = false;
        boolean livenessPassed = false;
        // ★ 修改第 1 处：记录该人脸最后一次出现在画面中的时间戳
        long lastSeenMs = System.currentTimeMillis();
    }

    private final FaceDetector detector;
    private final Map<Integer, BlinkState> blinkStateMap = new ConcurrentHashMap<>();
    private long frameCounter = 0;

    public MlKitFaceHelper() {
        FaceDetectorOptions options = new FaceDetectorOptions.Builder()
                .setPerformanceMode(FaceDetectorOptions.PERFORMANCE_MODE_FAST)
                .setClassificationMode(FaceDetectorOptions.CLASSIFICATION_MODE_ALL)
                .setMinFaceSize(0.15f)
                .enableTracking()
                .build();
        this.detector = FaceDetection.getClient(options);
        Log.i(TAG, "ML Kit offline FaceDetector initialized (bundled, Android 13 native)");
    }

    /**
     * 必须在后台子线程调用（阻塞等待单帧推理完成，确保帧缓冲安全与耗时精确统计）
     */
    public DetectResult detectAndCheckBlink(byte[] nv21, int width, int height, int rotationDeg) {
        long t0 = System.currentTimeMillis();
        List<FaceItem> resultList = new ArrayList<>();
        if (nv21 == null) {
            return new DetectResult(resultList, 0);
        }

        try {
            InputImage inputImage = InputImage.fromByteArray(
                    nv21, width, height, rotationDeg, InputImage.IMAGE_FORMAT_NV21);
            List<Face> rawFaces = Tasks.await(detector.process(inputImage));

            // ★ 修改第 2 处：记录当前帧完成时间，并传给状态机刷新 lastSeenMs
            long now = System.currentTimeMillis();
            for (Face face : rawFaces) {
                Integer idObj = face.getTrackingId();
                int trackId = (idObj != null) ? idObj : -1;

                Float leftObj = face.getLeftEyeOpenProbability();
                Float rightObj = face.getRightEyeOpenProbability();
                float leftEye = (leftObj != null) ? leftObj : -1f;
                float rightEye = (rightObj != null) ? rightObj : -1f;

                boolean alive = updateBlinkLiveness(trackId, leftEye, rightEye, now);
                resultList.add(new FaceItem(trackId, face.getBoundingBox(), alive, leftEye, rightEye));
            }

            // ★ 修改第 2 处（续）：仅清理超过 1.5 秒未再出现的过期 trackId，不再漏检 1 帧就清空
            blinkStateMap.entrySet().removeIf(entry -> (now - entry.getValue().lastSeenMs) > TRACK_TTL_MS);
        } catch (Exception e) {
            Log.e(TAG, "ML Kit detect error", e);
        }

        long costMs = System.currentTimeMillis() - t0;
        frameCounter++;
        if (frameCounter % 15 == 0 || !resultList.isEmpty()) {
            if (!resultList.isEmpty()) {
                FaceItem first = resultList.get(0);
                Log.i(TAG, String.format("faces=%d | cost=%dms | id=%d | eye=(%.2f,%.2f) | alive=%s",
                        resultList.size(), costMs, first.trackingId,
                        first.leftEyeOpen, first.rightEyeOpen, first.livenessPassed));
            }
        }
        return new DetectResult(resultList, costMs);
    }

    // ★ 修改第 3 处：增加 now 参数，并在判断 livenessPassed 之前立刻续期 lastSeenMs
    private boolean updateBlinkLiveness(int trackId, float leftEye, float rightEye, long now) {
        if (trackId < 0) return false;

        BlinkState st = blinkStateMap.get(trackId);
        if (st == null) {
            st = new BlinkState();
            blinkStateMap.put(trackId, st);
        }
        st.lastSeenMs = now; // 关键：只要脸还在画面里，每帧都续期

        if (st.livenessPassed) {
            return true;
        }
        if (leftEye < 0f || rightEye < 0f) {
            return false;
        }

        float avgEye = (leftEye + rightEye) * 0.5f;
        if (!st.sawOpen) {
            if (avgEye >= EYE_OPEN_THRESHOLD) {
                st.sawOpen = true;
            }
        } else if (!st.sawClosedAfterOpen) {
            if (avgEye <= EYE_CLOSED_THRESHOLD) {
                st.sawClosedAfterOpen = true;
                Log.i(TAG, "Blink detected (eyes closed) for trackId=" + trackId);
            }
        } else {
            if (avgEye >= EYE_OPEN_THRESHOLD) {
                st.livenessPassed = true;
                Log.i(TAG, "Liveness PASSED (blink completed) for trackId=" + trackId);
            }
        }
        return st.livenessPassed;
    }

    public void close() {
        try {
            detector.close();
            blinkStateMap.clear();
            Log.i(TAG, "ML Kit FaceDetector closed cleanly");
        } catch (Exception e) {
            Log.w(TAG, "close error", e);
        }
    }
}