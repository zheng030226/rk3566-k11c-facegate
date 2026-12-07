# RK3566（KICKPI K11C）智能人脸识别门禁项目状态版

- **最后更新日期**：2026-11-26
- **当前所处阶段**：**Phase 1（环境与首编）✅ | Phase 2（Day 1–7 三大外设驱动与调优）✅ | Phase 3 前半程（Day 8–11 内核模块模板与红外自动灭屏驱动）✅**
- **下一步目标**：**Day 12–13 —— 复用 `&pwm7`（Pin 28）开发 SG90 舵机字符设备驱动与用户态 C 语言 `ioctl` 测试**

---

## 一、全局进度看板（30 天冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论 |
| :--- | :--- | :--- | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 环境搭建、Android 13 全编烧录、1 分钟单编内核闭环、5 寸 MIPI 屏首次点亮 | ✅ 已完成 | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编与 `boot` 分区（`0x0000c800`）单刷；屏显/背光/触摸基线通过 |
| **Day 1–2（Phase 2）** | 5 寸 MIPI DSI 屏参设备树拆解、时序核算与 $55\text{ Hz}$ 屏参微调单编验证 | ✅ 已完成 | 吃透 DRM/KMS 与 PWM 背光；实测将 `vp1` 像素时钟改至 $58360\text{ kHz}$（$55.00\text{ Hz}$）并经 `dri/0/summary` 验证生效 |
| **Day 3–4（Phase 2）** | 敦泰电容触摸屏 I2C 降频复现卡顿、`ftrace` + Perfetto 全链路量化调优 | ✅ 已完成 | $40\text{ kHz} \to 400\text{ kHz}$ 单次读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（降幅 $87.9\%$ / 提速 $8.2\text{x}$）**，总线峰值负载 **$74.6\% \to 9.1\%$** |
| **Day 5–7（Phase 2）** | OV5647 MIPI CSI 摄像头点亮、V4L2 底层抓图、曝光手调与 3 份核心源码拆解 | ✅ 已完成 | `media-ctl` 拓扑完整；`v4l2-ctl` 抓取 $1280 \times 960$ NV12 成功出图；手调 subdev 曝光提亮验证通过；完成摄像头与 30-Pin 排针源码拆解排雷 |
| **Day 8（Phase 3）** | 搭建独立 `.ko` 内核模块 2 秒交叉编译模板（Android Clang）与上板热加载闭环 | ✅ 已完成 | 编出 ARM64 `k11c_demo.ko`，实测 `insmod` → `/dev/k11c_demo` 读写闭环 → `rmmod` 全生命周期无报错 |
| **Day 9–11（Phase 3）** | HC-SR501 接入 + 红外中断自动灭屏驱动（升级至 `DTS + platform_driver + gpiod + sysfs`）与硬件态/温降对照验收 | ✅ 已完成 | 连续 15 轮自动灭屏与挥手秒亮零 Oops；实证 `fe6e0000.pwm`（`pwm4`）停振且 `duty: 0 ns`（亮度 `200` 下理论省电约 $100$–$125\text{ mA}$）；吃透 5 大内核并发与卸载防 UAF 原理 |
| **Day 12–13（Phase 3）** | 复用 `&pwm7`（Pin 28，`fe6e0030.pwm`）开发 SG90 舵机字符设备驱动与用户态 C 语言 `ioctl` 测试 | 🔜 **下一步** | 目标：$50\text{ Hz}$ 下 $0.5\text{ ms}$–$2.5\text{ ms}$ 精准映射 $0^\circ$–$180^\circ$ 开关闸（独立 $5\text{ V}$ 供电共地） |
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
  3. `rk3566-kickpi-extend-30pin.dtsi`：确认 **`&pwm7` 已默认开启**（可直接复用驱动 SG90 舵机）；提前排雷发现 `gpio3c6`–`gpio4a1` 共 12 个 GPIO 被 `&leds` 占用。

---

## 三、Day 8–11 工作全量汇总（Phase 3 前半程结项）

### 1. Day 8：独立 `.ko` 内核模块 2 秒编译模板与最小字符设备
- 云端 `~/work/k11c_drivers/day8_chardev` 建成通用 `.ko` 交叉编译模板（自动复用 SDK 内置 `clang-r450784d`，采用 `ARCH=arm64 LLVM=1 LLVM_IAS=1`）。
- 手写杂项字符设备驱动 `k11c_demo.c`（`miscdevice` + `mutex` + `copy_from_user` / `copy_to_user` + `*ppos` EOF 控制），编出 ARM64 `k11c_demo.ko`，实机验收 `insmod` → `/dev/k11c_demo` 读写回显 → `rmmod` 全生命周期无报错。
- **固化防坑经验**：`Makefile` 命令行必须使用真实 Tab（`\t`）缩进；Windows PowerShell 调用 `adb shell` 遵循“外双内单”两层引号规则（避免 `\"` 与 `$` 被 PowerShell 本地拦截导致 `sh: no closing quote`）。

### 2. Day 9：HC-SR501 硬件接线与初版中断自动灭屏驱动
- **30-Pin 排针接线与预处理**：
  - 接线方式：`VCC` → **Pin 4**（`VCC5V0_SYS`）、`GND` → **Pin 6**（`GND`）、`OUT` → **Pin 8**（`GPIO3_C6`，Linux `gpio-118`，与 K11C V1.2 `vccio6`/`vccio7` 的 $3.3\text{ V}$ IO 域直接兼容）。
  - 硬件预调：黄色跳线帽由出厂 `L` 档挪至 **`H`（可重复触发）** 档，延时与灵敏度电位器逆时针调至最小调试档；通过临时解绑 `leds-gpio`（`echo leds > .../unbind`）完成 15 秒 `0 → 1 → 0` 电平跳变实测。
- **初版并发驱动与实机压测（`~/work/k11c_drivers/day9_pir_screen`）**：
  - 手写 `k11c_pir_screen.ko`（双边沿 `request_irq` 映射 `irq=116` + `spin_lock_irqsave` + `timer_list`/`mod_timer` + `workqueue` 安全调用 `backlight_update_status` + `/dev/k11c_pir_screen` 状态节点）。
  - 实机连续跑通 **10 轮自动灭屏与挥手秒亮**（累计 44+ 次双边沿硬件中断、24 次上升沿、`total_offs=10`），灭屏时 `/sys/kernel/debug/pwm` 实证 `fe6e0000.pwm`（`pwm4`）`enabled` 清除且 `duty: 0 ns`，唤醒精准恢复原亮度 `102`，`rmmod` 干净卸载无 Oops。
  - **提前验货 Day 12 舵机通道**：`/sys/kernel/debug/pwm` 确认 `fe6e0030.pwm`（`&pwm7`，Pin 28）已就绪且处于空闲未占用态（`((null))`，`period: 0 ns`，`duty: 0 ns`）。

### 3. Day 10：设备树固化与 `platform_driver + gpiod + sysfs` 量产级升级
- **设备树正式解耦（`rk3566-kickpi-extend-30pin.dtsi`）**：
  - 仅注释掉 `&leds` 下占坑的 `gpio3c6`（完好保留板载心跳蓝灯 `gpio-29` 与风扇 `gpio-30`），在末尾新增标准设备节点 `/k11c-pir-screen`（`compatible = "kickpi,k11c-pir-screen"`、`pir-gpios = <&gpio3 RK_PC6 GPIO_ACTIVE_HIGH>`、`backlight = <&backlight>`、`timeout-sec = <10>`）。
  - 单编产出 `boot_day10_pir_dts.img` 并刷入 `boot` 分区（`0x0000c800`），彻底告别每次重启手动 `unbind leds`。
- **驱动架构重构（`~/work/k11c_drivers/day10_pir_platform`）**：
  - 升级为 **零全局变量** 的标准 `platform_driver`（`devm_kzalloc` + `platform_set_drvdata` + `container_of` + 现代 `devm_gpiod_get` / `gpiod_to_irq`），新增 `sysfs` 动态调参属性 `/sys/devices/platform/k11c-pir-screen/timeout_sec`（支持 $3$–$3600\text{ s}$ 运行时修改）。
  - 实机验收：`insmod k11c_pir_screen_platform.ko` 免传参即由总线自动 `probe`（`probed via DT! irq=116 timeout=10s saved_bl=102`），`/sys/kernel/debug/gpio` 显示 `gpio-118 (|pir) in lo`；动态写入 `echo 5 > .../timeout_sec` 立即生效，稳定跑通 5 轮 5 秒自动灭屏/秒亮循环（`total_irqs=12 total_offs=5`）并干净卸载。

### 4. Day 11：无电流表硬件态/温降对照归档与并发原理精讲
- **硬件态与温态对照实验（归档于 `D:\k11c_firmware\day11_power_log.txt`）**：

| 观测维度 | Group A：常亮基线（`brightness=200`） | Group B：红外自动灭屏（`timeout=5s`） | 验收结论 |
| :--- | :--- | :--- | :--- |
| **`pwm4`（`fe6e0000.pwm`）硬件态** | `requested enabled`，周期 $25000\text{ ns}$，占空比 **$19607\text{ ns}$**（$78.43\%$） | **`enabled` 标志清除**，周期 $25000\text{ ns}$，占空比 **$0\text{ ns}$** | ✅ 硬件级背光波形彻底切断 |
| **背光实际亮度（`actual_bl`）** | 6 次采样全程 **`200`** | 5 次采样为 **`0`**（`B-2` 偶发唤醒精准恢复 `200` 后，5 秒自动回落 `0`） | ✅ 唤醒恢复与自动灭屏闭环稳健 |
| **SoC 芯片温度（`thermal_zone0`）** | $41.25^\circ\text{C}$–$43.75^\circ\text{C}$（均值 **$42.71^\circ\text{C}$**） | $45.56^\circ\text{C}$–$47.22^\circ\text{C}$（均值 **$46.30^\circ\text{C}$**） | ℹ️ 裸片开机热爬坡叠加背光热源物理隔离，属正常现象 |
| **功耗估算与补测口径** | 5 寸屏背光满载/高亮约 $1.2$–$1.5\text{ W}$ | 硬件 PWM 停振，折算 $12\text{ V}$ 回路省电约 **$100$–$125\text{ mA}$** | ℹ️ 后续若购入 DC $5.5 \times 2.1\text{ mm}$ 电流表可直接同口径补拍表头实测照 |

- **吃透 5 大内核并发与设备模型面试高频题**：
  1. 硬中断（`pir_irq_handler`）/ 软中断（`pir_timer_cb`）原子上下文严禁休眠，以及为什么下半部调用含 `mutex` 的 `backlight_update_status()` 必须用 **`workqueue`** 而非同属软中断的 `tasklet`。
  2. **`spin_lock_irqsave`** 防止同核硬中断抢占死锁，以及“拿锁快照 → 解锁后再执行可能休眠的背光操作”铁律。
  3. 刻意混用 `devm_gpiod_get` 与普通 **`request_irq`** 的原因：确保 `remove()` 严格按 `free_irq()` → `del_timer_sync()` → `cancel_work_sync()` 顺序回收，根除 `devm` 延后释放中断引发的卸载瞬间 Use-After-Free 竞态。
  4. `H` 档持续高电平下的定时器入口电平复查续命机制，与 `READ_ONCE` / `WRITE_ONCE` 防止编译器缓存与非原子拆写。
  5. `platform_driver` + 设备树 `of_match_table` + `container_of` 实现零全局变量、多实例解耦。

---

## 四、当前做到哪一步（实时状态切片与硬件齐套核对）

- **开发板当前状态**：
  - 运行固件：**`boot_day10_pir_dts.img`**（$60\text{ Hz}$ 屏显 + $400\text{ kHz}$ `i2c-2` + OV5647 就绪 + `gpio3c6` 已释放且 `/k11c-pir-screen` 设备树节点生效）。
  - 外设连接：5 寸 MIPI 屏、OV5647 摄像头、HC-SR501（Pin 4 / Pin 6 / Pin 8）均已接线并验证完毕；`k11c_pir_screen` 测试模块已卸载无残留。
- **阿里云 ECS 状态**：**节省停机模式**（停止算力计费，仅保留 500G ESSD 源码盘）。
- **核心资产路径速查**：
  - **本地 Windows（`D:\k11c_firmware\`）**：`boot_60hz_backup.img`、`boot_i2c_400k.img`、`boot_day10_pir_dts.img`、`ftrace_i2c_40k/400k.txt`、`touch_40k/400k.pftrace`、`ov5647_*.nv12`、`k11c_demo.ko`、`k11c_pir_screen.ko`、`k11c_pir_screen_platform.ko`、`day11_power_log.txt` 及 `day6_src/` 源码。
  - **云端 ECS（`ecs-user@106.14.146.61`）**：SDK 目录 `~/work/5075961650_/rk-android13.0-2026082402/rk-android13.0-2026082402`，独立驱动工作区 `~/work/k11c_drivers/`（含 `day8_chardev`、`day9_pir_screen`、`day10_pir_platform`），输出归档 `~/work/day10_out/`。
- **Day 12–30 剩余硬件采购核对清单**（Day 14 之后无新增传感器）：
  - **必须补齐（Day 12–13 刚需）**：① 2.54mm 杜邦线套装（须齐备母对母 + 公对母 + 公对公）；② **SG90 $180^\circ$ 舵机**（切勿买成 $360^\circ$ 版）；③ 独立 $5\text{ V}/2\text{ A}$ 供电（闲置手机充电头 + USB 转 2Pin 杜邦线）；④ 400 孔小号面包板（用于稳固实现“外置 $5\text{ V}$ 负极 + 舵机 GND + 主板 GND”三线共地）。
  - **强烈建议顺手配齐**：① 支持 $1.5\text{ Mbps}$ 波特率的 $3.3\text{ V}$ USB 转 TTL 串口模块（CP2104 / CP2102N / FT232RL / CH343）；② DC $5.5 \times 2.1\text{ mm}$ 直流电压电流表或入门万用表（补拍 Day 11 实测表头照）；③ $20 \times 20\text{ mm}$ 铝合金背胶散热片（防 Day 19–28 虹软人脸识别过热降频）；④ Wi-Fi 天线或 RJ45 网线（用于虹软首次激活与 OTA 升级）。

---

## 五、下一步做什么（Day 12–13 详细行动清单）

1. **SG90 舵机独立供电与 `&pwm7` 硬件接入（Day 12 上半场）**
   - 确认 **Pin 28（`PWM7_IR`，对应 `fe6e0030.pwm`）** 信号线连接舵机橙/黄信号脚。
   - **电气红线**：舵机红线（VCC）必须接**外置独立 $5\text{ V}/2\text{ A}$ 电源正极**（严禁从 K11C 30-Pin 取电防堵转拉低电压重启，严禁接 $12\text{ V}$ 防秒烧）；外置 $5\text{ V}$ 负极、舵机棕线（GND）与 K11C 排针空闲 GND（如 Pin 29）在面包板上可靠**共地**。
   - *注：若舵机与供电线仍在快递途中，可先跳过物理接线，直接推进下面第 2、3 步并通过 `/sys/kernel/debug/pwm` 验证 `fe6e0030.pwm` 硬件输出波形参数，等快递到手插线即转。*
2. **编写 SG90 舵机 `platform_driver` + 字符设备驱动（Day 12 下半场）**
   - 在 `rk3566-kickpi-extend-30pin.dtsi` 挂载自定义舵机节点 `k11c-servo`（绑定 `pwms = <&pwm7 0 20000000 0>;`），单编更新 `boot.img`。
   - 新建 `~/work/k11c_drivers/day12_servo`，基于 Linux PWM 子系统（`devm_pwm_get` + `pwm_apply_state`）开发 `k11c_servo.ko`，实现字符设备 `/dev/k11c_servo` 的 `write` 与 `ioctl`（`_IOW` / `_IOR` 自定义命令码），将 $0^\circ$–$180^\circ$ 线性映射为 $50\text{ Hz}$（周期 $20,000,000\text{ ns}$）下的 $500,000\text{ ns}$–$2,500,000\text{ ns}$ 高电平脉宽。
3. **编写用户态 C 语言 `ioctl` 测试工具并实机验收（Day 13）**
   - 使用 NDK / Clang 静态交叉编译 ARM64 用户态 C 测试程序 `servo_test`，支持命令行传参控制指定角度及模拟“开闸（$90^\circ$）→ 延时 $3\text{ s}$ → 关闸（$0^\circ$）”动作。
   - 验收 `/sys/kernel/debug/pwm` 占空比精准变化及舵机无抖动、主板不重启。
4. **后续无缝推进路径**
   - **Day 14**：配置 `ueventd.rc`（DAC）与 SELinux 策略（MAC），解决 `avc: denied`，打通普通 Android App 操作 `/dev/k11c_servo` 权限。
   - **Day 15–21**：云端全程停机零算力费，在 Windows 本地 Android Studio 开发门禁 App（JNI 封装 `ioctl` + Camera2 预览 + 虹软离线人脸识别 1:N 活体比对自动开闸）。
   - **Day 22–30**：生成全量/差分 OTA 包、部署 HTTP 升级服务完成远程重启升级，执行 20 次以上全链路端到端压测并归档，最终释放阿里云 ECS 与 500G 云盘止损。