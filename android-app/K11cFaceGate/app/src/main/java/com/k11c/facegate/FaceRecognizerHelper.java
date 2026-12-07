package com.k11c.facegate;

import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.ImageFormat;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.YuvImage;
import android.os.SystemClock;
import android.util.Log;

import org.tensorflow.lite.DataType;
import org.tensorflow.lite.Interpreter;
import org.tensorflow.lite.Tensor;

import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.MappedByteBuffer;
import java.nio.channels.FileChannel;
import java.util.Locale;

/**
 * Day 19：离线 TensorFlow Lite 人脸特征提取引擎（MobileFaceNet / FaceNet 自适应）
 * - 通过 MappedByteBuffer 零拷贝加载 assets/mobilefacenet.tflite
 * - 自动探测输入尺寸、数据类型（FLOAT32/UINT8）及输出特征维度（128/192/512）
 * - 预分配直内存 ByteBuffer，避免逐帧 GC 抖动
 */
public class FaceRecognizerHelper {
    private static final String TAG = "K11C_TFLITE";
    private static final String MODEL_ASSET_NAME = "mobilefacenet.tflite";
    private static final int NUM_THREADS = 3; // RK3566 四核 A55，留 1 核给 Camera2/UI 与舵机中断

    private Interpreter interpreter;
    private int inputWidth = 112;
    private int inputHeight = 112;
    private DataType inputDataType = DataType.FLOAT32;
    private int embeddingDim = 192;
    private DataType outputDataType = DataType.FLOAT32;
    private float outputScale = 1.0f;
    private int outputZeroPoint = 0;

    private ByteBuffer inputBuffer;
    private int[] pixelBuffer;
    private boolean initialized = false;
    private String initError = "";

    public synchronized boolean init(Context context) {
        if (initialized) {
            return true;
        }
        try {
            MappedByteBuffer modelBuffer = loadModelFile(context, MODEL_ASSET_NAME);
            Interpreter.Options options = new Interpreter.Options();
            options.setNumThreads(NUM_THREADS);
            interpreter = new Interpreter(modelBuffer, options);

            Tensor inTensor = interpreter.getInputTensor(0);
            int[] inShape = inTensor.shape(); // 典型形状: [1, 112, 112, 3]
            if (inShape.length != 4 || inShape[3] != 3) {
                throw new IllegalStateException("Unsupported input tensor shape length=" + inShape.length);
            }
            inputHeight = inShape[1];
            inputWidth = inShape[2];
            inputDataType = inTensor.dataType();

            Tensor outTensor = interpreter.getOutputTensor(0);
            int[] outShape = outTensor.shape(); // 典型形状: [1, 192] 或 [1, 128]
            embeddingDim = outShape[outShape.length - 1];
            outputDataType = outTensor.dataType();
            if (outputDataType == DataType.UINT8 || outputDataType == DataType.INT8) {
                Tensor.QuantizationParams qp = outTensor.quantizationParams();
                outputScale = qp.getScale();
                outputZeroPoint = qp.getZeroPoint();
            }

            int bytesPerChannel = (inputDataType == DataType.FLOAT32) ? 4 : 1;
            inputBuffer = ByteBuffer.allocateDirect(inputWidth * inputHeight * 3 * bytesPerChannel);
            inputBuffer.order(ByteOrder.nativeOrder());
            pixelBuffer = new int[inputWidth * inputHeight];

            initialized = true;
            initError = "";
            Log.i(TAG, String.format(Locale.US,
                    "Model loaded OK! asset=%s | input=[1,%d,%d,3](%s) | outputDim=%d(%s) | threads=%d",
                    MODEL_ASSET_NAME, inputHeight, inputWidth, inputDataType,
                    embeddingDim, outputDataType, NUM_THREADS));
            return true;
        } catch (Exception e) {
            initError = e.getClass().getSimpleName() + ": " + e.getMessage();
            Log.e(TAG, "Failed to init TFLite model: " + initError, e);
            close();
            return false;
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getEmbeddingDim() {
        return embeddingDim;
    }

    public String getInitError() {
        return initError;
    }

    /**
     * 端到端便捷入口：直接从 Camera2 的 NV21 帧 + ML Kit 人脸框提取 L2 归一化特征向量
     *
     * @param nv21            Camera2 输出的 NV21 字节流（640x480）
     * @param frameWidth      原始帧宽（640）
     * @param frameHeight     原始帧高（480）
     * @param rotationDegrees 与传给 ML Kit InputImage 完全一致的旋转角度
     * @param faceBox         ML Kit 返回的 face.getBoundingBox()（正像坐标系）
     * @return L2 归一化后的特征向量，失败返回 null
     */
    public synchronized float[] extractEmbeddingFromNv21(
            byte[] nv21, int frameWidth, int frameHeight, int rotationDegrees, Rect faceBox) {
        if (!initialized || nv21 == null || faceBox == null) {
            return null;
        }
        long t0 = SystemClock.elapsedRealtime();
        Bitmap upright = null;
        Bitmap cropped = null;
        Bitmap scaled = null;
        try {
            upright = nv21ToUprightBitmap(nv21, frameWidth, frameHeight, rotationDegrees);
            if (upright == null) {
                return null;
            }
            cropped = cropFaceBitmap(upright, faceBox);
            if (cropped == null) {
                return null;
            }
            scaled = Bitmap.createScaledBitmap(cropped, inputWidth, inputHeight, true);
            long t1 = SystemClock.elapsedRealtime();

            float[] emb = runInference(scaled);
            long t2 = SystemClock.elapsedRealtime();

            Log.i(TAG, String.format(Locale.US,
                    "Extract OK | dim=%d | preproc=%dms | infer=%dms | total=%dms | box=[%d,%d,%d,%d]",
                    emb.length, (t1 - t0), (t2 - t1), (t2 - t0),
                    faceBox.left, faceBox.top, faceBox.right, faceBox.bottom));
            return emb;
        } catch (Exception e) {
            Log.e(TAG, "extractEmbeddingFromNv21 error: " + e.getMessage(), e);
            return null;
        } finally {
            if (scaled != null && scaled != cropped) scaled.recycle();
            if (cropped != null && cropped != upright) cropped.recycle();
            if (upright != null) upright.recycle();
        }
    }

    /**
     * 对已缩放到模型输入尺寸的 RGB Bitmap 执行推理并做 L2 归一化
     */
    private float[] runInference(Bitmap scaledFace) {
        scaledFace.getPixels(pixelBuffer, 0, inputWidth, 0, 0, inputWidth, inputHeight);
        inputBuffer.rewind();

        if (inputDataType == DataType.FLOAT32) {
            for (int px : pixelBuffer) {
                float r = (((px >> 16) & 0xFF) - 127.5f) / 128.0f;
                float g = (((px >> 8) & 0xFF) - 127.5f) / 128.0f;
                float b = ((px & 0xFF) - 127.5f) / 128.0f;
                inputBuffer.putFloat(r);
                inputBuffer.putFloat(g);
                inputBuffer.putFloat(b);
            }
        } else {
            for (int px : pixelBuffer) {
                inputBuffer.put((byte) ((px >> 16) & 0xFF));
                inputBuffer.put((byte) ((px >> 8) & 0xFF));
                inputBuffer.put((byte) (px & 0xFF));
            }
        }

        float[] embedding = new float[embeddingDim];
        if (outputDataType == DataType.FLOAT32) {
            float[][] out = new float[1][embeddingDim];
            interpreter.run(inputBuffer, out);
            System.arraycopy(out[0], 0, embedding, 0, embeddingDim);
        } else {
            byte[][] out = new byte[1][embeddingDim];
            interpreter.run(inputBuffer, out);
            for (int i = 0; i < embeddingDim; i++) {
                int q = (outputDataType == DataType.UINT8) ? (out[0][i] & 0xFF) : out[0][i];
                embedding[i] = (q - outputZeroPoint) * outputScale;
            }
        }

        l2Normalize(embedding);
        return embedding;
    }

    /**
     * 将 NV21 转为与 ML Kit 坐标系 100% 对齐的正像 Bitmap
     */
    private Bitmap nv21ToUprightBitmap(byte[] nv21, int width, int height, int rotationDegrees) {
        YuvImage yuvImage = new YuvImage(nv21, ImageFormat.NV21, width, height, null);
        ByteArrayOutputStream baos = new ByteArrayOutputStream(width * height / 2);
        yuvImage.compressToJpeg(new Rect(0, 0, width, height), 90, baos);
        byte[] jpegBytes = baos.toByteArray();
        Bitmap raw = BitmapFactory.decodeByteArray(jpegBytes, 0, jpegBytes.length);
        if (raw == null) {
            return null;
        }
        int normRot = ((rotationDegrees % 360) + 360) % 360;
        if (normRot == 0) {
            return raw;
        }
        Matrix matrix = new Matrix();
        matrix.postRotate(normRot);
        Bitmap rotated = Bitmap.createBitmap(raw, 0, 0, raw.getWidth(), raw.getHeight(), matrix, true);
        if (rotated != raw) {
            raw.recycle();
        }
        return rotated;
    }

    /**
     * 按 ML Kit 人脸框安全裁剪（附带 5% 边缘余量 + 边界防越界钳位）
     */
    private Bitmap cropFaceBitmap(Bitmap upright, Rect box) {
        int imgW = upright.getWidth();
        int imgH = upright.getHeight();
        int padX = Math.round(box.width() * 0.05f);
        int padY = Math.round(box.height() * 0.05f);

        int left = Math.max(0, box.left - padX);
        int top = Math.max(0, box.top - padY);
        int right = Math.min(imgW, box.right + padX);
        int bottom = Math.min(imgH, box.bottom + padY);

        int cropW = right - left;
        int cropH = bottom - top;
        if (cropW < 20 || cropH < 20) {
            Log.w(TAG, "Face crop too small: " + cropW + "x" + cropH);
            return null;
        }
        return Bitmap.createBitmap(upright, left, top, cropW, cropH);
    }

    public static void l2Normalize(float[] vec) {
        double sumSq = 0.0;
        for (float v : vec) {
            sumSq += (double) v * v;
        }
        float norm = (float) Math.sqrt(sumSq);
        if (norm < 1e-10f) {
            return;
        }
        for (int i = 0; i < vec.length; i++) {
            vec[i] /= norm;
        }
    }

    /**
     * 余弦相似度（输入已 L2 归一化，点积即余弦值，范围 [-1, 1]）
     */
    public static float cosineSimilarity(float[] a, float[] b) {
        if (a == null || b == null || a.length != b.length) {
            return -1.0f;
        }
        double dot = 0.0;
        for (int i = 0; i < a.length; i++) {
            dot += (double) a[i] * b[i];
        }
        return (float) dot;
    }

    private MappedByteBuffer loadModelFile(Context context, String assetName) throws IOException {
        try (AssetFileDescriptor afd = context.getAssets().openFd(assetName);
             FileInputStream fis = new FileInputStream(afd.getFileDescriptor())) {
            FileChannel channel = fis.getChannel();
            return channel.map(FileChannel.MapMode.READ_ONLY, afd.getStartOffset(), afd.getDeclaredLength());
        }
    }

    public synchronized void close() {
        if (interpreter != null) {
            interpreter.close();
            interpreter = null;
        }
        initialized = false;
    }
}