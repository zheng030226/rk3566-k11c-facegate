# RK3566（KICKPI K11C）智能人脸识别门禁项目状态版

* **最后更新日期**：2026-12-03
* **当前进度**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8–12 字符设备、红外灭屏、舵机 PWM 驱动与硬件波形验证）✅**
* **下一站目标**：**Day 13 —— 编写并交叉编译 ARM64 用户态 C 语言 `ioctl` 控制程序 `servo_test`（无需干等新舵机快递，通过 `/sys/kernel/debug/pwm` 验收）**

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
| **Day 12（Phase 3）** | 复用 `&pwm7`（Pin 28）开发 SG90 舵机字符设备驱动与 Pin 28 硬件波形环回诊断 | ✅ 驱动与板端完成 | `k11c_servo.ko` 成功通过设备树探测 `fe6e0030.pwm`；实测 `pinmux`、`clk_pwm1` 及 Pin 28→Pin 8 环回采样抓到真实 $3.3\text{ V}$ 方波；确诊旧舵机因反接发烫烧毁，已安排补购 $180^\circ$ SG90 |
| **Day 13（Phase 3）** | 编写并交叉编译 ARM64 用户态 C 语言 `ioctl` 测试程序 `servo_test` | 🔜 **下一步** | 目标：通过标准 `open`/`ioctl` 控制 `/dev/k11c_servo`，经 `/sys/kernel/debug/pwm` 与 `dmesg` 完成门禁开关闸时序验收 |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）与 SELinux 策略（MAC）打通 Android App 访问舵机节点权限 | ⏳ 待开始 | 目标：普通权限 App 直接操作舵机节点，无 `avc: denied` 拦截 |
| **Day 15–21（Phase 4）** | Windows 本地 Android Studio 开发门禁 App（JNI 桥接 + Camera2 + 虹软离线人脸识别） | ⏳ 待开始 | 云端全程节省停机零算力费；实现 1:N 活体比对自动开闸 |
| **Day 22–30（Phase 5–6）** | 全量/差分 OTA 打包、HTTP 升级服务部署、端到端压测、项目归档与释放云端资源 | ⏳ 待开始 | 完成远程重启升级与 20 次以上全链路压测，最终释放 ECS 与 500G 云盘止损 |

---

## 二、Phase 2（Day 1–7）工作核心汇总

1. **Day 1–2（MIPI DSI 屏显与背光）**：精读 `rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`，核算 $H_{\text{total}}=799$、$V_{\text{total}}=1328$、原生 $60.32\text{ Hz}$ 与 $4\text{-Lane}$ $384\text{ Mbps/Lane}$；完成 $55.00\text{ Hz}$ 微调单编并验证生效，已恢复最优 $60\text{ Hz}$ 基线。
2. **Day 3–4（电容触摸 I2C 量化调优）**：敦泰触摸（`fts 2-0038`）挂载在 `i2c-2`，将时钟从 $40\text{ kHz}$ 提至 $400\text{ kHz}$，单次读取耗时从 $5.60\text{ ms}$ 降至 $0.68\text{ ms}$，留存 `ftrace` 日志与 Perfetto（`touch_40k/400k.pftrace`）全链路对比数据。
3. **Day 5–7（OV5647 摄像头与 30-Pin 排雷）**：点亮 `m00_b_ov5647 2-0036`（与触摸共用 $400\text{ kHz}$ `i2c-2`），打通 `v4l2-ctl` 底层抓图与 Subdev 手动曝光；精读 `rk3566-kickpi-extend-30pin.dtsi` 确认 `&pwm7` 默认开启，并提前排查出 `&leds` 占用 12 个 GPIO 的冲突隐患。

---

## 三、Phase 3（Day 8–12）最新工作详录

### 1. Day 8：独立 `.ko` 极速编译模板与字符设备闭环
* 在云端 `~/work/k11c_drivers/day8_chardev` 建好复用 Android SDK 内置 `clang-r450784d`（`ARCH=arm64 LLVM=1 LLVM_IAS=1`）的 2 秒编译模板。
* 手写 `k11c_demo.c`（`miscdevice` + `mutex` + `copy_from_user`/`copy_to_user`），完成上板 `insmod` → 读写验证 → `rmmod` 全生命周期闭环。

### 2. Day 9–11：HC-SR501 红外中断自动灭屏驱动（量产级架构升级与验收）
* **硬件接线**：HC-SR501 接入 30-Pin 排针 Pin 4（$5\text{ V}$）、Pin 6（GND）、Pin 8（`gpio3c6` / `gpio-118`）。
* **架构升级（Day 9 → Day 10）**：在 `rk3566-kickpi-extend-30pin.dtsi` 注释掉 `&leds` 下的 `gpio3c6` 释放 Pin 8，并挂载自定义根节点 `k11c-pir-screen`；驱动升级为标准的 **`platform_driver` + 新版 `gpiod` + 零全局变量（`devm_kzalloc`/`container_of`）+ `spin_lock_irqsave` + `timer_list` + `workqueue` + `sysfs` 动态调参（`timeout_sec`）**，单编刷入 `boot_day10_pir_dts.img` 验收通过。
* **硬件态验收（Day 11）**：完成亮屏基线（`brightness=200`）与自动灭屏（`timeout=5s`）对照采样（`day11_power_log.txt`），实证灭屏时 `pwm4`（`fe6e0000.pwm`）的 `enabled` 标志清除且 `duty: 0 ns` 彻底停振，唤醒时无损恢复亮度 `200`。

### 3. Day 12：SG90 舵机 `&pwm7` 驱动开发与免仪表环回诊断
* **驱动与波形验证**：完成 360° 舵机驱动 `k11c_servo.ko` 编译与上板加载，成功通过设备树自动探测（`probed 360-deg servo via DT!`）；实测 `fe6e0030.pwm` 输出精准跟随指令跳变（$2000000\text{ ns} \to 1000000\text{ ns} \to 0\text{ ns}$），`echo 50 300` 的 $300\text{ ms}$ 内核自动刹停精准触发。
* **硬件发烫排错与环回定性**：实测舵机不通信号保持冰凉、接回 Pin 28 无反应（此前曾因正负极反接导致外壳发烫）。通过三组硬核实证完成 100% 定位：
  1. **引脚复用生效**：`pinmux-pins` 明确显示 `pin 22 (gpio0-22): fe6e0030.pwm (GPIO UNCLAIMED) function pwm7 group pwm7-pins`。
  2. **硬件时钟开启**：`clk_summary` 显示 `clk_pwm1`（`pwm4`～`pwm7` 共用时钟源）使能计数为 `2`（背光 `pwm4` + 舵机 `pwm7`）。
  3. **免仪表环回验证**：将 Pin 28 与 Pin 8（`gpio118`）跨接短接，在 `speed=100`（高电平 $2.5\text{ ms}$ / 周期 $20\text{ ms}$，占空比 $12.5\%$）下使用 $23000\text{ }\mu\text{s}$ 错相采样 20 次，第 14 次成功捕获真实高电平 `1`，证明主板 Pin 28 输出的 $3.3\text{ V}$ PWM 方波完全正常，**确诊旧舵机内部控制芯片已在反接发烫时烧毁**。

---

## 四、当前实时状态切片

* **开发板固件状态**：运行 `boot_day10_pir_dts.img`（$60\text{ Hz}$ 屏显 + $400\text{ kHz}$ 触摸/摄像头 `i2c-2` + 已释放 `gpio3c6` 并挂载 `k11c-pir-screen` 与舵机设备树节点）。
* **硬件现场状态**：需拆除 Pin 28–Pin 8 环回测试跨接线、恢复 HC-SR501 OUT 线至 Pin 8，并卸载 `k11c_servo` 测试模块；已安排补购 **2 颗 SG90 $180^\circ$ 舵机**（一用一备，后续直接做 $0^\circ$/$90^\circ$ 精准角度闭环）。
* **云端服务器状态**：阿里云 ECS（`ecs-user@106.14.146.61`）保持 **节省停机模式**（停算力费，仅计云盘存储费）。
* **本地关键资产目录（`D:\k11c_firmware\`）**：
  * 镜像：`boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`
  * 驱动模块：`k11c_demo.ko`、`k11c_pir_screen.ko`、`k11c_pir_screen_platform.ko`、`k11c_servo.ko`
  * 调优与源码归档：`ftrace_i2c_40k/400k.txt`、`touch_40k/400k.pftrace`、`ov5647_*.nv12`、`day11_power_log.txt`、`day6_src/`

---

## 五、下一步行动清单（Day 13–14 零等待推进）

1. **恢复现场与补购舵机**
   * 拔除 Pin 28–Pin 8 跨接线，将 HC-SR501 OUT 线插回 Pin 8，执行 `adb shell "su 0 rmmod k11c_servo"`。
   * 下单补购 **2 颗 SG90 $180^\circ$ 角度版舵机**（切勿买成 $360^\circ$ 版）；新舵机到货后只需将现有驱动微调为 $0^\circ$–$180^\circ$ 角度映射即可直接上电转动。
2. **Day 13：编写并交叉编译 ARM64 用户态 C 语言 `ioctl` 测试程序（`servo_test`）**
   * 为 `k11c_servo` 补充标准 `_IOW` / `_IOR` `ioctl` 命令码。
   * 在云端用 Android Clang 交叉编译 ARM64 用户态 C 程序 `servo_test`，推至 K11C 通过 `/sys/kernel/debug/pwm` 与 `dmesg` 完成 `ioctl` 系统调用与门禁开关闸时序验收。
3. **Day 14：打通 Android 权限（`ueventd.rc` + SELinux）**
   * 配置 `ueventd.rc`（DAC）与 SELinux 策略文件（MAC），消除 `avc: denied`，让普通权限 Android App 能够直接通过 JNI 读写 `/dev/k11c_servo`，随后进入 Day 15–21 本地 Android Studio 开发（云端全程停机）。