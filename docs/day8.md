# RK3566（KICKPI K11C）智能人脸识别门禁项目状态版

- **最后更新日期**：2026-11-26
- **当前所处阶段**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3（Day 8 `.ko` 模块模板）✅**
- **下一步目标**：**Day 9–11 —— 30-Pin 排针接线与 HC-SR501 人体红外中断自动灭屏驱动开发**

---

## 一、全局进度看板（30 天冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论 |
| :--- | :--- | :--- | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 环境搭建、Android 13 全编烧录、1 分钟单编内核闭环、5 寸 MIPI 屏首次点亮 | ✅ 已完成 | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编与 `boot` 分区（`0x0000c800`）单刷；屏显/背光/触摸基线通过 |
| **Day 1–2（Phase 2）** | 5 寸 MIPI DSI 屏参设备树拆解、时序核算与 $55\text{ Hz}$ 屏参微调单编验证 | ✅ 已完成 | 吃透 DRM/KMS 与 PWM 背光；实测将 `vp1` 像素时钟改至 $58360\text{ kHz}$（$55.00\text{ Hz}$）并经 `dri/0/summary` 验证生效 |
| **Day 3–4（Phase 2）** | 敦泰电容触摸屏 I2C 降频复现卡顿、`ftrace` + Perfetto 全链路量化调优 | ✅ 已完成 | $40\text{ kHz} \to 400\text{ kHz}$ 单次读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\text{x}$）**，总线峰值负载 **$74.6\% \to 9.1\%$** |
| **Day 5–7（Phase 2）** | OV5647 MIPI CSI 摄像头点亮、V4L2 底层抓图、曝光手调与 3 份核心源码拆解 | ✅ 已完成 | `media-ctl` 拓扑完整；`v4l2-ctl` 抓取 $1280 \times 960$ NV12 成功出图；手调 subdev 曝光提亮验证通过；完成摄像头与 30-Pin 排针源码拆解排雷 |
| **Day 8（Phase 3）** | 搭建独立 `.ko` 内核模块 2 秒交叉编译模板（Android Clang）与上板热加载闭环 | ✅ 已完成 | 编出 ARM64 `k11c_demo.ko`，实测 `insmod` → `/dev/k11c_demo` 读写闭环 → `rmmod` 全生命周期无报错 |
| **Day 9–11（Phase 3）** | HC-SR501 人体红外接入 + 无人自动灭屏驱动（中断 + 定时器 + `spinlock` + 工作队列）与功耗实测 | 🔜 **下一步** | 目标：有人秒亮、无人超时灭屏无 Oops，12V 回路实测省电 **$> 85\text{ mA}$** |
| **Day 12–13（Phase 3）** | 复用 `&pwm7` 开发 SG90 舵机字符设备驱动与用户态 C 语言 `ioctl` 测试 | ⏳ 待开始 | 目标：$50\text{ Hz}$ 下 $0.5\text{ ms}$–$2.5\text{ ms}$ 精准映射 $0^\circ$–$180^\circ$ 开关闸（独立 5V 供电共地） |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）与 SELinux 策略（MAC）打通 Android App 访问舵机节点权限 | ⏳ 待开始 | 目标：普通权限 App 直接操作舵机节点，无 `avc: denied` 拦截 |
| **Day 15–21（Phase 4）** | Windows 本地 Android Studio 开发门禁 App（JNI 桥接 + Camera2 + 虹软离线人脸识别） | ⏳ 待开始 | 云端全程节省停机零算力费；实现 1:N 活体比对自动开闸 |
| **Day 22–30（Phase 5–6）** | 全量/差分 OTA 打包、HTTP 升级服务部署、端到端压测、项目归档与释放云端资源 | ⏳ 待开始 | 完成远程重启升级与 20 次以上全链路压测，最终释放 ECS 与 500G 云盘止损 |

---

## 二、Day 1–7 工作全量汇总（Phase 2 完整结项）

### 1. Day 1–2：MIPI DSI 显示屏驱动与 PWM 背光拆解及微调
- **精读源码**：`rk3566-kickpi-lcd-mipi0-5-720-1280-F050008M01.dtsi`。
- **驱动与框架吃透**：
  - 梳理 Linux **DRM/KMS** 完整数据链路：`Framebuffer` → `VOP2 Planes` → `CRTC (vp1)` → `MIPI DSI (dsi0 / video_phy0)` → `Connector (card0-DSI-1)`，明确 HDMI 占用 `vp0`、MIPI 屏走 `vp1` 实现通道解耦。
  - 拆解 `pwm4` 背光控制（周期 $25000\text{ ns} = 40\text{ kHz}$ 避开人耳听觉上限防电感啸叫，亮度曲线从 $0 \to 20$ 起步防低占空比频闪）及 `regulator-off-in-suspend` 休眠断电机制。
  - 理解用户态读写 `/sys/class/backlight/*/brightness` 经 `sysfs` → `brightness_store()` → `pwm_apply_state()` 写 SoC 硬件寄存器的穿透流程。
- **真实时序核算与微调单编**：
  - 总行/场像素核算：
    $$H_{\text{total}} = 720 + 32 + 15 + 32 = 799, \quad V_{\text{total}} = 1280 + 21 + 15 + 12 = 1328$$
  - 原生时钟 $64,000,000\text{ Hz}$ 对应实际刷新率 **$60.32\text{ Hz}$**，4-Lane 净像素速率 **$384\text{ Mbps/Lane}$**；解析 MIPI DCS 初始化尾句：`0x11`（Sleep Out 延时 $120\text{ ms}$）→ `0x29`（Display On）→ `0x35`（TE 防撕裂）。
  - 实操将 `clock-frequency` 调至 $58,360,000\text{ Hz}$（理论与实测精准 **$55.00\text{ Hz}$**）、`default-brightness-level` 调至 `100`，单编 `boot.img` 刷入 `0x0000c800`，通过 `/sys/kernel/debug/dri/0/summary` 验证 `vp1` 硬件时钟与帧率生效，并留存原版 `boot_60hz_backup.img` 备份。

### 2. Day 3–4：电容触摸屏（FocalTech）I2C 降频复现与 Trace 量化调优
- **硬件与驱动定位**：触摸 IC 为敦泰 `my-ft5x06@38`（`focaltech,fts`，支持 10 点触控），挂载在 `&i2c2`，中断脚 `gpio0 RK_PB5`（低电平触发，线程化中断 `irq/112-fts_ts`），复位脚 `gpio0 RK_PB6`。
- **对照实验与工程排坑**：
  - 恢复屏幕 $60\text{ Hz}$ 与默认亮度 `200`，构建 $40\text{ kHz}$（`00 00 9c 40`）vs $400\text{ kHz}$（`00 06 1a 80`）整 10 倍频差对照固件。
  - 规避 `build.sh` 每次打包清空 `rockdev/Image-rk3566_t/` 目录的机制，将对照包独立归档至云端 `~/work/i2c_test/`。
- **量化调优核心成果（简历/面试核心数据）**：

| 核心指标 | 劣化对照组（$40\text{ kHz}$） | 优化目标组（$400\text{ kHz}$） | 量化收益 |
| :--- | :--- | :--- | :--- |
| **单次 I2C 读坐标耗时（均值）** | **$5.60\text{ ms}$**（$5.57$–$5.69\text{ ms}$） | **$0.68\text{ ms}$**（稳态 $0.65$–$0.76\text{ ms}$） | **缩短 $4.92\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\text{x}$）** |
| **触摸硬件报点率** | 约 $120.8\text{ Hz}$（$7.5 / 9.0\text{ ms}$ 交替） | 约 $120.7\text{ Hz}$ | 原生 $120\text{ Hz}$ 采样完全吃满不丢包 |
| **I2C-2 总线峰值占用率** | **$74.6\%$**（均值 $67.6\%$） | **$9.1\%$**（均值 $8.2\%$） | 总线负载释放近 60 个百分点 |
| **占单帧显示周期（$16.67\text{ ms}$）** | **$33.6\%$** | **$4.1\%$** | 大幅降低错过 VSYNC 掉帧与跟手拖影风险 |

- **底层原理验证与工具掌握**：
  - 单次复合传输 24 字节（216 个 SCL 周期），理论纯总线耗时在 $40\text{ kHz}$ 下为 $5.40\text{ ms}$、$400\text{ kHz}$ 下为 $0.54\text{ ms}$，反推出约 **$0.14$–$0.20\text{ ms}$** 固定控制器与内核线程调度开销（合理解释总线提频 10 倍而整体提速 8.2 倍）。
  - 掌握内核 `ftrace` 日志剖析（识别 `.N..` 抢占标记与中断线程跨核迁移），并完成 `touch_40k.pftrace` / `touch_400k.pftrace` 全链路 Perfetto 采集与对比。

### 3. Day 5–7：MIPI CSI 摄像头（OV5647）移植验收与核心源码拆解
- **硬件点亮与拓扑核对**：
  - 严格执行软关机断电规范接入 22-Pin MIPI CSI 摄像头，内核识别为 **OmniVision OV5647**（`m00_b_ov5647 2-0036`，与触摸 `fts 2-0038` 共用 $400\text{ kHz}$ `i2c-2` 总线互不冲突，`i2cdetect -y 2` 确认两地址均为 `UU`；未焊接的 `imx415 2-0037` 报 `-5/-EIO` 静默退出属厂商双模组兼容机制）。
  - `media-ctl -p -d /dev/media0` 确认完整 `[ENABLED]` 视频链路：
    `m00_b_ov5647 (/dev/v4l-subdev3, SGBRG10 2592x1944)` → `rockchip-csi2-dphy0 (/dev/v4l-subdev2)` → `rkisp-csi-subdev (/dev/v4l-subdev1)` → `rkisp-isp-subdev (/dev/v4l-subdev0, YUYV2X8)` → `rkisp_mainpath (/dev/video0)`。
- **V4L2 底层抓图与手动曝光闭环**：
  - 绕过 Android HAL 使用 `v4l2-ctl` 抓取 $1280 \times 960$ NV12 帧（`ov5647_1280x960.nv12`，理论大小 $1280 \times 960 \times 1.5 = 1,843,200\text{ B} \approx 1.76\text{ MB}$），在 `rawpixels.net` 成功出图且物体轮廓清晰无花屏。
  - 验证裸奔抓图画面偏黑原理（绕过 `rkaiq` 3A 自动曝光与白平衡）：① 系统相机 App 实时预览自动拉亮色彩正常；② 通过 `v4l2-ctl -d /dev/v4l-subdev3 --set-ctrl=exposure=1000,analogue_gain=200` 直接改写传感器寄存器，重抓 `ov5647_bright.nv12` 亮度显著提升，打通 V4L2 Subdev 底层调参闭环。
- **3 份核心源码离线精读（归档于 `D:\k11c_firmware\day6_src\`）**：
  1. `rk3566-kickpi-camera.dtsi`：明确 `vcc_camera`（`gpio4 RK_PB0`）等 `regulator-always-on` 常供电方案、$25\text{ MHz}$ 外置 `fixed-clock`、OV5647（2-Lane）/IMX415（4-Lane）双节点兼容探测及 OF Graph 双向 `remote-endpoint` 拓扑绑定。
  2. `ov5647.c`：理清 I2C 外壳 + `v4l2_subdev` 内核结构、4 档预设分辨率表（$2592 \times 1944@15$ / $1920 \times 1080@30$ / $1296 \times 972@45$ / $640 \times 480@90$）、Chip ID 校验寄存器 `0x300a/0x300b`（`0x5647`）、`s_ctrl` 写入曝光（`0x3500`–`0x3502`）与模拟增益（`0x350a`–`0x350b`）的位拆分逻辑，以及 `pm_runtime` 休眠记账、出流兑现机制。
  3. `rk3566-kickpi-extend-30pin.dtsi`（**第 2 周关键排雷**）：确认 **`&pwm7` 已默认开启**（可直接复用驱动 SG90 舵机）；同时发现 **`gpio3c6`、`gpio3c7`、`gpio3d0`–`gpio3d7`、`gpio4a0`、`gpio4a1` 共 12 个 GPIO 已被 `&leds`（`gpio-leds`）占坑**，下周接入红外模块时必须释放或选用未占用的注释引脚（如 `gpio3c1`、`gpio0a0`、`gpio0c6`、`gpio4a2`–`gpio4a5`）以避免申请报 `-EBUSY`。

---

## 三、当前做到哪一步（实时状态切片）

- **最新已完结节点**：除 **Day 1–7（Phase 2）** 全部结项外，现已同步高标准完成 **Day 8（Phase 3 第一天）**！
  - 云端 `~/work/k11c_drivers/day8_chardev` 已建成独立的 `.ko` 内核模块 2 秒极速交叉编译模板（自动复用 SDK 内置 `clang-r450784d`，采用 `ARCH=arm64 LLVM=1 LLVM_IAS=1`）。
  - 手写杂项字符设备驱动 `k11c_demo.c`（`miscdevice` + `mutex` + `copy_from_user` / `copy_to_user` + `*ppos` EOF 控制），编出 ARM64 `k11c_demo.ko`，推至 K11C 完成 `insmod` → 自动生成 `/dev/k11c_demo`（主设备号 `10`）→ `cat` 读默认欢迎语 → `echo Hello K11C Day8 OK > /dev/k11c_demo` 写入内核并读回校验 → `rmmod` 干净卸载与 `dmesg` 全生命周期日志验收。
  - **固化工程防坑经验**：`Makefile` 命令行必须使用真实 Tab（`\t`）缩进（防 `missing separator`）；Windows PowerShell 下执行 `adb shell` 遵循“外双内单”两层引号规则（`adb shell "su 0 sh -c '...'"`），避免反斜杠 `\"` 被 PowerShell 错误截断。
- **开发板当前固件状态**：运行最优 Android 13 内核（$60\text{ Hz}$ 屏显 + $400\text{ kHz}$ 触摸/摄像头共用 `i2c-2` + OV5647 链路就绪），`k11c_demo` 测试模块已卸载无残留。
- **阿里云 ECS 状态**：**节省停机模式**（停止算力计费，仅保留 500G ESSD 源码盘）。
- **核心资产路径速查**：
  - **本地 Windows**：`D:\k11c_firmware\`（含 `boot_60hz_backup.img`、`boot_i2c_400k.img`、`ftrace_i2c_40k/400k.txt`、`touch_40k/400k.pftrace`、`ov5647_*.nv12`、`k11c_demo.ko` 及 `day6_src/` 源码）。
  - **云端 ECS（`ecs-user@106.14.146.61`）**：SDK 目录 `~/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402`，独立驱动工作区 `~/work/k11c_drivers/`。

---

## 四、下一步做什么（Day 9–11 详细行动清单）

1. **硬件核对与 30-Pin 排针选脚（Day 9 上半场）**
   - 备齐 **HC-SR501 人体红外传感器**、杜邦线及 **12V 直流电流表 / 万用表**。
   - 对照 K11C 30-Pin 排针引脚定义图，避开被 `&leds` 占用的 12 个引脚（或在设备树中注释释放 1 个脚如 `gpio3c6`），确定 1 路安全空闲 GPIO，断电完成接线（5V 供电、GND、OUT 信号脚，注意核对 OUT 高电平为 $3.3\text{ V}$ 兼容 RK3566 IO 电平）。
2. **手写 HC-SR501 红外中断自动灭屏驱动（Day 9–10）**
   - 直接复制 Day 8 的 `.ko` 极速编译模板，新建目录 `~/work/k11c_drivers/day9_pir_screen` 开发 `k11c_pir_screen.ko`。
   - **核心并发架构**：`gpiod` + 外部中断（`request_irq` 捕获人体靠近上升沿/双边沿）→ **`spinlock`** 保护屏幕亮灭状态与共享计数 → **`timer_list` / `mod_timer`** 刷新无人倒计时 → 调度 **工作队列（`workqueue`）** 在进程上下文中安全操作背光/显示状态，严防中断或自旋锁原子上下文休眠引发 Kernel Oops/Panic。
3. **联调验收与整机功耗量化实测（Day 11）**
   - 验证人靠近秒亮屏、持续活动不断重置计时、人离开超时后自动熄屏，反复触发无卡死、无内核报错，`/proc/interrupts` 中断计数正常增长。
   - 在 12V 电源回路串联直流电流表/万用表，对比亮屏待机与自动灭屏电流读数，验收省电 **$> 85\text{ mA}$** 并拍照归档。
4. **后续无缝推进路径**
   - **Day 12–13**：复用 `&pwm7` 编写 SG90 舵机字符设备驱动与用户态 C 语言 `ioctl` 控制程序（独立 5V 供电并与主板共地）。
   - **Day 14**：配置 `ueventd.rc`（DAC）与 SELinux 策略（MAC），打通 Android App 访问舵机节点的权限。
   - **Day 15–21**：云端全程停机零算力费，在 Windows 本地 Android Studio 开发门禁 App（JNI + Camera2 + 虹软离线人脸识别）。