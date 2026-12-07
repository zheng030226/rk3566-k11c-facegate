# RK3566（KICKPI K11C）智能人脸识别门禁项目状态版（Day 1–18）

**最后更新日期**：2026-12-06  
**当前总体进度**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8–14 红外/舵机驱动与 SELinux）✅ | Phase 4 前半程（Day 15–18 App/JNI/Camera2/离线人脸检测与活体）✅**  
**下一站目标**：**Day 19–21 —— 接入 TensorFlow Lite MobileFaceNet，实现人脸特征录入、本地 1:N 余弦相似度比对与刷脸自动触发舵机开闸闭环**

---

## 一、全局进度看板（30 天全栈冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论与量化指标 |
| :--- | :--- | :---: | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 编译环境、Android 13 全编烧录、1 分钟单编内核闭环、5 寸 MIPI 屏点亮 | ✅ 已完成 | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编 + `boot` 分区（`0x0000c800`）单刷；屏显/背光/触摸基线通过 |
| **Day 1–2（Phase 2）** | 5 寸 MIPI DSI 屏参设备树拆解、时序核算与 $55\text{ Hz}$ 屏参微调单编验证 | ✅ 已完成 | 吃透 DRM/KMS + PWM 背光；实测 `vp1` 像素时钟改至 $58360\text{ kHz}$（$55.00\text{ Hz}$）经 `dri/0/summary` 验证生效 |
| **Day 3–4（Phase 2）** | 敦泰电容触摸屏 I2C 降频复现卡顿、`ftrace` + Perfetto 全链路量化调优 | ✅ 已完成 | $40\text{ kHz} \to 400\text{ kHz}$ 单次读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\times$）**，总线峰值负载 **$74.6\% \to 9.1\%$** |
| **Day 5–7（Phase 2）** | OV5647 MIPI CSI 摄像头点亮、V4L2 底层抓图、曝光手调与 3 份核心源码拆解 | ✅ 已完成 | `media-ctl` 链路完整；`v4l2-ctl` 抓取 $1280\times 960$ NV12 出图；手调 subdev 曝光提亮成功；摸清 30-Pin 引脚冲突 |
| **Day 8（Phase 3）** | 独立 `.ko` 内核模块 2 秒交叉编译模板（Android Clang）与热加载闭环 | ✅ 已完成 | 编出 ARM64 `k11c_demo.ko`，实测 `insmod` → `/dev/k11c_demo` 读写 → `rmmod` 全生命周期无报错 |
| **Day 9–11（Phase 3）** | HC-SR501 红外中断自动灭屏驱动、DTS + `platform_driver` + `gpiod` 升级与温态/PWM 停振对照 | ✅ 已完成 | 有人秒亮、无人超时自动灭屏无 Oops；固化 `boot_day10_pir_dts.img` 释放 `gpio3c6`；硬件 PWM 背光归零停振验证通过 |
| **Day 12–13（Phase 3）** | SG90 舵机驱动（`k11c_servo.ko`）、UAPI 协议解耦与用户态 C 语言 `ioctl` 测试程序 `servo_test` | ✅ 已完成 | 跑通 `selftest`（8/8 PASSED）与 `gate 3` 完整开合时序；排查并定性旧舵机烧毁，补购 $180^\circ$ SG90 舵机 |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）与 SELinux 策略（MAC）打通 Android App 访问 `/dev/k11c_servo` 权限 | ✅ 已完成 | 节点自动获权 `0666 system:system u:object_r:k11c_servo_device:s0`；`Enforcing` 模式下非 root 进程零 `avc: denied` |
| **Day 15（Phase 4）** | Windows 本地 Android Studio Native C++ 工程、JNI 桥接与**物理舵机 $3.3\text{ V}$ `hrtimer` 排雷升级** | ✅ 已完成 | 攻克 Pin 28 $1.8\text{ V}$ 逻辑电平不足问题，切换 Pin 10（`gpio3c7` $3.3\text{ V}$）+ `hrtimer` 驱动；`untrusted_app` 连续 3 轮 3 秒物理开闸闭环零 `avc` |
| **Day 16–17（Phase 4）** | Camera2 API 接入 OV5647 实时预览、NV21 转换管道与 $180^\circ$ 正像固化 | ✅ 已完成 | 5 寸屏稳定预览 OV5647（$640\times 480$，约 $15.6\text{ FPS}$），固化 `extraRotation = 180°` 自动正像，稳定输出 NV21 字节流 |
| **Day 18（Phase 4）** | 人脸检测与活体引擎集成：**虹软 V3.0 `code=90122` 排障 → 切换离线 ML Kit + 眨眼活体** | ✅ 已完成 | 定位虹软 V3.0 不支持 Android 13 后果断切换离线打包版 ML Kit；实测单脸耗时 $69\text{–}81\text{ ms}$，多人脸追踪与眨眼活体通过 |
| **Day 19–21（Phase 4）** | 集成 TFLite MobileFaceNet（$4\text{ MB}$）、本地人脸库录入、1:N 余弦相似度比对与刷脸自动开闸 | 🔜 **下一步** | 云端全程停机零算力费；实现“活体通过 + 1:N 匹配 → 自动驱动 Pin 10 舵机开闸 3 秒并防抖冷却” |
| **Day 22–30（Phase 5–6）** | 全量/差分 OTA 打包、HTTP 升级服务部署、全链路 20 次压测、项目归档与释放云端资源 | ⏳ 待开始 | 完成远程重启升级与端到端稳定性压测，最终释放阿里云 ECS 与 500G 云盘停止全部计费 |

---

## 二、分阶段核心成果与关键排障复盘（Day 1–18）

### 1. Phase 1–2（Day 1–7）：系统编译基线与三大外设驱动调优
* **显示与背光（Day 1–2）**：拆解 `rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`，核算时序 $H_{\text{total}} = 799$、$V_{\text{total}} = 1328$、原生时钟 $64\text{ MHz}$（$60.32\text{ Hz}$）；完成 $55.00\text{ Hz}$ 微调单编与恢复，掌握 DRM/KMS 与 $40\text{ kHz}$ PWM 背光链路。
* **触摸 I2C 量化调优（Day 3–4）**：在 `i2c-2` 上人为降频至 $40\text{ kHz}$ 复现跟手性差，结合 `ftrace` 与 Perfetto 定位到 `irq/112-fts_ts` 单次读坐标耗时 $5.60\text{ ms}$；恢复 $400\text{ kHz}$ 后降至 $0.68\text{ ms}$（降幅 $87.9\%$，提速 $8.2\times$），并分析了内核 `.N..` 抢占标记与线程跨核迁移现象。
* **MIPI 摄像头 OV5647（Day 5–7）**：点亮 `m00_b_ov5647 2-0036`（与触摸 `2-0038` 共用 `i2c-2` 无冲突），通过 `media-ctl` 验通 Sensor → D-PHY → CSI2 → RKISP 拓扑，用 `v4l2-ctl` 抓取 $1280\times 960$ NV12 图像并手动调节 subdev 曝光寄存器提亮；精读 `ov5647.c` 与 `rk3566-kickpi-extend-30pin.dtsi`，提前锁定 `&leds` 占用的 12 路 GPIO。

### 2. Phase 3（Day 8–14）：自研内核驱动与 Android 双层权限体系
* **`.ko` 极速编译模板（Day 8）**：在云端 `~/work/k11c_drivers/day8_chardev` 复用 SDK 内置 `clang-r450784d`（`ARCH=arm64 LLVM=1 LLVM_IAS=1`），实现 2 秒编出 ARM64 模块；固化 Makefile 真实 Tab 缩进与 PowerShell “外双内单”引号规范。
* **HC-SR501 红外中断自动灭屏（Day 9–11）**：
  * 从实验版演进为量产级 **DTS + `platform_driver` + `gpiod` + 零全局变量** 架构（`k11c_pir_screen_platform.ko`），通过 `spin_lock_irqsave` 保护共享状态、`timer_list` 维护无人倒计时、`workqueue` 将背光控制安全卸载至进程上下文（防原子上下文休眠 Oops），并暴露 `sysfs` 动态调节 `timeout_sec`。
  * 在 `rk3566-kickpi-extend-30pin.dtsi` 中注释 `&leds` 下的 `gpio3c6`（Pin 8），单编刷入 `boot_day10_pir_dts.img`，完成亮灭屏背光 PWM 归零停振与温态对照归档（`day11_power_log.txt`）。
* **舵机驱动与用户态 `ioctl`（Day 12–13）**：抽离三方共用协议头文件 `k11c_servo_uapi.h`（魔数 `'S'`，定义 `SET_ANGLE`、`GET_STATE`、`DISABLE`、`SET_DUTY_NS`），编写 `k11c_servo.ko` 与 ARM64 静态/Bionic 测试程序 `servo_test`，达成 `selftest` 8/8 通过。
* **DAC + MAC 双层权限打通（Day 14）**：
  * 修改 `device/rockchip/common/rootdir/ueventd.rockchip.rc`，赋予 `/dev/k11c_servo` 权限 `0666 system system`。
  * 在 `device/rockchip/common/sepolicy/vendor/` 声明 `type k11c_servo_device, dev_type, mlstrustedobject;`（跨越 App 沙箱 MLS 隔离），绑定 `file_contexts` 并在 `k11c_servo.te` 放行 `untrusted_app_all` / `priv_app` / `system_app` / `shell` 最小 `chr_file` 权限。
  * 通过 `adb remount`（OverlayFS）热替换 4 份策略文件，在 `Enforcing` 模式下验收零 `avc: denied`。

### 3. Phase 4 前半程（Day 15–18）：门禁 App、硬件排雷与离线人脸活体
* **Day 15：Native C++ 工程、JNI 桥接与物理舵机 $3.3\text{ V}$ `hrtimer` 升级**
  * **工程基线**：Windows 本地 Android Studio 搭建 `K11cFaceGate`（包名 `com.k11c.facegate`，`minSdk=26`，`targetSdk=33`，锁定 `arm64-v8a`），`servo_jni.cpp` 直接复用 `k11c_servo_uapi.h` 发起 `open → ioctl → close` 短连接调用，配合后台单线程池与 `AtomicBoolean` 防重入锁。
  * **关键 Bug 排障（新 $180^\circ$ SG90 舵机纹丝不动）**：排查确认 Pin 28（`PWM7_IR`）虽波形正常但属于 $1.8\text{ V}$ 逻辑电压域，无法触发部分 SG90 舵机内部比较器高电平阈值。果断将舵机信号线改接至 **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$ 电压域）**，并在驱动层升级为 **Linux 高精度定时器 `hrtimer` 软件 PWM 驱动**（$20\text{ ms}$ 周期，$0.5\text{–}2.5\text{ ms}$ 精确脉宽）。
  * **实机验收**：在 `Enforcing` 模式下由真实第三方 App（`u:r:untrusted_app`）连续完成 3 轮 $0^\circ \to 90^\circ$（保持 $3.005\text{–}3.008\text{ s}$）$\to 0^\circ \to \text{DISABLE}$ 物理开闸闭环，摆臂干脆利落、停振静音，日志零 `avc: denied`。
* **Day 16–17：OV5647 Camera2 实时预览与 NV21 管道**
  * 新增 `Camera2Helper.java` 与 `YuvConverter.java`，在 5 寸竖屏 `TextureView` 拉起 OV5647 实时预览（$640\times 480$，约 $15.6\text{ FPS}$），同步通过 `ImageReader` 转换输出标准 NV21 字节流，并将 `extraRotation = 180°` 固化为默认正像补偿。
* **Day 18：人脸检测与活体引擎（虹软 V3.0 排障 → 切换离线 ML Kit）**
  * **关键 Bug 排障（虹软 `activeOnline code=90122`）**：导入虹软 V3.0 `.jar` 与 `arm64-v8a/*.so` 并编通后，实测板端 `ping free.as.arcsoftai.com` 仅 $8.8\text{ ms}$ 零丢包、系统时间准确、密钥核对无误，但激活持续报 `90122`（`MERR_ASF_VERSION_NOT_SUPPORT`）。最终定位为 **虹软 V3.0 免费版硬性限制系统版本为 Android 4.4–10，拒绝在 K11C 的 Android 13（API 33）上激活**。
  * **架构切换与落地**：清理虹软残留，切换为 **Google ML Kit Face Detection 离线打包版（`com.google.mlkit:face-detection:16.1.7`）**——模型内置进 APK、100% 离线免激活、无 GMS 依赖、原生兼容 Android 13。编写 `MlKitFaceHelper.java`（眨眼动作活体状态机：睁眼 $\ge 0.60 \to$ 闭眼 $\le 0.40 \to$ 睁眼 $\ge 0.60$）与 `FaceRectView.java`（透明人脸框叠加层）。
  * **实机验收**：`K11C_MLKIT` 日志实测单人脸推理耗时 **$69\text{–}81\text{ ms}$（均值约 $74\text{ ms}$）**，多人脸并发追踪（`faces=2`）耗时 $113\text{–}160\text{ ms}$，精准捕获眨眼事件并输出 `alive=true`。同时捕获到“单帧漏检导致 `trackId` 活体状态过早重置”的边缘现象，已列入 Day 19 优化项（增加 $1.5\text{ s}$ TTL 宽限期）。

---

## 三、当前硬件接线、系统状态与资产索引

### 1. 板端硬件接线基线（K11C 30-Pin 排针）
* **HC-SR501 红外模块**：VCC → Pin 4（$5\text{ V}$）、GND → Pin 6、OUT → **Pin 8（`gpio3c6` / `gpio-118`）**。
* **SG90 $180^\circ$ 舵机**：红线 → 外置独立 $5\text{ V}/2\text{ A}$ 电源正极（严禁接主板）；棕线 + 外置 $5\text{ V}$ 负极 + **K11C Pin 29（GND）** 在面包板三线共地；橙/黄信号线 → **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$ `hrtimer` PWM）**。
* **其余外设**：5 寸 MIPI 屏（30-Pin FPC）、OV5647 摄像头（22-Pin MIPI CSI）、12V/2A DC 供电、Type-C ADB 线、网线/Wi-Fi 均就位。

### 2. 开发板重启后快速恢复舵机口令
由于当前 `boot.img` 的 `&leds` 仍占用 `gpio3c7`（待 Phase 5 打 OTA 时统一在 DTS 注释固化），板子重启后执行以下两行即可恢复舵机能力：
```powershell
adb shell "su 0 sh -c 'echo leds > /sys/bus/platform/drivers/leds-gpio/unbind 2>/dev/null; true'"
adb shell "su 0 insmod /data/local/tmp/k11c_servo.ko"
```

### 3. 本地与云端关键资产目录
* **阿里云 ECS（`ecs-user@106.14.146.61`）**：当前处于 **节省停机模式（零算力费）**；SDK 位于 `~/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402`，独立驱动工作区 `~/work/k11c_drivers/`。
* **Windows 固件与日志归档（`D:\k11c_firmware\`）**：包含 `boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`、`ftrace_i2c_*.txt`、`touch_*.pftrace`、`ov5647_*.nv12`、`day6_src/`、`day11_power_log.txt`、`day13/`（`servo_test`、`k11c_servo_uapi.h`）、`day14/`（4 份 SELinux/ueventd 产物）、`day15_servo_3v3/k11c_servo.ko`。
* **Windows Android App 工程（`D:\k11c_app\K11cFaceGate\`）**：核心代码包含 `servo_jni.cpp`、`k11c_servo_uapi.h`、`ServoJni.java`、`Camera2Helper.java`、`YuvConverter.java`、`MlKitFaceHelper.java`、`FaceRectView.java`、`MainActivity.java`。

---

## 四、下一步行动清单（Day 19–21：Phase 4 离线刷脸开闸大闭环）

1. **集成 TensorFlow Lite + MobileFaceNet（Day 19 上半场）**：在 `app/build.gradle.kts` 引入 TFLite 依赖，将约 $4\text{ MB}$ 离线 `mobilefacenet.tflite` 模型放入 `app/src/main/assets/`，编写 `FaceRecognizerHelper.java` 完成人脸区域裁剪（$112\times 112$）、归一化与 192 维特征向量（Embedding）提取。
2. **优化活体宽限期与本地特征库（Day 19 下半场）**：
   * 在 `MlKitFaceHelper.java` 中为 `blinkStateMap` 增加 **$1.5\text{ s}$ TTL 超时清理**，彻底消除单帧漏检导致的活体状态误重置。
   * 在界面新增 **“录入当前人脸”** 与 **“清空人脸库”** 按钮，将多组人脸特征向量持久化保存在 App 私有目录（重启不丢失）。
3. **1:N 余弦相似度比对与自动开闸联动（Day 20–21）**：
   * 当 **眨眼活体通过** 且 **1:N 余弦相似度达标（如 $\ge 0.72$）** 时，绿框显示用户名与相似度分数，自动调用 `ServoJni` 触发 Pin 10 舵机 $90^\circ$ 开闸保持 3 秒后自动回落 $0^\circ$ 并 PWM 泄力。
   * 加入 **6 秒冷却防抖机制** 防止同一个人站在镜头前反复触发开闸；完成陌生人拦截、照片防翻拍、3 组以上人脸录入与连续识别验收后，无缝切入 **Phase 5（Day 22–26 远程 OTA 升级）**。