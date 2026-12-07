@echo off
title K11C FaceGate One-Click Recovery
echo ============================================
echo   K11C FaceGate Drivers & App Recovery
echo ============================================
echo [1/6] Waiting for K11C ADB device...
adb wait-for-device

echo [2/6] Temporarily setting Permissive for insmod...
adb shell "su 0 setenforce 0"

echo [3/6] Loading k11c_servo.ko and k11c_pir_screen_platform.ko...
adb shell "su 0 insmod /data/local/tmp/k11c_servo.ko 2>/dev/null; true"
adb shell "su 0 insmod /data/local/tmp/k11c_pir_screen_platform.ko 2>/dev/null; true"

echo [4/6] Enabling SELinux Enforcing and stayon...
adb shell "su 0 setenforce 1"
adb shell "su 0 svc power stayon true"

echo [5/6] Launching K11cFaceGate App...
adb shell "am start -n com.k11c.facegate/.MainActivity"

echo [6/6] Verification:
adb shell "su 0 lsmod | grep k11c"
adb shell "su 0 ls -lZ /dev/k11c_servo"
adb shell "su 0 getenforce"

echo ============================================
echo   Recovery Complete! Press any key to close.
echo ============================================
pause >nul
