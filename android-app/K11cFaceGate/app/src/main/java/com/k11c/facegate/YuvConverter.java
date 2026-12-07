package com.k11c.facegate;

import android.media.Image;

import java.nio.ByteBuffer;

/**
 * 线程内复用的 YUV_420_888 -> NV21 (V在前 U在后) 转换器
 * 兼容 RK3566 ISP 的 rowStride 内存对齐填充与 NV12/I420 底层排布，避免每帧 GC。
 */
public class YuvConverter {

    private byte[] nv21Buffer;
    private byte[] vRowBuffer;
    private byte[] uRowBuffer;
    private int lastAvgLuma = 0;

    public byte[] yuv420ToNv21(Image image) {
        final int width = image.getWidth();
        final int height = image.getHeight();
        final int ySize = width * height;
        final int nv21Size = ySize * 3 / 2;

        if (nv21Buffer == null || nv21Buffer.length != nv21Size) {
            nv21Buffer = new byte[nv21Size];
        }

        Image.Plane[] planes = image.getPlanes();
        ByteBuffer yBuf = planes[0].getBuffer();
        ByteBuffer uBuf = planes[1].getBuffer();
        ByteBuffer vBuf = planes[2].getBuffer();

        int yRowStride = planes[0].getRowStride();
        int yPixelStride = planes[0].getPixelStride();
        int uRowStride = planes[1].getRowStride();
        int uPixelStride = planes[1].getPixelStride();
        int vRowStride = planes[2].getRowStride();
        int vPixelStride = planes[2].getPixelStride();

        // 1. 拷贝 Y 亮度平面
        yBuf.rewind();
        if (yPixelStride == 1 && yRowStride == width) {
            yBuf.get(nv21Buffer, 0, ySize);
        } else {
            int pos = 0;
            for (int row = 0; row < height; row++) {
                int rowOffset = row * yRowStride;
                if (yPixelStride == 1) {
                    yBuf.position(rowOffset);
                    yBuf.get(nv21Buffer, pos, width);
                    pos += width;
                } else {
                    for (int col = 0; col < width; col++) {
                        nv21Buffer[pos++] = yBuf.get(rowOffset + col * yPixelStride);
                    }
                }
            }
        }

        // 采样计算平均亮度 (0~255)，用于验证帧数据真实有效（遮住镜头数值应明显下降）
        long lumaSum = 0;
        int sampleCount = 0;
        for (int i = 0; i < ySize; i += 32) {
            lumaSum += (nv21Buffer[i] & 0xFF);
            sampleCount++;
        }
        lastAvgLuma = sampleCount > 0 ? (int) (lumaSum / sampleCount) : 0;

        // 2. 交错拷贝 UV 平面为 NV21 格式 (V, U, V, U...)
        final int uvWidth = width / 2;
        final int uvHeight = height / 2;
        final int vRowBytes = (uvWidth - 1) * vPixelStride + 1;
        final int uRowBytes = (uvWidth - 1) * uPixelStride + 1;

        if (vRowBuffer == null || vRowBuffer.length < vRowBytes) {
            vRowBuffer = new byte[vRowBytes];
        }
        if (uRowBuffer == null || uRowBuffer.length < uRowBytes) {
            uRowBuffer = new byte[uRowBytes];
        }

        vBuf.rewind();
        uBuf.rewind();
        int vLimit = vBuf.limit();
        int uLimit = uBuf.limit();
        int pos = ySize;

        for (int row = 0; row < uvHeight; row++) {
            int vOffset = row * vRowStride;
            int uOffset = row * uRowStride;
            if (vOffset + vRowBytes > vLimit || uOffset + uRowBytes > uLimit) {
                break;
            }
            vBuf.position(vOffset);
            vBuf.get(vRowBuffer, 0, vRowBytes);
            uBuf.position(uOffset);
            uBuf.get(uRowBuffer, 0, uRowBytes);

            for (int col = 0; col < uvWidth; col++) {
                nv21Buffer[pos++] = vRowBuffer[col * vPixelStride]; // V 在前
                nv21Buffer[pos++] = uRowBuffer[col * uPixelStride]; // U 在后
            }
        }

        return nv21Buffer;
    }

    public int getLastAvgLuma() {
        return lastAvgLuma;
    }
}