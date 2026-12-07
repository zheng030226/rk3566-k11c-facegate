#!/bin/bash
set -e

SDK=/home/ecs-user/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402
NDK_CLANG=$(find "$SDK/prebuilts/ndk" -type f -name "aarch64-linux-android*-clang" 2>/dev/null | sort -V | tail -n 1 || true)

if [ -n "$NDK_CLANG" ]; then
    echo "Using Android NDK Clang (Bionic): $NDK_CLANG"
    "$NDK_CLANG" -O2 -Wall -Wextra -o servo_test servo_test.c
elif command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
    echo "Using aarch64-linux-gnu-gcc (-static)"
    aarch64-linux-gnu-gcc -static -O2 -Wall -Wextra -o servo_test servo_test.c
else
    echo "未找到 NDK Clang 或 aarch64-linux-gnu-gcc，请先运行: sudo apt-get install -y gcc-aarch64-linux-gnu"
    exit 1
fi

file servo_test
ls -lh servo_test
