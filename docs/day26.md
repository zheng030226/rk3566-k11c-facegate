# RK3566（KICKPI K11C）智能人脸识别门禁项目状态板（Day 1–26 / Phase 5 收官版）

**最后更新日期**：2026-12-07  
**当前总体进度**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8–14 红外/舵机驱动与 SELinux）✅ | Phase 4（Day 15–21 离线刷脸自动开闸全栈闭环）✅ | Phase 5（Day 22–26 远程全量/差分 OTA 升级闭环）✅**  
**下一站目标**：**Phase 6（Day 27–30）—— 20 次全链路稳定性压测、全栈代码与文档 Git 归档、彻底释放阿里云 ECS 与 500G 云盘停止全部计费**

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
| **Day 18（Phase 4）** | 人脸检测与活体引擎集成：虹软 V3.0 `code=90122` 排障 → 切换离线 ML Kit + 眨眼活体 | ✅ 已完成 | 定位虹软 V3.0 限制 Android 4.4–10 后切换离线打包版 ML Kit；实测单脸检测 $69\text{–}81\text{ ms}$，多人脸追踪与眨眼活体通过 |
| **Day 19（Phase 4）** | 接入 TFLite MobileFaceNet（192 维）、本地持久化特征库与 $1.5\text{ s}$ TTL 活体宽限优化 | ✅ 已完成 | 升级 `tensorflow-lite:2.17.0` 解决 AGP 9 命名空间冲突；`mmap` 加载 $65\text{ ms}$、特征提取 **$165\text{–}186\text{ ms}$**、重启恢复人脸库零丢失 |
| **Day 20（Phase 4）** | 1:N 实时余弦相似度比对、刷脸自动开闸联动、$6\text{ s}$ 防抖冷却与陌生人拦截 | ✅ 已完成 | 放行阈值锁定 **$0.72$**；命中到 JNI 响应 **$2\text{ ms}$**，开闸保压 **$3.003\text{–}3.004\text{ s}$**，$6\text{ s}$ 冷却拦截连触，陌生人（$0.121\text{–}0.468$）红框拦截 |
| **Day 21（Phase 4）** | 红外 + 视觉 + 舵机全栈收官与持续推理温升/主频/内存基线建档 | ✅ 已完成 | 持续复合推理下 SoC **$57.8^\circ\text{C}$** / GPU **$55.0^\circ\text{C}$**、主频稳锁 **$1.80\text{ GHz}$** 无降频；`TOTAL PSS` **$108.5\text{ MB}$**、`SWAP=0\text{ KB}$** |
| **Day 22（Phase 5）** | 板端 Non-A/B OTA 架构摸底、原生 PowerShell HTTP 服务端搭建与人脸库 SHA-256 留底 | ✅ 已完成 | 确认 Non-A/B 动态分区、FBE 加密与 `otacerts.zip`（`testkey.x509.pem`）；零依赖 `.NET HttpListener` 打通局域网 HTTP 传输 |
| **Day 23–24（Phase 5）** | 云端永久释放 `gpio3c7`、打包 **`v1.0` 全量 OTA（$701\text{ MB}$）** 与 **`v1.0 \to v1.1` 差分 OTA（$12\text{ MB}$）** | ✅ 已完成 | DTB 反编译确认 `gpio3c7` 彻底移除；差分包体积较全量包**直降 $98.34\%$（缩减 $60.2\times$）**，校验拉回后立刻停机止损 |
| **Day 25–26（Phase 5）** | 局域网 HTTP 两阶段远程升级、攻克 Recovery `error: 21` 验签、清除 OverlayFS 与数据零丢失终验 | ✅ 已完成 | 跑通 `uncrypt` 全量升级至 `TQ3C.K11C.V1.0` → 重签差分升级至 **`TQ3C.K11C.V1.1`**；`enable-verity` 清空 `/mnt/scratch`；人脸库 SHA-256 一字不差 |
| **Day 27–30（Phase 6）** | 全链路 20 次稳定性压测、架构图与代码 Git 归档、彻底释放阿里云 ECS 与 500G 云盘 | 🔜 **下一步** | 目标：完成端到端连续 20 次无故障压测与完整技术沉淀，最终释放阿里云 ECS 与 500G 云盘停止全部计费 |

---

## 二、分阶段核心成果与关键排障复盘（Day 1–26）

### 1. Phase 1–2（Day 1–7）：系统编译基线与三大外设驱动调优
* **显示与背光（Day 1–2）**：拆解 `rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`，核算时序 $H_{\text{total}} = 799$、$V_{\text{total}} = 1328$、原生时钟 $64\text{ MHz}$（$60.32\text{ Hz}$）；完成 $55.00\text{ Hz}$ 微调单编与恢复，掌握 DRM/KMS 与 $40\text{ kHz}$ PWM 背光链路。
* **触摸 I2C 量化调优（Day 3–4）**：在 `i2c-2` 上人为降频至 $40\text{ kHz}$ 复现跟手性差，结合 `ftrace` 与 Perfetto 定位到 `irq/112-fts_ts` 单次读坐标耗时 $5.60\text{ ms}$；恢复 $400\text{ kHz}$ 后降至 $0.68\text{ ms}$（降幅 $87.9\%$，提速 $8.2\times$）。
* **MIPI 摄像头 OV5647（Day 5–7）**：点亮 `m00_b_ov5647 2-0036`（与触摸 `2-0038` 共用 `i2c-2` 无冲突），通过 `media-ctl` 验通 Sensor → D-PHY → CSI2 → RKISP 拓扑，用 `v4l2-ctl` 抓取 $1280\times 960$ NV12 图像并手动调节 subdev 曝光寄存器提亮。

### 2. Phase 3（Day 8–14）：自研内核驱动与 Android 双层权限体系
* **`.ko` 极速编译模板（Day 8）**：云端复用 SDK 内置 `clang-r450784d`（`ARCH=arm64 LLVM=1 LLVM_IAS=1`），实现 2 秒编出 ARM64 模块；固化 Makefile 真实 Tab 缩进与 PowerShell 零嵌套引号规范。
* **HC-SR501 红外中断自动灭屏（Day 9–11）**：演进为量产级 **DTS + `platform_driver` + `gpiod` + 零全局变量** 架构（`k11c_pir_screen_platform.ko`），使用 `spin_lock_irqsave` + `timer_list` + `workqueue` 安全卸载背光控制防休眠 Oops，暴露 `sysfs` 属性 `timeout_sec` 动态调参；DTS 释放 `gpio3c6` 并归档 PWM4 停振对照日志（`day11_power_log.txt`）。
* **舵机驱动与双层权限（Day 12–14）**：抽离三方共用协议头文件 `k11c_servo_uapi.h`；修改 `ueventd.rockchip.rc` 与 `device/rockchip/common/sepolicy/vendor/` 策略，打通 `Enforcing` 模式下第三方 App（`untrusted_app_all`）访问 `/dev/k11c_servo` 的零 `avc: denied` 权限链路。

### 3. Phase 4（Day 15–21）：门禁 App 全栈闭环、硬件排雷与端侧 AI 量化调优
* **JNI 与 $3.3\text{ V}$ `hrtimer` 排雷（Day 15）**：Windows 本地搭建 `K11cFaceGate`（`com.k11c.facegate`，`arm64-v8a`）；攻克 Pin 28 $1.8\text{ V}$ 逻辑电平不足问题，改接 **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$）** 并升级为 `hrtimer` 软件 PWM 驱动。
* **视觉与端侧 AI 闭环（Day 16–21）**：接入 Camera2 OV5647（$640\times 480$，$15.6\text{ FPS}$，$180^\circ$ 正像）、离线 ML Kit 眨眼活体（$60\text{–}69\text{ ms}$，$1.5\text{ s}$ TTL 宽限）与 TFLite `2.17.0` MobileFaceNet（192 维，`mmap` 加载 $65\text{ ms}$，提取 $165\text{–}186\text{ ms}$）；落地 1:N 实时比对（阈值 $0.72$、$6\text{ s}$ 冷却、陌生人红框拦截）与原子写盘人脸库 `k11c_face_db.json`；持续复合推理稳态 SoC $57.8^\circ\text{C}$、主频 $1.80\text{ GHz}$、`TOTAL PSS` $108.5\text{ MB}$、`SWAP=0\text{ KB}$。

### 4. Phase 5（Day 22–26）：Non-A/B 动态分区远程全量/差分 OTA 升级闭环
* **Day 22（零云费摸底与原生 HTTP 服务搭建）**：
  * **分区与安全摸底**：确认 K11C 为 Non-A/B 动态分区（`dynamic_partitions=true`，`misc`/`boot`/`recovery`/`cache` $320\text{ MB}$/`super`/`userdata` $24\text{ GB}$），`/data` 启用文件级加密（FBE：`ro.crypto.state=encrypted`、`ro.crypto.type=file`），`/system/bin/uncrypt` 与 `RKUpdateService` v1.8.9 就位；拆包 `/system/etc/security/otacerts.zip` 确认 Recovery 信任 `testkey.x509.pem`（1440 字节）。
  * **零外部依赖 HTTP 服务**：针对本机未安装 Python，直接基于 Windows `.NET HttpListener` 编写 `ota_http_server.ps1`（监听 `192.168.3.32:8088`，放行防火墙 `K11C_OTA_HTTP_8088`）；针对板端无 `curl` 且 Windows 屏蔽 ICMP 入站，使用 `toybox nc` 打通 K11C（`192.168.3.76`）↔ PC 局域网 HTTP 通道，并留存人脸库 SHA-256 基准 `8cb5a825c33cd7a0c32a73b5b2b8b60d21272d0e19e3d0e80da07c289a6f5b66`。
* **Day 23–24（一次开云机固化 DTS 与全量/差分打包）**：
  * **永久释放 `gpio3c7`**：在 `rk3566-kickpi-extend-30pin.dtsi` 永久注释 `&leds` 下的 `gpio3c7` 并经 `dtc` 反编译验证生效；同步核对 Day 14 的 4 份 DAC/MAC 源码均在位；在 `device/rockchip/rk356x/device.mk` 将 `ro.product.ota.host` 对齐为 `192.168.3.32:8088`。
  * **双版本构建与极限压缩**：通过 `build/make/core/build_id.mk` 递增 `BUILD_ID`（`TQ3C.K11C.V1.0` → `TQ3C.K11C.V1.1`），执行 `./build.sh -CKAo -J16` 与 `ota_from_target_files -i` 产出全量包 `ota_full_v1.0.zip`（**$701\text{ MB}$** / `734,590,566 bytes`）与差分包 `ota_diff_v1.0_to_v1.1.zip`（**$12\text{ MB}$** / `12,196,885 bytes`），**差分包体积直降 $98.34\%$（缩减 $60.2\times$）**，拉回本地校验后立刻停机止损。
* **Day 25–26（两阶段远程升级闭环与 2 个经典工程排障）**：
  * **阶段 A（$701\text{ MB}$ 全量包升级至 `v1.0`）**：部署 `ota_manifest.json` 与纯 LF 换行符的板端客户端 `k11c_ota_client.sh`；经 HTTP 下载至 `/data/ota_package/` 并通过 SHA-256 校验，调用 `/system/bin/uncrypt` 生成 `/cache/recovery/block.map`，写入 `/cache/recovery/command` 重启进 Recovery 刷写成功，系统更新至 `TQ3C.K11C.V1.0`，`gpio3c7` 彻底免 `unbind` 直接加载。
  * **排障 1：攻克 Recovery `error: 21`（`Signature verification failed`）**：首轮刷写差分包时因手动指定了 AOSP 默认 `1.7\text{ KB}` `testkey`，与瑞芯微构建系统实际使用的 `1440` 字节签名密钥不匹配而触发 `error: 21`；短暂开机提取 `target_files_v1.0.zip` 中的 `default_system_dev_certificate` 真实密钥路径，15 秒重新签出 $12\text{ MB}$ 差分包后立刻停机，二次刷写一次通过。
  * **阶段 B（$12\text{ MB}$ 差分升级至 `v1.1` 与纯净分区还原）**：经 HTTP 拉取新差分包至 `/cache/` 校验通过并重启完成块级差分升级，`ro.build.id` 成功跃迁至 **`TQ3C.K11C.V1.1`**；执行 `adb root && adb enable-verity && adb reboot` 彻底清除 Day 14 遗留的 `/mnt/scratch` OverlayFS 覆盖层；验收人脸库 `k11c_face_db.json` 的 SHA-256 仍为 `8cb5a825...9a6f5b66`（**两轮 OTA 升级 100% 零数据丢失**）。
  * **排障 2：升级后 App 仅提示“活体通过”不自动开闸**：排查 `logcat` 发现板端残留 Day 18 旧版 APK（不含 MobileFaceNet 1:N 与自动开闸逻辑），而底层红外驱动、舵机驱动与手动开闸均完好；通过 `adb install -r D:\k11c_firmware\day21_phase4_release\K11cFaceGate_phase4_v1.0.apk` 保留人脸库覆盖安装完整版 APK 即可恢复全栈自动开闸。

---

## 三、当前硬件接线、纯净系统状态与资产索引

### 1. 板端硬件接线基线（K11C 30-Pin 排针）
* **HC-SR501 红外模块**：VCC → Pin 4（$5\text{ V}$）、GND → Pin 6、OUT → **Pin 8（`gpio3c6` / `gpio-118`）**。
* **SG90 $180^\circ$ 舵机**：红线 → 外置独立 $5\text{ V}/2\text{ A}$ 电源正极（严禁接主板）；棕线 + 外置 $5\text{ V}$ 负极 + **K11C Pin 29（GND）** 在面包板三线共地；橙/黄信号线 → **Pin 10（`gpio3c7` / `gpio-119`，$3.3\text{ V}$ `hrtimer` PWM）**。
* **安全插拔铁律**：插拔 Type-C 调试线或整理 30-Pin 杜邦线前，先拔掉舵机外置 $5\text{ V}$ 充电头，防止多路地线电位差浪涌。

### 2. 开发板重启后快速恢复口令（已彻底免 `unbind leds-gpio`）
由于 `TQ3C.K11C.V1.1` 固件已在内核 DTS 永久注释 `gpio3c6` 与 `gpio3c7`，且 DAC/MAC 权限已原生固化进纯净分区，板子重启后只需执行以下 3 行即可恢复完整硬件能力：
```powershell
adb shell "su 0 insmod /data/local/tmp/k11c_servo.ko"
adb shell "su 0 insmod /data/local/tmp/k11c_pir_screen_platform.ko"
adb shell "su 0 setenforce 1"
```

### 3. 本地与云端关键资产目录
* **阿里云 ECS（`ecs-user@106.14.146.61`）**：当前处于 **节省停机模式（零算力费）**；SDK 位于 `~/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402`，独立驱动工作区 `~/work/k11c_drivers/`，OTA 打包目录 `~/work/day23_ota/`。
* **Windows 固件与日志归档（`D:\k11c_firmware\`）**：
  * 镜像与驱动：`boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`、`k11c_pir_screen_platform.ko`、`day13/`、`day14/`、`day15_servo_3v3/k11c_servo.ko`。
  * 源码与量化日志：`day6_src/`、`ftrace_i2c_*.txt`、`touch_*.pftrace`、`ov5647_*.nv12`、`day11_power_log.txt`、`day21_perf_log.txt`。
  * Phase 4 成品留底：`day21_phase4_release/K11cFaceGate_phase4_v1.0.apk`。
  * **Phase 5 OTA 资产**：
    * `day22_ota_test/`（`day22_baseline.txt`、`health.txt`、`ota_http_server.ps1`）
    * `day23_ota/`（`ota_full_v1.0.zip`、`ota_diff_v1.0_to_v1.1.zip`、`sha256sums.txt`、`ota_manifest.json`、`ota_http_server.ps1`、`k11c_ota_client.sh`）
* **Windows Android App 工程（`D:\k11c_app\K11cFaceGate\`）**：含 JNI 层、Camera2/NV21 管道、ML Kit 活体、MobileFaceNet 192 维推理、持久化人脸库及完整状态机。

---

## 四、下一步行动清单（Phase 6：Day 27–30 压测、归档与释放云端资源）

1. **Day 27–28（20 次全链路稳定性压测）**：
   * 在 `TQ3C.K11C.V1.1` 纯净分区 + `Enforcing` 模式下，连续执行 **20 次** 完整门禁闭环压测（人靠近红外秒亮屏 → 5 寸屏预览 → 眨眼活体 + 1:N 识别命中 → 舵机开闸 $3\text{ s}$ 自动关闸泄力 → $6\text{ s}$ 防抖冷却 → 人离开超时自动灭屏）。
   * 全程监控 `logcat`、`dmesg`、温升与 `dumpsys meminfo`，确认零崩溃、零内存泄漏、零 `avc: denied`、零内核 Oops。
2. **Day 29（全栈源码与技术文档 Git 归档）**：
   * 短暂开启阿里云 ECS 将所有改动过的设备树（`.dtsi`）、手写内核驱动（`.c`/`Makefile`/`.h`）、`ueventd.rockchip.rc` 与 SELinux 策略文件全部拉回本地。
   * 将驱动源码、Android App 工程、OTA 脚本、Perfetto/ftrace 对比数据、温升与压测日志统一整理至本地 Git 仓库并推送远程备份，绘制完整系统架构图。
3. **Day 30（彻底释放云端资源止损）**：
   * 二次核对本地 Git 仓库与 `D:\k11c_firmware\` 备份完整无遗漏后，**在阿里云控制台彻底释放 ECS 实例及 500G ESSD 云盘**，停止全部算力与存储计费，项目正式结项。