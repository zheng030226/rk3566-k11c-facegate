#!/bin/bash
set -e

SDK=/home/ecs-user/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402
KDIR=$SDK/kernel-5.10

# 自动定位 SDK 内置的 Android Clang 路径（与 ./build.sh -CK 保持一致）
CLANG_DIR=$(ls -d $SDK/prebuilts/clang/host/linux-x86/clang-r* | sort | tail -n 1)
export PATH="$CLANG_DIR/bin:$PATH"

echo "Using KDIR : $KDIR"
echo "Using CLANG: $CLANG_DIR/bin/clang"

if [ "$1" = "clean" ]; then
    make KDIR=$KDIR ARCH=arm64 LLVM=1 LLVM_IAS=1 clean
    exit 0
fi

make KDIR=$KDIR ARCH=arm64 LLVM=1 LLVM_IAS=1 -j$(nproc)
ls -lh *.ko
