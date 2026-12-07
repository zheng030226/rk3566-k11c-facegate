#include <jni.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <string.h>
#include <android/log.h>

#include "k11c_servo_uapi.h"

#define LOG_TAG "K11C_SERVO_JNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static const char *SERVO_DEV_PATH = "/dev/k11c_servo";

static int open_servo_dev() {
    int fd = open(SERVO_DEV_PATH, O_RDWR);
    if (fd < 0) {
        int err = errno;
        LOGE("open(%s) failed: errno=%d (%s)", SERVO_DEV_PATH, err, strerror(err));
        return -err;
    }
    return fd;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_k11c_facegate_ServoJni_nativeSetAngle(JNIEnv * /*env*/, jclass /*clazz*/, jint angle) {
    int fd = open_servo_dev();
    if (fd < 0) return fd;

    int val = static_cast<int>(angle);
    int ret = ioctl(fd, K11C_SERVO_SET_ANGLE, &val);
    int err = (ret < 0) ? -errno : 0;
    close(fd);

    if (err < 0) {
        LOGE("K11C_SERVO_SET_ANGLE(%d) failed: errno=%d (%s)", val, -err, strerror(-err));
    } else {
        LOGI("K11C_SERVO_SET_ANGLE(%d) OK", val);
    }
    return err;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_k11c_facegate_ServoJni_nativeDisable(JNIEnv * /*env*/, jclass /*clazz*/) {
    int fd = open_servo_dev();
    if (fd < 0) return fd;

    int ret = ioctl(fd, K11C_SERVO_DISABLE);
    int err = (ret < 0) ? -errno : 0;
    close(fd);

    if (err < 0) {
        LOGE("K11C_SERVO_DISABLE failed: errno=%d (%s)", -err, strerror(-err));
    } else {
        LOGI("K11C_SERVO_DISABLE OK");
    }
    return err;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_k11c_facegate_ServoJni_nativeGetState(JNIEnv *env, jclass /*clazz*/, jintArray outState) {
    if (outState == nullptr || env->GetArrayLength(outState) < 4) {
        return -EINVAL;
    }

    int fd = open_servo_dev();
    if (fd < 0) return fd;

    struct k11c_servo_state st;
    memset(&st, 0, sizeof(st));
    int ret = ioctl(fd, K11C_SERVO_GET_STATE, &st);
    int err = (ret < 0) ? -errno : 0;
    close(fd);

    if (err < 0) {
        LOGE("K11C_SERVO_GET_STATE failed: errno=%d (%s)", -err, strerror(-err));
        return err;
    }

    jint buf[4];
    buf[0] = static_cast<jint>(st.enabled);
    buf[1] = static_cast<jint>(st.angle);
    buf[2] = static_cast<jint>(st.duty_ns);
    buf[3] = static_cast<jint>(st.period_ns);
    env->SetIntArrayRegion(outState, 0, 4, buf);

    LOGI("GET_STATE: enabled=%d angle=%d duty=%u period=%u",
         st.enabled, st.angle, st.duty_ns, st.period_ns);
    return 0;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_k11c_facegate_ServoJni_nativeStrError(JNIEnv *env, jclass /*clazz*/, jint errCode) {
    int e = (errCode < 0) ? -errCode : errCode;
    return env->NewStringUTF(strerror(e));
}