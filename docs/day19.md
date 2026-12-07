# RK3566（KICKPI K11C）智能人脸识别门禁项目状态板（Day 1–21 / Phase 4 收官版）

**最后更新日期**：2026-12-06  
**当前总体进度**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8–14 红外/舵机驱动与 SELinux）✅ | Phase 4（Day 15–21 离线刷脸自动开闸全栈闭环）✅**  
**下一站目标**：**Phase 5（Day 22–26）—— Non-A/B 动态分区全量/差分 OTA 打包、DTS 永久固化释放 `gpio3c7`、HTTP 升级服务部署与远程重启升级**

---

## 一、全局进度看板（30 天全栈冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论与量化指标 |
| :--- | :--- | :---: | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 编译环境、Android 13 全编烧录、1 分钟单编内核闭环、5 寸 MIPI 屏点亮 | ✅ 已完成 | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编 + `boot` 分区（`0x0000c800`）单刷；屏显/背光/触摸基线通过 |
| **Day 1–2（Phase 2）** | 5 寸 MIPI DSI 屏参设备树拆解、时序核算与 $55\text{ Hz}$ 屏参微调单编验证 | ✅ 已完成 | 吃透 DRM/KMS + PWM 背光；实测 `vp1` 像素时钟改至 $58360\text{ kHz}$（$55.00\text{ Hz}$）经 `dri/0/summary` 验证生效并恢复 $60\text{ Hz}$ |
| **Day 3–4（Phase 2）** | 敦泰电容触摸屏 I2C 降频复现卡顿、`ftrace` + Perfetto 全链路量化调优 | ✅ 已完成 | $40\text{ kHz} \to 400\text{ kHz}$ 单次读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\times$）**，总线峰值负载 **$74.6\% \to 9.1\%$** |
| **Day 5–7（Phase 2）** | OV5647 MIPI CSI 摄像头点亮、V4L2 底层抓图、曝光手调与 3 份核心源码拆解 | ✅ 已完成 | `media-ctl` 链路完整；`v4l2-ctl` 抓取 $1280\times 960$ NV12 出图；手调 subdev 曝光提亮成功；摸清 30-Pin 引脚冲突 |
| **Day 8（Phase 3）** | 独立 `.ko` 内核模块 2 秒交叉编译模板（Android Clang）与热加载闭环 | ✅ 已完成 | 编出 ARM64 `k11c_demo.ko`，实测 `insmod` → `/dev/k11c_demo` 读写 → `rmmod` 全生命周期无报错 |
| **Day 9–11（Phase 3）** | HC-SR501 红外中断自动灭屏驱动、DTS + `platform_driver` + `gpiod` 升级与温态/PWM 停振对照 | ✅ 已完成 | 有人秒亮、无人超时自动灭屏无 Oops；固化 `boot_day10_pir_dts.img` 释放 `gpio3c6`；硬件 PWM4 背光归零停振验证通过 |
| **Day 12–13（Phase 3）** | SG90 舵机驱动（`k11c_servo.ko`）、UAPI 协议解耦与用户态 C 语言 `ioctl` 测试程序 `servo_test` | ✅ 已完成 | 跑通 `selftest`（8/8 PASSED）与 `gate 3` 完整开合时序；排查定性旧舵机烧毁，补购 $180^\circ$ SG90 舵机 |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）与 SELinux 策略（MAC）打通 Android App 访问 `/dev/k11c_servo` 权限 | ✅ 已完成 | 节点自动获权 `0666 system:system u:object_r:k11c_servo_device:s0`；`Enforcing` 模式下非 root 进程零 `avc: denied` |
| **Day 15（Phase 4）** | Windows 本地 Android Studio Native C++ 工程、JNI 桥接与**物理舵机 $3.3\text{ V}$ `hrtimer` 排雷升级** | ✅ 已完成 | 攻克 Pin 28 $1.8\text{ V}$ 逻辑电平不足问题，切换 Pin 10（`gpio3c7` $3.3\text{ V}$）+ `hrtimer` 驱动；`untrusted_app` 连续 3 轮 3 秒物理开闸零 `avc` |
| **Day 16–17（Phase 4）** | Camera2 API 接入 OV5647 实时预览、NV21 转换管道与 $180^\circ$ 正像固化 | ✅ 已完成 | 5 寸屏稳定预览 OV5647（$640\times 480$，约 $15.6\text{ FPS}$），固化 `extraRotation = 180°` 自动正像，稳定输出 NV21 字节流 |
| **Day 18（Phase 4）** | 人脸检测与活体引擎集成：**虹软 V3.0 `code=90122` 排障 → 切换离线 ML Kit + 眨眼活体** | ✅ 已完成 | 定位虹软 V3.0 限制 Android 4.4–10 后切换离线打包版 ML Kit；实测单脸检测 $69\text{–}81\text{ ms}$，多人脸追踪与眨眼活体通过 |
| **Day 19（Phase 4）** | 接入 TFLite MobileFaceNet（192 维）、本地持久化特征库与 $1.5\text{ s}$ TTL 活体宽限优化 | ✅ 已完成 | 升级 `tensorflow-lite:2.17.0` 解决 AGP 9 命名空间冲突；`mmap` 加载 $65\text{ ms}$、特征提取 **$165\text{–}186\text{ ms}$**、重启恢复人脸库零丢失；ML Kit 检测稳定在 **$60\text{–}69\text{ ms}$** |
| **Day 20（Phase 4）** | 1:N 实时余弦相似度比对、刷脸自动开闸联动、$6\text{ s}$ 防抖冷却与陌生人拦截 | ✅ 已完成 | 放行阈值锁定 **$0.72$**；命中到 JNI 响应仅 **$2\text{ ms}$**，开闸保压 **$3.003\text{–}3.004\text{ s}$**，$6\text{ s}$ 冷却拦截连触，陌生人（$0.121\text{–}0.468$）红框拦截，零 `avc: denied` |
| **Day 21（Phase 4）** | 红外 + 视觉 + 舵机全栈收官与持续推理温升/主频/内存基线建档 | ✅ 已完成 | 持续复合推理下 SoC **$57.8^\circ\text{C}$** / GPU **$55.0^\circ\text{C}$**、主频稳锁 **$1.80\text{ GHz}$** 无降频；`Dalvik Heap` **$5.7\text{ MB}$**、`TOTAL PSS` **$108.5\text{ MB}$**、`SWAP=0\text{ KB}$** |
| **Day 22–26（Phase 5）** | Non-A/B 全量/差分 OTA 打包、DTS 永久释放 `gpio3c7`、HTTP 升级服务部署与远程重启升级 | 🔜 **下一步** | 目标：开机生成新旧目标文件与差分包，搭建轻量 HTTP 服务，实现 K11C 联网下载校验并经 Recovery 完成系统版本升级 |
| **Day 27–30（Phase 6）** | 全链路 20 次稳定性压测、架构图与代码 Git 归档、释放阿里云 ECS 与 500G 云盘 | ⏳ 待开始 | 完成端到端稳定性压测与技术沉淀，最终释放阿里云 ECS 与 500G 云盘停止全部计费 |

---

## 二、分阶段核心成果与关键排障复盘（Day 1–21）

### 1. Phase 1–2（Day 1–7）：系统编译基线与三大外设驱动调优
* **显示与背光（Day 1–2）**：拆解 `rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`，核算时序 $H_{\text{total}} = 799$、$V_{\text{total}} = 1328$、原生时钟 $64\text{ MHz}$（$60.32\text{ Hz}$）；完成 $55.00\text{ Hz}$ 微调单编与恢复，掌握 DRM/KMS 与 $40\text{ kHz}$ PWM 背光链路。
* **触摸 I2C 量化调优（Day 3–4）**：在 `i2c-2` 上人为降频至 $40\text{ kHz}$ 复现跟手性差，结合 `ftrace` 与 Perfetto 定位到 `irq/112-fts_ts` 单次读坐标耗时 $5.60\text{ ms}$；恢复 $400\text{ kHz}$ 后降至 $0.68\text{ ms}$（降幅 $87.9\%$，提速 $8.2\times$），并分析了 `.N..` 抢占标记与线程跨核迁移现象。
* **MIPI 摄像头 OV5647（Day 5–7）**：点亮 `m00_b_ov5647 2-0036`（与触摸 `2-0038` 共用 `i2c-2` 无冲突），通过 `media-ctl` 验通 Sensor → D-PHY → CSI2 → RKISP 拓扑，用 `v4l2-ctl` 抓取 $1280\times 960$ NV12 图像并手动调节 subdev 曝光寄存器提亮；精读 `ov5647.c` 与 `rk3566-kickpi-extend-30pin.dtsi`，提前锁定 `&leds` 占用的 12 路 GPIO。

### 2. Phase 3（Day 8–14）：自研内核驱动与 Android 双层权限体系
* **`.ko` 极速编译模板（Day 8）**：云端 `~/work/k11c_drivers/day8_chardev` 复用 SDK 内置 `clang-r450784d`（`ARCH=arm64 LLVM=1 LLVM_IAS=1`），实现 2 秒编出 ARM64 模块；固化 Makefile 真实 Tab 缩进与 PowerShell “外双内单”引号规范。
* **HC-SR501 红外中断自动灭屏（Day 9–11）**：演进为量产级 **DTS + `platform_driver` + `gpiod` + 零全局变量** 架构（`k11c_pir_screen_platform.ko`），通过 `spin_lock_irqsave` 保护共享状态、`timer_list` 维护无人倒计时、`workqueue` 将背光控制安全卸载至进程上下文防休眠 Oops，暴露 `sysfs` 属性 `timeout_sec` 动态调参；在 DTS 注释 `&leds` 下的 `gpio3c6`（Pin 8），单编刷入 `boot_day10_pir_dts.img` 并归档 PWM4 停振与温态对照日志（`day11_power_log.txt`）。
* **舵机驱动与用户态 `ioctl`（Day 12–13）**：抽离三方共用协议头文件 `k11c_servo_uapi.h`（魔数 `'S'`，定义 `SET_ANGLE`、`GET_STATE`、`DISABLE`、`SET_DUTY_NS`），编写 `k11c_servo.ko` 与 ARM64 测试程序 `servo_test`，达成 `selftest` 8/8 通过。
* **DAC + MAC 双层权限打通（Day 14）**：修改 `device/rockchip/common/rootdir/ueventd.rockchip.rc` 赋予 `/dev/k11c_servo` 权限 `0666 system system`；在 `device/rockchip/common/sepolicy/vendor/` 声明 `type k11c_servo_device, dev_type, mlstrustedobject;` 并放行 `untrusted_app_all` / `priv_app` / `system_app` / `shell` 最小 `chr_file` 权限；通过 `adb remount`（OverlayFS）热替换 4 份策略文件，在 `Enforcing` 模式下验收零 `avc: denied`。

### 3. Phase 4（Day 15–21）：门禁 App 全栈闭环、硬件排雷与端侧 AI 量化调优
* **Day 15（JNI 桥接与 $3.3\text{ V}$ `hrtimer` 排雷）**：Windows 本地搭建 `K11cFaceGate`（`com.k11c.facegate`，`minSdk=26`，`targetSdk=33`，锁定 `arm64-v8a`），`servo_jni.cpp` 直接复用 `k11c_servo_uapi.h` 发起 `open → ioctl → close` 短连接调用。攻克 Pin 28 $1.8\text{ V}$ 逻辑电平不足问题，改接 **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$ 电压域）** 并升级为 **`hrtimer` 软件 PWM 驱动**，在 `Enforcing` 模式下连续 3 轮 3 秒物理开闸零 `avc: denied`。
* **Day 16–17（Camera2 与 NV21 管道）**：新增 `Camera2Helper.java` 与 `YuvConverter.java`，在 5 寸竖屏 `TextureView` 拉起 OV5647 实时预览（$640\times 480$，约 $15.6\text{ FPS}$），固化 `extraRotation = 180°` 正像补偿，复用 `byte[]` 缓冲稳定输出标准 NV21 字节流。
* **Day 18（虹软 V3.0 排障 → 切换离线 ML Kit）**：定位虹软 V3.0 `code=90122` 为硬性限制 Android 4.4–10 拒绝 Android 13 激活，果断切换为 100% 离线免激活的 **Google ML Kit Face Detection 打包版（`16.1.7`）**，编写 `MlKitFaceHelper.java` 眨眼动作活体状态机与 `FaceRectView.java` 透明叠加层。
* **Day 19（TFLite MobileFaceNet、持久化库与 $1.5\text{ s}$ TTL 活体修复）**：
  * **依赖与模型排障**：解决 Gradle 9.6 / AGP 9 对 `tensorflow-lite:2.14.0` 报 `unique namespace` 冲突的问题，升级至 **`org.tensorflow:tensorflow-lite:2.17.0`** 并在 `app/build.gradle.kts` 配置 `androidResources { noCompress.add("tflite") }` 实现 `mmap` 零拷贝加载；拉取并校验魔数头为 `TFL3` 的 $4.99\text{ MB}$ `mobilefacenet.tflite`（输入 `[1,112,112,3]` FLOAT32，输出 192 维 FLOAT32）。
  * **核心模块落地**：编写 `FaceRecognizerHelper.java`（自适应张量探测、RK3566 3 线程推理、预分配直内存 `ByteBuffer`、防越界安全裁剪与 L2 归一化）和 `FaceDatabase.java`（临时文件 `fsync` 原子写盘至 `k11c_face_db.json`，私有权限 `-rw-------`）；为 `MlKitFaceHelper.java` 增加 **$1.5\text{ s}$ TTL 宽限期**并在 `livenessPassed` 返回前持续续期 `lastSeenMs`。
  * **硬件排障与实机验收**：排查并解决三路共地插拔引发的主板供电保护锁死，固化全链路拔墙插冷复位及重启 ADB/舵机驱动恢复流程。实测模型加载仅 $65\text{ ms}$，单帧特征提取 **$165\text{–}186\text{ ms}$**（预处理 $\sim 33\text{ ms}$ + 推理 $133\text{–}152\text{ ms}$），写盘 $\sim 20\text{ ms}$；杀进程重启自动恢复 `Loaded 3 face(s)` 零丢失；ML Kit 单脸检测稳定在 **$60\text{–}69\text{ ms}$**，短时闭眼/偏头保持 `alive=true` 不重置。
* **Day 20（1:N 实时比对、刷脸自动开闸与 $6\text{ s}$ 防抖冷却）**：
  * **工程状态机**：在 `MainActivity.java` 落地“未眨眼仅跑 ML Kit 拦截照片 → 眨眼通过按需触发 TFLite 1:N 比对”两级调度，叠加 **$800\text{ ms}$ 比对缓存**、放行阈值 **$0.72$**（同人录入 2–3 个微调角度，与陌生人 $0.121\text{–}0.468$ 拉开 $>0.25$ 安全隔离带）以及 **$6\text{ s}$ 全局开闸冷却防抖**。
  * **实机日志验收**：`K11C_GATE` 命中 `User_1 (0.868)` 后 **$2\text{ ms}$** 触发 `K11C_SERVO_JNI` 动作，两轮自动开闸分别精准保持 **$3.004\text{ s}$** 与 **$3.003\text{ s}$** 后自动回落 $0^\circ$ 并于 $\sim 805\text{ ms}$ 后泄力（`enabled=0 duty=0`）；开闸期间 `gateBusy` 拦截 4 次并发命中；$6\text{ s}$ 冷却期精准拦住连续 $1.000$ / $0.992$ 满分命中；陌生人（$0.121$ / $0.427$ / $0.468$）均触发红框 `ACCESS DENIED` 且零舵机调用；`Enforcing` 模式全程 **零条 `avc: denied`**。
* **Day 21（全栈性能基线采样与成品留底）**：
  * 解决 PowerShell 嵌套引号转义问题并采集归档 `day21_perf_log.txt`：持续运行 OV5647 预览 + ML Kit + MobileFaceNet 复合负载下，实测 **`soc-thermal = 57.8^\circ\text{C}$**、`gpu-thermal = 55.0^\circ\text{C}$`（较无 AI 负载稳态温升约 $11.5^\circ\text{C}$，远低于 $85^\circ\text{C}$ 降频线），CPU 主频稳锁 **$1.80\text{ GHz}$** 无降频。
  * 进程 `com.k11c.facegate` 内存极度紧凑：**`Dalvik Heap = 5.7 MB`**（$5791\text{ KB}$）、`Native Heap = 41.2 MB`（$42206\text{ KB}$）、**`TOTAL PSS = 108.5 MB`**（$111130\text{ KB}$）、**`TOTAL SWAP = 0 KB`**，具备 $7\times 24$ 小时嵌入式常驻稳定性。

---

## 三、当前硬件接线、系统状态与资产索引

### 1. 板端硬件接线基线（K11C 30-Pin 排针）
* **HC-SR501 红外模块**：VCC → Pin 4（$5\text{ V}$）、GND → Pin 6、OUT → **Pin 8（`gpio3c6` / `gpio-118`）**。
* **SG90 $180^\circ$ 舵机**：红线 → 外置独立 $5\text{ V}/2\text{ A}$ 电源正极（严禁接主板）；棕线 + 外置 $5\text{ V}$ 负极 + **K11C Pin 29（GND）** 在面包板三线共地；橙/黄信号线 → **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$ `hrtimer` PWM）**。
* **安全插拔铁律**：插拔 Type-C 调试线或整理 30-Pin 杜邦线前，先拔掉舵机外置 $5\text{ V}$ 充电头，避免多路地线电位差浪涌触发主板供电保护。
* **其余外设**：5 寸 MIPI 屏（30-Pin FPC）、OV5647 摄像头（22-Pin MIPI CSI）、12V/2A DC 供电、Type-C OTG 线、Wi-Fi / 有线网络均就位。

### 2. 开发板重启后快速恢复舵机与红外口令
由于当前 `boot.img` 的 `&leds` 仍占用 `gpio3c7`（将在 Phase 5 打 OTA 时统一在 DTS 注释固化），板子重启后执行以下口令即可恢复完整硬件能力：
```powershell
adb shell "su 0 sh -c 'echo leds > /sys/bus/platform/drivers/leds-gpio/unbind 2>/dev/null; true'"
adb shell "su 0 insmod /data/local/tmp/k11c_servo.ko"
adb shell "su 0 insmod /data/local/tmp/k11c_pir_screen_platform.ko"
adb shell "su 0 setenforce 1"
```

### 3. 本地与云端关键资产目录
* **阿里云 ECS（`ecs-user@106.14.146.61`）**：当前处于 **节省停机模式（零算力费）**；SDK 位于 `~/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402`，独立驱动工作区 `~/work/k11c_drivers/`。
* **Windows 固件与日志归档（`D:\k11c_firmware\`）**：
  * 镜像与驱动：`boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`、`k11c_pir_screen_platform.ko`、`day13/`（`servo_test`、`k11c_servo_uapi.h`）、`day14/`（4 份 SELinux/ueventd 产物）、`day15_servo_3v3/k11c_servo.ko`。
  * 源码与量化日志：`day6_src/`、`ftrace_i2c_*.txt`、`touch_*.pftrace`、`ov5647_*.nv12`、`day11_power_log.txt`、**`day21_perf_log.txt`**。
  * Phase 4 成品留底：`day21_phase4_release/K11cFaceGate_phase4_v1.0.apk`。
* **Windows Android App 工程（`D:\k11c_app\K11cFaceGate\`）**：
  * 核心 Java/C++ 模块：`servo_jni.cpp`、`k11c_servo_uapi.h`、`ServoJni.java`、`Camera2Helper.java`、`YuvConverter.java`、`MlKitFaceHelper.java`、`FaceRectView.java`、**`FaceRecognizerHelper.java`**、**`FaceDatabase.java`**、`MainActivity.java`。
  * 离线 AI 模型：`app/src/main/assets/mobilefacenet.tflite`（$4.99\text{ MB}$，192 维 FLOAT32）。

---

## 四、下一步行动清单（Phase 5–6：Day 22–30 远程 OTA 与结项收官）

1. **Day 22（板端 OTA 能力摸底与增量改造规划，先不开云机）**：核查 K11C 分区表（`boot`/`recovery`/`cache`/`misc`/`super` Non-A/B 动态分区架构）、`/cache/recovery/` 权限、当前 `ro.build.display.id` 版本属性与系统签名密钥位置，确认局域网 HTTP 互通。
2. **Day 23–24（一次开云机打包全量 + 差分 OTA，顺手固化遗留项）**：
   * 在 `rk3566-kickpi-extend-30pin.dtsi` 永久注释 `&leds` 中的 `gpio3c7`（重启彻底免手动 `unbind`），修改自定义系统版本号（如 `v1.0 → v1.1`）。
   * 编译产出基准目标文件（`target_files`）与新版本目标文件，生成 **全量 `update.zip`** 与小体积 **差分增量包 `ota_diff.zip`**，记录两者体积对比与 SHA-256 校验值后立刻停机止损。
3. **Day 25–26（HTTP 升级服务部署与板端远程升级闭环）**：在 Windows 局域网用 Python/Nginx 搭建轻量 HTTP 升级服务器（提供版本清单 JSON 与 OTA 包下载），在 K11C 端完成拉取、SHA-256 校验并调用 Recovery 重启升级，验收开机后系统版本号已更新且原有本地人脸库数据完好保留。
4. **Day 27–30（20 次全链路压测、完整归档与释放云端资源）**：完成“红外唤醒 → 刷脸活体 1:N → 自动开闸 3 秒 → 冷却防抖 → 无人超时灭屏”连续 20 次稳定性压测，将 DTS/驱动/SELinux/App 源码与量化日志全部 Git 归档，最终释放阿里云 ECS 实例与 500G 云盘停止全部计费。