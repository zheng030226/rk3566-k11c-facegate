package com.k11c.facegate;

import android.content.Context;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Day 19：本地离线人脸特征库（持久化到 App 私有目录 k11c_face_db.json）
 * - 线程安全（synchronized）
 * - 原子写盘防断电损坏
 * - 内置 1:N 余弦相似度 Top-1 检索（供 Day 20 自动开闸直接调用）
 */
public class FaceDatabase {
    private static final String TAG = "K11C_FACEDB";
    private static final String DB_FILE_NAME = "k11c_face_db.json";

    public static class FaceRecord {
        public final String name;
        public final float[] embedding;
        public final long createdAtMs;

        public FaceRecord(String name, float[] embedding, long createdAtMs) {
            this.name = name;
            this.embedding = embedding;
            this.createdAtMs = createdAtMs;
        }
    }

    public static class MatchResult {
        public final String name;
        public final float score;
        public final boolean matched;

        public MatchResult(String name, float score, boolean matched) {
            this.name = name;
            this.score = score;
            this.matched = matched;
        }
    }

    private final File dbFile;
    private final File tmpFile;
    private final List<FaceRecord> records = new ArrayList<>();

    public FaceDatabase(Context context) {
        File dir = context.getFilesDir();
        this.dbFile = new File(dir, DB_FILE_NAME);
        this.tmpFile = new File(dir, DB_FILE_NAME + ".tmp");
        loadFromDisk();
    }

    public synchronized int getCount() {
        return records.size();
    }

    public synchronized boolean enrollFace(String name, float[] embedding) {
        if (name == null || name.trim().isEmpty() || embedding == null || embedding.length == 0) {
            return false;
        }
        float[] copy = new float[embedding.length];
        System.arraycopy(embedding, 0, copy, 0, embedding.length);
        FaceRecognizerHelper.l2Normalize(copy);

        records.add(new FaceRecord(name.trim(), copy, System.currentTimeMillis()));
        boolean saved = saveToDisk();
        Log.i(TAG, String.format(Locale.US,
                "Enrolled face: name=%s | dim=%d | total=%d | saved=%b",
                name.trim(), copy.length, records.size(), saved));
        return saved;
    }

    public synchronized boolean clearAll() {
        records.clear();
        boolean saved = saveToDisk();
        Log.i(TAG, "Cleared face database! saved=" + saved);
        return saved;
    }

    /**
     * 1:N 余弦相似度检索，返回最高分记录
     */
    public synchronized MatchResult findBestMatch(float[] queryEmbedding, float threshold) {
        if (queryEmbedding == null || records.isEmpty()) {
            return new MatchResult("未录入", 0.0f, false);
        }
        String bestName = "陌生人";
        float bestScore = -1.0f;
        for (FaceRecord r : records) {
            if (r.embedding.length != queryEmbedding.length) {
                continue;
            }
            float score = FaceRecognizerHelper.cosineSimilarity(queryEmbedding, r.embedding);
            if (score > bestScore) {
                bestScore = score;
                bestName = r.name;
            }
        }
        boolean matched = bestScore >= threshold;
        return new MatchResult(matched ? bestName : "陌生人", bestScore, matched);
    }

    private synchronized void loadFromDisk() {
        records.clear();
        if (!dbFile.exists()) {
            Log.i(TAG, "No existing face db at " + dbFile.getAbsolutePath());
            return;
        }
        try (FileInputStream fis = new FileInputStream(dbFile);
             BufferedReader br = new BufferedReader(new InputStreamReader(fis, StandardCharsets.UTF_8))) {
            StringBuilder sb = new StringBuilder();
            String line;
            while ((line = br.readLine()) != null) {
                sb.append(line);
            }
            JSONArray root = new JSONArray(sb.toString());
            for (int i = 0; i < root.length(); i++) {
                JSONObject obj = root.getJSONObject(i);
                String name = obj.getString("name");
                long ts = obj.optLong("ts", 0L);
                JSONArray embArr = obj.getJSONArray("emb");
                float[] emb = new float[embArr.length()];
                for (int j = 0; j < embArr.length(); j++) {
                    emb[j] = (float) embArr.getDouble(j);
                }
                records.add(new FaceRecord(name, emb, ts));
            }
            Log.i(TAG, "Loaded " + records.size() + " face(s) from " + dbFile.getAbsolutePath());
        } catch (Exception e) {
            Log.e(TAG, "Failed to load face db: " + e.getMessage(), e);
        }
    }

    private synchronized boolean saveToDisk() {
        try {
            JSONArray root = new JSONArray();
            for (FaceRecord r : records) {
                JSONObject obj = new JSONObject();
                obj.put("name", r.name);
                obj.put("ts", r.createdAtMs);
                JSONArray embArr = new JSONArray();
                for (float v : r.embedding) {
                    embArr.put((double) v);
                }
                obj.put("emb", embArr);
                root.put(obj);
            }
            byte[] bytes = root.toString().getBytes(StandardCharsets.UTF_8);
            try (FileOutputStream fos = new FileOutputStream(tmpFile)) {
                fos.write(bytes);
                fos.getFD().sync(); // 刷盘落稳，防止断电丢数据
            }
            if (dbFile.exists() && !dbFile.delete()) {
                Log.w(TAG, "Could not delete old dbFile before rename");
            }
            return tmpFile.renameTo(dbFile);
        } catch (Exception e) {
            Log.e(TAG, "Failed to save face db: " + e.getMessage(), e);
            return false;
        }
    }
}