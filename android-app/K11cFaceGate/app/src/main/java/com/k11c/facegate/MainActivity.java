package com.k11c.facegate;

import android.Manifest;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Rect;
import android.os.Bundle;
import android.util.Log;
import android.util.Size;
import android.view.TextureView;
import android.widget.Button;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;

public class MainActivity extends AppCompatActivity {

    // ★ Day 20 新增：门禁识别与防抖冷却核心参数（按实测分值可随时微调）
    private static final String TAG_GATE = "K11C_GATE";
    private static final float MATCH_THRESHOLD = 0.72f;          // 1:N 余弦相似度放行阈值
    private static final long RECOG_CACHE_MS = 800L;             // 同追踪 ID 的 TFLite 比对缓存周期
    private static final long AUTO_GATE_COOLDOWN_MS = 6000L;     // 自动关闸泄力后的 6 秒冷却防抖期
    private static final long STRANGER_LOG_INTERVAL_MS = 1500L;  // 陌生人拦截日志节流间隔

    private static class RecogCacheEntry {
        final FaceDatabase.MatchResult result;
        final long timestampMs;

        RecogCacheEntry(FaceDatabase.MatchResult result, long timestampMs) {
            this.result = result;
            this.timestampMs = timestampMs;
        }
    }

    // === Day 15 原有：舵机控件与后台线程池 ===
    private TextView tvStatus;
    private TextView tvLog;
    private Button btnGateCycle;

    private final ExecutorService servoExecutor = Executors.newSingleThreadExecutor();
    private final AtomicBoolean gateBusy = new AtomicBoolean(false);
    private final StringBuilder logBuffer = new StringBuilder();

    // === Day 16–18：Camera2 预览 + ML Kit 离线人脸检测与眨眼活体 ===
    private static final int REQ_CAMERA_PERMISSION = 1001;
    private TextureView texturePreview;
    private FaceRectView faceRectView;
    private TextView tvCamHud;
    private Camera2Helper camera2Helper;
    private volatile long lastHudUpdateMs = 0;
    private boolean cameraStarted = false;
    private boolean permissionRequested = false;

    private MlKitFaceHelper mlKitFaceHelper;
    private final ExecutorService faceExecutor = Executors.newSingleThreadExecutor();
    private final AtomicBoolean faceBusy = new AtomicBoolean(false);
    private byte[] faceFrameCopy;
    private volatile String faceHudSummary = "MLKit 离线就绪";

    // === Day 19：TFLite 特征提取引擎 + 本地持久化特征库 ===
    private FaceRecognizerHelper faceRecognizer;
    private FaceDatabase faceDatabase;
    private Button btnEnrollFace;
    private Button btnClearFaceDb;
    private final AtomicBoolean enrollRequested = new AtomicBoolean(false);

    // ★ Day 20 新增：1:N 比对缓存与自动开闸防抖状态
    private final Map<Integer, RecogCacheEntry> recogCache = new ConcurrentHashMap<>();
    private volatile long lastAutoGateFinishMs = 0L;
    private volatile long lastStrangerLogMs = 0L;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        // --- Day 15 原有：舵机控制绑定 ---
        tvStatus = findViewById(R.id.tvStatus);
        tvLog = findViewById(R.id.tvLog);
        btnGateCycle = findViewById(R.id.btnGateCycle);

        findViewById(R.id.btnAngle0).setOnClickListener(v -> runSingleAngle(0));
        findViewById(R.id.btnAngle90).setOnClickListener(v -> runSingleAngle(90));
        findViewById(R.id.btnAngle180).setOnClickListener(v -> runSingleAngle(180));
        findViewById(R.id.btnDisable).setOnClickListener(v -> runDisable());
        findViewById(R.id.btnRefresh).setOnClickListener(v -> refreshState("手动刷新"));
        btnGateCycle.setOnClickListener(v -> runGateCycle(3000, "手动模拟开闸", false));

        refreshState("启动自检");

        // --- Day 16–18：OV5647 Camera2 + ML Kit 离线人脸检测 ---
        texturePreview = findViewById(R.id.texturePreview);
        faceRectView = findViewById(R.id.faceRectView);
        tvCamHud = findViewById(R.id.tvCamHud);
        Button btnRotate = findViewById(R.id.btnRotate);

        mlKitFaceHelper = new MlKitFaceHelper();
        appendLog("MLKit: 离线人脸与眨眼活体引擎已就绪");

        // --- Day 19：初始化 TFLite 模型与本地人脸库 ---
        faceDatabase = new FaceDatabase(this);
        faceRecognizer = new FaceRecognizerHelper();
        boolean tfliteOk = faceRecognizer.init(this);
        appendLog(tfliteOk
                ? String.format(Locale.US, "TFLite: OK (dim=%d, 库=%d人, 阈值=%.2f)",
                faceRecognizer.getEmbeddingDim(), faceDatabase.getCount(), MATCH_THRESHOLD)
                : "TFLite: FAIL -> " + faceRecognizer.getInitError());

        btnEnrollFace = findViewById(R.id.btnEnrollFace);
        btnClearFaceDb = findViewById(R.id.btnClearFaceDb);
        btnEnrollFace.setText("录入当前人脸 (库:" + faceDatabase.getCount() + ")");

        btnEnrollFace.setOnClickListener(v -> {
            if (!faceRecognizer.isInitialized()) {
                appendLog("无法录入：TFLite 模型未就绪");
                return;
            }
            enrollRequested.set(true);
            appendLog("请单人正脸对准摄像头，正在抓取下一帧特征...");
        });

        btnClearFaceDb.setOnClickListener(v -> {
            faceDatabase.clearAll();
            recogCache.clear(); // ★ Day 20：清空库时同步清除缓存，立即生效
            btnEnrollFace.setText("录入当前人脸 (库:0)");
            appendLog("已清空本地人脸特征库");
        });

        camera2Helper = new Camera2Helper(this, texturePreview, new Camera2Helper.CameraCallback() {
            @Override
            public void onCameraOpened(String cameraId, Size previewSize, int sensorOrientation) {
                runOnUiThread(() -> tvCamHud.setText(String.format(Locale.US,
                        "CAM[%s] %dx%d | %s",
                        cameraId, previewSize.getWidth(), previewSize.getHeight(), faceHudSummary)));
            }

            @Override
            public void onNv21Frame(byte[] nv21, int width, int height, int avgLuma, float fps) {
                // 1. 异步投递给 ML Kit + TFLite 管道（上一帧未算完自动跳帧，保证预览丝滑）
                if (mlKitFaceHelper != null && faceBusy.compareAndSet(false, true)) {
                    if (faceFrameCopy == null || faceFrameCopy.length != nv21.length) {
                        faceFrameCopy = new byte[nv21.length];
                    }
                    System.arraycopy(nv21, 0, faceFrameCopy, 0, nv21.length);
                    final int rot = (camera2Helper.getSensorOrientation() + camera2Helper.getExtraRotation()) % 360;

                    faceExecutor.execute(() -> {
                        try {
                            MlKitFaceHelper.DetectResult res =
                                    mlKitFaceHelper.detectAndCheckBlink(faceFrameCopy, width, height, rot);
                            long nowMs = System.currentTimeMillis();

                            // 先处理“录入当前人脸”请求
                            if (enrollRequested.get()) {
                                handleEnrollment(res, width, height, rot);
                            }

                            // ★ Day 20 核心：活体通过 → 1:N 实时余弦比对 → 自动开闸联动与 6 秒冷却防抖
                            List<FaceRectView.DrawItem> drawItems = new ArrayList<>();
                            int dbCount = faceDatabase.getCount();
                            String latestMatchHud = "";

                            for (MlKitFaceHelper.FaceItem fi : res.faces) {
                                String tag;
                                int color;

                                if (!fi.livenessPassed) {
                                    // 阶段 1：未完成眨眼活体，拦截照片且不消耗 TFLite 算力
                                    tag = "请眨眼验证 ID:" + fi.trackingId;
                                    color = Color.YELLOW;
                                } else if (!faceRecognizer.isInitialized() || dbCount == 0) {
                                    // 活体已过，但库为空
                                    tag = "活体通过(请先录入)";
                                    color = Color.CYAN;
                                } else {
                                    // 阶段 2：活体通过，查缓存或调用 MobileFaceNet 执行 1:N 检索
                                    FaceDatabase.MatchResult match = getOrComputeMatch(
                                            fi, faceFrameCopy, width, height, rot, nowMs);

                                    if (match == null) {
                                        tag = "特征提取中... ID:" + fi.trackingId;
                                        color = Color.CYAN;
                                    } else if (match.matched) {
                                        color = Color.GREEN;
                                        long sinceFinish = nowMs - lastAutoGateFinishMs;
                                        if (gateBusy.get()) {
                                            tag = String.format(Locale.US, "%s (%.2f) 开闸中",
                                                    match.name, match.score);
                                        } else if (lastAutoGateFinishMs > 0 && sinceFinish < AUTO_GATE_COOLDOWN_MS) {
                                            long remainSec = (AUTO_GATE_COOLDOWN_MS - sinceFinish + 999) / 1000;
                                            tag = String.format(Locale.US, "%s (%.2f) 冷却%ds",
                                                    match.name, match.score, remainSec);
                                        } else {
                                            // 双通过且不在冷却期：自动触发 Pin 10 舵机 3 秒开闸闭环！
                                            tag = String.format(Locale.US, "%s (%.2f) 验证通过!",
                                                    match.name, match.score);
                                            String reason = String.format(Locale.US,
                                                    "刷脸放行 %s (score=%.3f, id=%d)",
                                                    match.name, match.score, fi.trackingId);
                                            Log.i(TAG_GATE, "ACCESS GRANTED -> " + reason);
                                            runGateCycle(3000, reason, true);
                                        }
                                        latestMatchHud = String.format(Locale.US,
                                                " | 命中:%s(%.2f)", match.name, match.score);
                                    } else {
                                        // 活体通过但 1:N 分数未达标：红框拦截，绝不开闸
                                        color = Color.RED;
                                        tag = String.format(Locale.US, "陌生人拦截 (%.2f)", match.score);
                                        latestMatchHud = String.format(Locale.US,
                                                " | 陌生人(%.2f)", match.score);
                                        if (nowMs - lastStrangerLogMs >= STRANGER_LOG_INTERVAL_MS) {
                                            lastStrangerLogMs = nowMs;
                                            String denyMsg = String.format(Locale.US,
                                                    "陌生人拦截: bestScore=%.3f < %.2f (id=%d)",
                                                    match.score, MATCH_THRESHOLD, fi.trackingId);
                                            Log.w(TAG_GATE, "ACCESS DENIED -> " + denyMsg);
                                            appendLog(denyMsg);
                                        }
                                    }
                                }
                                drawItems.add(new FaceRectView.DrawItem(fi.boundingBox, tag, color));
                            }

                            // 定期清理过期比对缓存
                            recogCache.entrySet().removeIf(e -> (nowMs - e.getValue().timestampMs) > 3000L);

                            // ML Kit 已按 rot 旋转出正像坐标，传给 FaceRectView 时 rotationDeg 固定为 0
                            boolean swapped = (rot == 90 || rot == 270);
                            int uprightW = swapped ? height : width;
                            int uprightH = swapped ? width : height;
                            faceRectView.updateFaces(drawItems, uprightW, uprightH, 0);

                            faceHudSummary = String.format(Locale.US,
                                    "人脸:%d | 检测:%dms%s", res.faces.size(), res.costMs, latestMatchHud);
                        } finally {
                            faceBusy.set(false);
                        }
                    });
                }

                // 2. 每 300ms 刷新一次顶部 HUD
                long now = System.currentTimeMillis();
                if (now - lastHudUpdateMs >= 300) {
                    lastHudUpdateMs = now;
                    final String summary = faceHudSummary;
                    runOnUiThread(() -> tvCamHud.setText(String.format(Locale.US,
                            "OV5647 %dx%d | %.1f FPS | avgY=%d | %s",
                            width, height, fps, avgLuma, summary)));
                }
            }

            @Override
            public void onCameraError(String msg) {
                runOnUiThread(() -> tvCamHud.setText("CAM ERROR: " + msg));
                appendLog("CAM ERROR: " + msg);
            }
        });

        btnRotate.setOnClickListener(v -> {
            int deg = camera2Helper.rotateExtra90();
            tvCamHud.setText("已手动旋转补偿至: +" + deg + "°");
        });
    }

    // ★ Day 20：单人特征录入处理
    private void handleEnrollment(MlKitFaceHelper.DetectResult res, int width, int height, int rot) {
        if (res.faces.size() == 1 && enrollRequested.compareAndSet(true, false)) {
            Rect box = res.faces.get(0).boundingBox;
            float[] emb = faceRecognizer.extractEmbeddingFromNv21(
                    faceFrameCopy, width, height, rot, box);
            if (emb != null) {
                FaceDatabase.MatchResult preCheck = faceDatabase.findBestMatch(emb, MATCH_THRESHOLD);
                String userName = "User_" + (faceDatabase.getCount() + 1);
                faceDatabase.enrollFace(userName, emb);
                recogCache.clear(); // 新用户入库后清缓存，立刻可识别
                int total = faceDatabase.getCount();
                Log.i(TAG_GATE, String.format(Locale.US,
                        "ENROLL OK -> %s (total=%d, preCheck=%s %.3f)",
                        userName, total, preCheck.name, preCheck.score));
                runOnUiThread(() -> {
                    btnEnrollFace.setText("录入当前人脸 (库:" + total + ")");
                    appendLog(String.format(Locale.US,
                            "录入成功: %s (共%d人) | 录入前比对: %s (%.3f)",
                            userName, total, preCheck.name, preCheck.score));
                });
            } else {
                appendLog("录入失败：人脸过小或裁剪异常，请靠近镜头重试");
            }
        } else if (res.faces.size() > 1) {
            enrollRequested.set(false);
            appendLog("录入取消：画面中检测到多人，请保持单人正脸");
        }
    }

    // ★ Day 20：带 800ms 缓存节流的 1:N 余弦相似度检索
    private FaceDatabase.MatchResult getOrComputeMatch(
            MlKitFaceHelper.FaceItem fi, byte[] nv21, int width, int height, int rot, long nowMs) {
        RecogCacheEntry cached = recogCache.get(fi.trackingId);
        if (cached != null && (nowMs - cached.timestampMs) < RECOG_CACHE_MS) {
            return cached.result;
        }
        float[] emb = faceRecognizer.extractEmbeddingFromNv21(
                nv21, width, height, rot, fi.boundingBox);
        if (emb == null) {
            return (cached != null) ? cached.result : null;
        }
        FaceDatabase.MatchResult result = faceDatabase.findBestMatch(emb, MATCH_THRESHOLD);
        recogCache.put(fi.trackingId, new RecogCacheEntry(result, nowMs));
        Log.i(TAG_GATE, String.format(Locale.US,
                "1:N MATCH -> id=%d | matched=%b | name=%s | score=%.3f (th=%.2f)",
                fi.trackingId, result.matched, result.name, result.score, MATCH_THRESHOLD));
        return result;
    }

    private void startCameraOnce() {
        if (camera2Helper != null && !cameraStarted) {
            cameraStarted = true;
            camera2Helper.start();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA)
                == PackageManager.PERMISSION_GRANTED) {
            startCameraOnce();
        } else if (!permissionRequested) {
            permissionRequested = true;
            ActivityCompat.requestPermissions(
                    this, new String[]{Manifest.permission.CAMERA}, REQ_CAMERA_PERMISSION);
        }
    }

    @Override
    protected void onPause() {
        if (camera2Helper != null && cameraStarted) {
            camera2Helper.stop();
            cameraStarted = false;
        }
        super.onPause();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions,
                                           @NonNull int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_CAMERA_PERMISSION) {
            if (grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
                startCameraOnce();
            } else {
                tvCamHud.setText("CAM ERROR: 相机权限被拒绝，请在系统设置中开启");
            }
        }
    }

    // === 舵机硬件业务（支持手动测试与刷脸自动触发共用防重入锁） ===
    private void runSingleAngle(int angle) {
        servoExecutor.execute(() -> {
            int ret = ServoJni.nativeSetAngle(angle);
            appendLog("SET_ANGLE(" + angle + "°) -> " + ServoJni.formatError(ret));
            refreshStateInternal();
        });
    }

    private void runDisable() {
        servoExecutor.execute(() -> {
            int ret = ServoJni.nativeDisable();
            appendLog("PWM_DISABLE -> " + ServoJni.formatError(ret));
            refreshStateInternal();
        });
    }

    private void runGateCycle(long holdMs, String triggerReason, boolean isAutoTrigger) {
        if (!gateBusy.compareAndSet(false, true)) {
            if (!isAutoTrigger) {
                appendLog("忽略重复触发：门禁正在开合中...");
            }
            return;
        }
        runOnUiThread(() -> btnGateCycle.setEnabled(false));

        servoExecutor.execute(() -> {
            try {
                appendLog("=== [" + triggerReason + "] 开始开闸 (hold=" + (holdMs / 1000) + "s) ===");

                int ret = ServoJni.nativeSetAngle(0);
                appendLog("[1] 0° 关闸复位 -> " + ServoJni.formatError(ret));
                refreshStateInternal();
                if (ret != 0) return;
                Thread.sleep(600);

                ret = ServoJni.nativeSetAngle(90);
                appendLog("[2] 90° 开闸通行 -> " + ServoJni.formatError(ret));
                refreshStateInternal();
                if (ret != 0) return;
                Thread.sleep(holdMs);

                ret = ServoJni.nativeSetAngle(0);
                appendLog("[3] 0° 自动关闸 -> " + ServoJni.formatError(ret));
                refreshStateInternal();
                if (ret != 0) return;
                Thread.sleep(800);

                ret = ServoJni.nativeDisable();
                appendLog("[4] PWM 泄力停振 -> " + ServoJni.formatError(ret));
                refreshStateInternal();
                appendLog("=== 门禁开闸闭环完成" + (isAutoTrigger ? "（进入 6 秒防抖冷却）" : "") + " ===");
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } finally {
                if (isAutoTrigger) {
                    lastAutoGateFinishMs = System.currentTimeMillis();
                }
                gateBusy.set(false);
                runOnUiThread(() -> btnGateCycle.setEnabled(true));
            }
        });
    }

    private void refreshState(String tag) {
        servoExecutor.execute(() -> {
            appendLog("读取状态 (" + tag + ")");
            refreshStateInternal();
        });
    }

    private void refreshStateInternal() {
        int[] err = new int[1];
        ServoJni.ServoState st = ServoJni.readState(err);
        runOnUiThread(() -> {
            if (st != null) {
                String text = String.format(Locale.US,
                        "节点: /dev/k11c_servo [已连通]\n"
                                + "使能: %s (enabled=%d)\n"
                                + "角度: %d°\n"
                                + "脉宽: %d ns / 周期 %d ns",
                        st.enabled == 1 ? "输出中" : "已停振泄力",
                        st.enabled, st.angle, st.dutyNs, st.periodNs);
                tvStatus.setText(text);
            } else {
                tvStatus.setText("读取失败: " + ServoJni.formatError(err[0])
                        + "\n提示: 若为 errno=2 请确认已 insmod k11c_servo.ko");
            }
        });
    }

    private void appendLog(String msg) {
        String ts = new SimpleDateFormat("HH:mm:ss", Locale.US).format(new Date());
        runOnUiThread(() -> {
            logBuffer.insert(0, "[" + ts + "] " + msg + "\n");
            if (logBuffer.length() > 1200) {
                logBuffer.setLength(1200);
            }
            tvLog.setText(logBuffer.toString());
        });
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (mlKitFaceHelper != null) {
            mlKitFaceHelper.close();
        }
        if (faceRecognizer != null) {
            faceRecognizer.close();
        }
        faceExecutor.shutdownNow();
        servoExecutor.shutdownNow();
    }
}