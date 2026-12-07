# RK3566（KICKPI K11C）智能人脸识别门禁项目状态版

* **最后更新日期**：2026-12-04
* **当前进度**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8–14 内核驱动、用户态 `ioctl` 与 DAC/SELinux 权限打通）✅ 圆满收官**
* **下一站目标**：**Day 15–21（Phase 4）—— Windows 本地 Android Studio 门禁 App 开发（JNI 桥接 + Camera2 预览 + 虹软离线人脸识别，云端全程停机零算力费）**

---

## 一、全局进度看板（30 天冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论 |
| :--- | :--- | :--- | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 编译环境、Android 13 全编烧录、1 分钟单编内核闭环、5 寸 MIPI 屏首次点亮 | ✅ 已完成 | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编 + `boot` 分区（`0x0000c800`）单刷；屏显/背光/触摸基线通过 |
| **Day 1–2（Phase 2）** | 5 寸 MIPI DSI 屏参设备树拆解、时序核算与 $55\text{ Hz}$ 屏参微调单编验证 | ✅ 已完成 | 吃透 DRM/KMS + PWM 背光；实测将 `vp1` 像素时钟改至 $58360\text{ kHz}$（$55.00\text{ Hz}$）并经 `dri/0/summary` 验证生效 |
| **Day 3–4（Phase 2）** | 敦泰电容触摸屏 I2C 降频复现卡顿、`ftrace` + Perfetto 全链路量化调优 | ✅ 已完成 | $40\text{ kHz} \to 400\text{ kHz}$ 单次读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\times$）**，总线峰值负载 **$74.6\% \to 9.1\%$** |
| **Day 5–7（Phase 2）** | OV5647 MIPI CSI 摄像头点亮、V4L2 底层抓图、曝光手调与 3 份核心源码拆解 | ✅ 已完成 | `media-ctl` 链路完整；`v4l2-ctl` 抓取 $1280\times 960$ NV12 出图；手调 subdev 曝光提亮成功；完成摄像头与 30-Pin 源码拆解排雷 |
| **Day 8（Phase 3）** | 搭建独立 `.ko` 内核模块 2 秒交叉编译模板（Android Clang）与上板热加载闭环 | ✅ 已完成 | 编出 ARM64 `k11c_demo.ko`，实测 `insmod` → `/dev/k11c_demo` 读写闭环 → `rmmod` 全生命周期无报错 |
| **Day 9–11（Phase 3）** | HC-SR501 人体红外接入 + 无人自动灭屏驱动（DTS + `platform_driver` + `gpiod` + `spinlock` + `workqueue`）与硬件态验收 | ✅ 已完成 | 固化释放 `gpio3c6` 并挂载 `k11c-pir-screen` 节点；实测灭屏时 `pwm4`（`fe6e0000.pwm`）彻底停振（`duty: 0 ns`），唤醒无损恢复亮度，支持 `sysfs` 动态调参 |
| **Day 12（Phase 3）** | 复用 `&pwm7`（Pin 28）开发 SG90 舵机字符设备驱动与 Pin 28 硬件波形环回诊断 | ✅ 已完成 | `k11c_servo.ko` 成功通过设备树探测 `fe6e0030.pwm`；实测 `pinmux`、`clk_pwm1` 及 Pin 28→Pin 8 环回采样抓到真实 $3.3\text{ V}$ 方波；确诊旧舵机烧毁，已安排补购 $180^\circ$ SG90 |
| **Day 13（Phase 3）** | 升级 $180^\circ$ 量产舵机驱动 + 抽离 UAPI 协议头文件 + 交叉编译 ARM64 用户态 C 语言 `ioctl` 程序 `servo_test` | ✅ 已完成 | `servo_test selftest` **8 / 8 PASSED**；`fe6e0030.pwm` 精准跟随跳变（$500000\text{ ns} \to 1500000\text{ ns} \to 2500000\text{ ns} \to 0\text{ ns}$）；`gate 3` 完整跑通门禁开合时序 |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）与 SELinux 策略（MAC）打通 Android App 访问 `/dev/k11c_servo` 权限 | ✅ 已完成 | 节点自动生成 `crw-rw-rw- system system u:object_r:k11c_servo_device:s0`；`Enforcing` 模式下非 `root` 零报错跑通 `gate 3`，**零条 `avc: denied`** |
| **Day 15–21（Phase 4）** | Windows 本地 Android Studio 开发门禁 App（JNI 桥接 + Camera2 + 虹软离线人脸识别） | 🔜 **下一步** | 云端全程节省停机零算力费；实现 1:N 活体比对通过后自动触发 JNI 开闸 |
| **Day 22–30（Phase 5–6）** | 全量/差分 OTA 打包、HTTP 升级服务部署、端到端压测、项目归档与释放云端资源 | ⏳ 待开始 | 完成远程重启升级与 20 次以上全链路压测，最终释放 ECS 与 500G 云盘止损 |

---

## 二、Phase 2（Day 1–7）工作核心汇总

1. **Day 1–2（MIPI DSI 屏显与背光）**：精读 `rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`，核算 $H_{\text{total}}=799$、$V_{\text{total}}=1328$、原生 $60.32\text{ Hz}$ 与 $4\text{-Lane}$ $384\text{ Mbps/Lane}$；完成 $55.00\text{ Hz}$ 微调单编并验证生效，已恢复最优 $60\text{ Hz}$ 基线。
2. **Day 3–4（电容触摸 I2C 量化调优）**：敦泰触摸（`fts 2-0038`）挂载在 `i2c-2`，将时钟从 $40\text{ kHz}$ 提至 $400\text{ kHz}$，单次读取耗时从 $5.60\text{ ms}$ 降至 $0.68\text{ ms}$，留存 `ftrace` 日志与 Perfetto（`touch_40k/400k.pftrace`）全链路对比数据。
3. **Day 5–7（OV5647 摄像头与 30-Pin 排雷）**：点亮 `m00_b_ov5647 2-0036`（与触摸共用 $400\text{ kHz}$ `i2c-2`），打通 `v4l2-ctl` 底层抓图与 Subdev 手动曝光；精读 `rk3566-kickpi-extend-30pin.dtsi` 确认 `&pwm7` 默认开启，并提前排查出 `&leds` 占用 12 个 GPIO 的冲突隐患。

---

## 三、Phase 3（Day 8–14）完整交付详录

### 1. Day 8：独立 `.ko` 极速编译模板与字符设备闭环
* 在云端 `~/work/k11c_drivers/day8_chardev` 建好复用 Android SDK 内置 `clang-r450784d`（`ARCH=arm64 LLVM=1 LLVM_IAS=1`）的 2 秒编译模板。
* 手写 `k11c_demo.c`（`miscdevice` + `mutex` + `copy_from_user`/`copy_to_user`），完成上板 `insmod` → 读写验证 → `rmmod` 全生命周期闭环。

### 2. Day 9–11：HC-SR501 红外中断自动灭屏驱动（量产级架构升级与验收）
* **硬件接线**：HC-SR501 接入 30-Pin 排针 Pin 4（$5\text{ V}$）、Pin 6（GND）、Pin 8（`gpio3c6` / `gpio-118`）。
* **架构升级（Day 9 → Day 10）**：在 `rk3566-kickpi-extend-30pin.dtsi` 注释掉 `&leds` 下的 `gpio3c6` 释放 Pin 8，并挂载自定义根节点 `k11c-pir-screen`；驱动升级为 **`platform_driver` + 新版 `gpiod` + 零全局变量（`devm_kzalloc`/`container_of`）+ `spin_lock_irqsave` + `timer_list` + `workqueue` + `sysfs` 动态调参（`timeout_sec`）**，单编刷入 `boot_day10_pir_dts.img` 验收通过。
* **硬件态验收（Day 11）**：完成亮屏基线与自动灭屏对照采样（`day11_power_log.txt`），实证灭屏时 `pwm4`（`fe6e0000.pwm`）彻底停振（`duty: 0 ns`），唤醒无损恢复亮度 `200`。

### 3. Day 12：SG90 舵机 `&pwm7` 驱动开发与免仪表环回诊断
* 完成 `k11c-servo` 设备树挂载与驱动探测，通过 `pinmux-pins`、`clk_summary`（`clk_pwm1` 计数 `2`）及 Pin 28→Pin 8 错相环回采样捕获真实 $3.3\text{ V}$ 方波，确诊旧舵机因反接发烫烧毁，已安排补购 $180^\circ$ SG90 舵机。

### 4. Day 13：$180^\circ$ 舵机量产驱动与用户态 C 语言 `ioctl` 控制程序
* **协议解耦**：抽离三方共用头文件 `k11c_servo_uapi.h`（魔数 `'S'`），定义 `K11C_SERVO_SET_ANGLE`、`K11C_SERVO_GET_ANGLE`、`K11C_SERVO_DISABLE`、`K11C_SERVO_SET_DUTY_NS` 及结构体批量回读 `K11C_SERVO_GET_STATE`，供内核驱动、C 测试程序与 Day 15 Android JNI 共用。
* **驱动与交叉编译**：将 `k11c_servo.ko` 一步到位升级为 $180^\circ$ 线性脉宽映射（$500000\text{ ns} \to 2500000\text{ ns}$，$50\text{ Hz}$），挂载 `unlocked_ioctl`、`compat_ptr_ioctl` 与 `mutex`；使用 `aarch64-linux-gnu-gcc -static` 静态编译出 ARM64 用户态程序 `servo_test`（599 KB，规避 Android Bionic 动态库依赖）。
* **实机验收**：
  * `servo_test selftest` 达成 **8 / 8 PASSED**（覆盖 $0^\circ / 90^\circ / 180^\circ$ 脉宽核对、`200`/`-10`/`300000 ns` 触发 `EINVAL`、未知命令触发 `ENOTTY` 与 `DISABLE` 状态归零）。
  * `/sys/kernel/debug/pwm` 实测 `fe6e0030.pwm` 精准跟随跳变（`500000 ns` → `1500000 ns` → `2500000 ns` → `0 ns`），`gate 3` 完整跑通“$0^\circ$ 复位 → $90^\circ$ 开闸保持 3 秒 → $0^\circ$ 关闸 → 停振泄力”闭环。

### 5. Day 14：Android 13 DAC（`ueventd.rc`）与 MAC（SELinux）双层权限打通
* **DAC 规则**：定位到真实源文件 `device/rockchip/common/rootdir/ueventd.rockchip.rc`（安装至 `/vendor/etc/ueventd.rc`），追加 `/dev/k11c_servo 0666 system system`。
* **SELinux 策略**：在 `device/rockchip/common/sepolicy/vendor/` 完成三处配置——`device.te` 声明 `type k11c_servo_device, dev_type, mlstrustedobject;`、`file_contexts` 绑定 `/dev/k11c_servo u:object_r:k11c_servo_device:s0`、新建 `k11c_servo.te` 授予 `untrusted_app_all`、`priv_app`、`system_app`、`shell` 最小字符设备权限 `{ open read write ioctl getattr }`，一次性通过 AOSP `neverallow` 静态校验。
* **OverlayFS 热替换与 `Enforcing` 终极验收**：单编产出 `ueventd.rc`、`vendor_file_contexts`、`vendor_sepolicy.cil` 及 `/odm/etc/selinux/precompiled_sepolicy`，经 `adb root && adb remount` 推送重启；在全程不执行 `chmod` 条件下：
  * `insmod` 后节点自动呈现 **`crw-rw-rw- 1 system system u:object_r:k11c_servo_device:s0`**。
  * 切入 `Enforcing` 强制模式，以普通非 `root` 身份（`uid=2000(shell)`）零报错跑通 `servo_test gate 3`，`logcat` 过滤 **零条 `avc: denied`**。

---

## 四、当前实时状态切片

* **开发板固件状态**：运行 `boot_day10_pir_dts.img`（含 `k11c-pir-screen` 与 `k11c-servo` 设备树节点）+ Day 14 OverlayFS 持久化的 `ueventd.rc` 与 SELinux 策略；`k11c_servo.ko` 当前为 `/data/local/tmp/` 热加载模式（重启后需执行一次 `insmod`）。
* **硬件现场状态**：已撤除 Day 12 环回跨接线并恢复 HC-SR501 接入 Pin 8；待新补购的 **2 颗 SG90 $180^\circ$ 舵机** 到货后，接独立 $5\text{ V}$ 供电 + 共地 + Pin 28 即可直接验收物理闸杆旋转。
* **云端服务器状态**：阿里云 ECS（`ecs-user@106.14.146.61`）已处于 **节省停机模式**，接下来 Day 15–21 全程零算力费。
* **本地关键资产目录（`D:\k11c_firmware\`）**：
  * 镜像：`boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`
  * 驱动与用户态工具：`k11c_demo.ko`、`k11c_pir_screen_platform.ko`、`day13/`（`k11c_servo.ko`、`k11c_servo_uapi.h`、`servo_test`、`servo_test.c`）
  * 权限与策略备份：`day14/`（`ueventd.rc`、`vendor_file_contexts`、`vendor_sepolicy.cil`、`precompiled_sepolicy*`）
  * 调优与源码归档：`ftrace_i2c_40k/400k.txt`、`touch_40k/400k.pftrace`、`ov5647_*.nv12`、`day11_power_log.txt`、`day6_src/`

---

## 五、下一步行动清单（Phase 4：Day 15–21 本地 App 开发）

1. **Day 15：Android Studio Native C++ 工程搭建与 JNI 开闸首测**
   * 在 Windows 本地 Android Studio 新建 Native C++（NDK）工程，直接拷入 `D:\k11c_firmware\day13\k11c_servo_uapi.h`。
   * 编写 `ServoJni`（C++ 封装 `open`/`ioctl`/`close`）与极简控制界面，打包普通第三方 APK 安装到 K11C，在 `Enforcing` 模式下实测 `untrusted_app` 域点击按钮直接开闸（零 `avc: denied`）。
2. **Day 16–17：Camera2 API 接入 OV5647 实时预览**
   * 在 App 中调通 Camera2 预览流与帧回调（YUV_420_888 / NV21），适配 5 寸 $720\times 1280$ 竖屏显示方向。
3. **Day 18–21：集成虹软离线人脸识别 SDK（ArcFace）**
   * 申请免费离线 SDK，实现本地人脸录入、1:N 活体比对，识别通过后自动调用 `ServoJni` 执行“开闸 3 秒 → 关闸 → 泄力”完整业务闭环；待新舵机到货后同步完成物理闸杆联调。