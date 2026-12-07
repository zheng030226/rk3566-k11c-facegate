# RK3566 (KICKPI K11C) 智能人脸识别门禁全栈系统

基于 **RK3566（KICKPI K11C）+ Android 13（Linux 5.10.157）** 独立打造的端到端离线智能人脸门禁系统，覆盖 **BSP 设备树与外设调优、Linux 内核字符/平台驱动、Android DAC/MAC 安全权限（SELinux Enforcing）、端侧离线 AI 推理（ML Kit + TFLite MobileFaceNet）、Non-A/B 动态分区全量/差分 OTA 远程升级及连续压测闭环**。

---

## 1. 系统全栈架构

| 层级 | 核心模块与技术栈 | 关键实现 |
| :--- | :--- | :--- |
| **硬件外设层** | 5 寸 MIPI LCD、敦泰电容触摸（I2C-2）、OV5647（MIPI CSI）、HC-SR501 红外、SG90 180° 舵机 | 红外接 Pin 8（`gpio3c6`）；舵机信号接 Pin 10（`gpio3c7`，3.3 V），外置独立 5 V/2 A 供电并与 Pin 29 三线共地 |
| **Linux 5.10 内核与 BSP 层** | DTS 设备树、DRM/KMS、V4L2、`platform_driver`、`gpiod`、`hrtimer`、UAPI | 释放 `gpio3c6`/`gpio3c7`；红外中断自动灭屏驱动（`sysfs` 动态调参 + `workqueue` 防休眠 Oops）；舵机高精度 `hrtimer` 软件 PWM 驱动 |
| **安全与权限层** | `ueventd.rockchip.rc`（DAC）+ Vendor SELinux（MAC） | `/dev/k11c_servo` 固化为 `0666 system:system u:object_r:k11c_servo_device:s0`，`Enforcing` 模式下第三方 App 零 `avc: denied` |
| **Android 应用与端侧 AI 层** | JNI/NDK（C++）、Camera2/NV21、离线 ML Kit、TFLite 2.17.0 MobileFaceNet（192 维） | 640x480 自动 180° 正像预览；眨眼活体（1.5 s TTL 宽限）+ 本地 1:N 余弦比对（阈值 0.72）；命中 2 ms 触发 JNI 开闸 3 s 后自动复位泄力 + 6 s 防抖冷却 |
| **远程 OTA 与运维层** | Non-A/B 动态分区、`uncrypt`（FBE）、`.NET HttpListener`、`toybox nc` | 支持局域网 HTTP 拉取、SHA-256 校验、Recovery 签名验证与块级差分升级；人脸库零丢失 |

---

## 2. 核心量化指标与验收成果

| 工程维度 | 核心量化指标 | 验收结论 |
| :--- | :--- | :--- |
| **I2C 触摸调优（ftrace + Perfetto）** | I2C-2 由 40 kHz 恢复至 400 kHz，单次读坐标耗时 **5.60 ms → 0.68 ms（降幅 87.9%，提速 8.2x）**，总线峰值负载 **74.6% → 9.1%** | 已归档 `benchmarks/ftrace_i2c_*.txt` |
| **端侧离线视觉与 AI 推理** | OV5647 预览 ~15.6 FPS；ML Kit 单脸检测 **60–81 ms**；MobileFaceNet `mmap` 加载 **65 ms**、特征提取 **165–186 ms**；JNI 开闸响应 **2 ms** | 100% 离线免联网，陌生人（0.121–0.468）红框拦截 |
| **远程全量 / 差分 OTA 升级** | `v1.0` 全量包 **701 MB** → `v1.0 -> v1.1` 差分包 **12 MB（体积直降 98.34%，缩减 60.2x）**；升级至纯净分区 `TQ3C.K11C.V1.1` | 清除 OverlayFS 后人脸库 SHA-256 零丢失 |
| **Day 27 全链路稳定性压测** | `Enforcing` 模式连续 511 s 复合压测：SoC 峰值 **65.6 °C**（低于 75 °C 红线）、CPU 稳锁 **1800 MHz**、热态 PSS **99.9–105.3 MB**、Open FDs 稳态 **150–154**、SWAP **0 KB** | Kernel Oops **0**、App FATAL/ANR **0**、自定义外设 AVC **0**、PIR IRQ 实增 **+108** |

---

## 3. 仓库目录结构

* `bsp/`：RK3566 设备树改动文件、DAC/MAC 权限源码、`device.mk`、`build_id.mk` 及 `.diff` 补丁
* `drivers/`：Day 8–15 独立 `.ko` 内核驱动演进源码（字符设备模板、红外自动灭屏、舵机 `hrtimer` 驱动、UAPI 头文件与 C 测试程序）
* `android-app/K11cFaceGate/`：完整 Android Studio 门禁工程源码（含 JNI、Camera2、ML Kit、MobileFaceNet 模型与持久化人脸库）
* `ota-tools/`：零依赖 PowerShell HTTP 服务端、板端 `k11c_ota_client.sh`、清单与 SHA-256 基准
* `scripts/`：Windows 桌面一键恢复脚本 `K11C_Recover.bat` 与全链路压测遥测脚本 `run_stress_monitor.ps1`
* `benchmarks/`：I2C `ftrace` 日志、红外功耗日志、性能基线及 Day 27 压测报告与 CSV 曲线
* `docs/`：项目阶段进展状态板与排障记录
