package com.k11c.facegate;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.util.AttributeSet;
import android.view.View;

import androidx.annotation.Nullable;

import java.util.ArrayList;
import java.util.List;

/**
 * 叠加在 TextureView 上方的透明人脸框绘制层
 * 自动将 640x480 NV21 算法坐标映射到 5 寸屏等比缩放+旋转后的显示坐标
 */
public class FaceRectView extends View {

    public static class DrawItem {
        public final Rect rect;
        public final String label;
        public final int color;

        public DrawItem(Rect rect, String label, int color) {
            this.rect = rect;
            this.label = label;
            this.color = color;
        }
    }

    private final Paint boxPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textBgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final List<DrawItem> items = new ArrayList<>();

    private int frameW = 640;
    private int frameH = 480;
    private int rotationDeg = 180; // 默认对齐 K11C OV5647 180° 正像

    public FaceRectView(Context context) {
        super(context);
        initPaint();
    }

    public FaceRectView(Context context, @Nullable AttributeSet attrs) {
        super(context, attrs);
        initPaint();
    }

    private void initPaint() {
        boxPaint.setStyle(Paint.Style.STROKE);
        boxPaint.setStrokeWidth(5f);

        textPaint.setColor(Color.WHITE);
        textPaint.setTextSize(32f);

        textBgPaint.setStyle(Paint.Style.FILL);
        textBgPaint.setColor(0xAA000000);
    }

    public void updateFaces(List<DrawItem> newItems, int frameW, int frameH, int rotationDeg) {
        synchronized (items) {
            items.clear();
            if (newItems != null) {
                items.addAll(newItems);
            }
            this.frameW = frameW;
            this.frameH = frameH;
            this.rotationDeg = ((rotationDeg % 360) + 360) % 360;
        }
        postInvalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int viewW = getWidth();
        int viewH = getHeight();
        if (viewW <= 0 || viewH <= 0 || frameW <= 0 || frameH <= 0) return;

        synchronized (items) {
            if (items.isEmpty()) return;

            boolean swapped = (rotationDeg == 90 || rotationDeg == 270);
            float contentW = swapped ? frameH : frameW;
            float contentH = swapped ? frameW : frameH;
            float scale = Math.min(viewW / contentW, viewH / contentH);
            float offsetX = (viewW - contentW * scale) / 2f;
            float offsetY = (viewH - contentH * scale) / 2f;

            for (DrawItem item : items) {
                RectF mapped = mapRect(item.rect, scale, offsetX, offsetY);
                boxPaint.setColor(item.color);
                canvas.drawRect(mapped, boxPaint);

                if (item.label != null && !item.label.isEmpty()) {
                    float textW = textPaint.measureText(item.label);
                    float textY = Math.max(40f, mapped.top - 10f);
                    canvas.drawRect(mapped.left, textY - 34f, mapped.left + textW + 16f, textY + 8f, textBgPaint);
                    canvas.drawText(item.label, mapped.left + 8f, textY, textPaint);
                }
            }
        }
    }

    private RectF mapRect(Rect r, float scale, float ox, float oy) {
        float l, t, ri, b;
        switch (rotationDeg) {
            case 180:
                l = ox + (frameW - r.right) * scale;
                t = oy + (frameH - r.bottom) * scale;
                ri = ox + (frameW - r.left) * scale;
                b = oy + (frameH - r.top) * scale;
                break;
            case 90:
                l = ox + (frameH - r.bottom) * scale;
                t = oy + r.left * scale;
                ri = ox + (frameH - r.top) * scale;
                b = oy + r.right * scale;
                break;
            case 270:
                l = ox + r.top * scale;
                t = oy + (frameW - r.right) * scale;
                ri = ox + r.bottom * scale;
                b = oy + (frameW - r.left) * scale;
                break;
            default: // 0°
                l = ox + r.left * scale;
                t = oy + r.top * scale;
                ri = ox + r.right * scale;
                b = oy + r.bottom * scale;
                break;
        }
        return new RectF(l, t, ri, b);
    }
}