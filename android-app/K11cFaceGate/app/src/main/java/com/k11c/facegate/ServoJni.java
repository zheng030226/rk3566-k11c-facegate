package com.k11c.facegate;

public final class ServoJni {
    static {
        System.loadLibrary("k11c_servo_jni");
    }

    private ServoJni() {}

    public static class ServoState {
        public final int enabled;
        public final int angle;
        public final int dutyNs;
        public final int periodNs;

        public ServoState(int enabled, int angle, int dutyNs, int periodNs) {
            this.enabled = enabled;
            this.angle = angle;
            this.dutyNs = dutyNs;
            this.periodNs = periodNs;
        }
    }

    public static native int nativeSetAngle(int angle);
    public static native int nativeDisable();
    public static native int nativeGetState(int[] outState);
    public static native String nativeStrError(int errCode);

    public static String formatError(int ret) {
        if (ret == 0) return "OK";
        return "errno=" + Math.abs(ret) + " (" + nativeStrError(ret) + ")";
    }

    public static ServoState readState(int[] errOut) {
        int[] raw = new int[4];
        int ret = nativeGetState(raw);
        if (errOut != null && errOut.length > 0) {
            errOut[0] = ret;
        }
        if (ret != 0) return null;
        return new ServoState(raw[0], raw[1], raw[2], raw[3]);
    }
}