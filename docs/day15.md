# RK3566（KICKPI K11C）智能人脸识别门禁项目状态板（截至 Day 15）

* **最后更新日期**：2026-12-05
* **当前总进度**：
  * **Phase 1（环境与首编烧录）** ✅
  * **Phase 2（Day 1–7：MIPI 屏参 / 触摸 I2C 调优 / OV5647 摄像头）** ✅
  * **Phase 3（Day 8–14：`.ko` 模板 / 红外自动灭屏 / 舵机 `ioctl` / SELinux `Enforcing` 权限）** ✅
  * **Phase 4（Day 15：Android Studio Native C++ JNI App + 新 $180^\circ$ SG90 物理开闸硬件闭环）** ✅
* **下一站目标**：**Day 16–17 —— 在 `K11cFaceGate` 中接入 Camera2 API 显示 OV5647 实时预览并挂接 YUV/NV21 帧回调**（全程 Windows 本地开发，零云端算力费）

---

## 一、全局进度看板（30 天冲刺路线）

| 阶段 / 天数 | 核心任务 | 状态 | 关键验收结论 |
| :--- | :--- | :---: | :--- |
| **Phase 1（前置）** | 阿里云 Ubuntu 20.04 编译环境、Android 13 全编烧录、1 分钟单编内核闭环 | ✅ | `update.img` 启动正常；打通 `./build.sh -CK -J16` 单编 + `boot`（`0x0000c800`）单刷 |
| **Day 1–7（Phase 2）** | 5 寸 MIPI 屏参微调、敦泰触摸 I2C 400 kHz 量化调优、OV5647 抓图与源码拆解 | ✅ | 触摸读坐标耗时 **$5.60\text{ ms} \to 0.68\text{ ms}$（提速 $8.2\times$）**；OV5647 `1280x960 NV12` 出图正常 |
| **Day 8（Phase 3）** | 搭建独立 `.ko` 2 秒交叉编译模板与 `k11c_demo.ko` 字符设备热加载闭环 | ✅ | 完成 `insmod` $\to$ `/dev/k11c_demo` 读写 $\to$ `rmmod` 全生命周期验证 |
| **Day 9–11（Phase 3）** | HC-SR501 红外中断自动灭屏（DTS + `platform_driver` + `gpiod` + 硬件 PWM 停振验收） | ✅ | 固化 `boot_day10_pir_dts.img`（释放 `gpio3c6`）；灭屏时 `pwm4` 彻底停振（`duty: 0 ns`） |
| **Day 12–13（Phase 3）** | 舵机设备树绑定、$180^\circ$ 驱动与 ARM64 静态编译 `servo_test`（`ioctl` 8 项自检） | ✅ | `selftest` 达成 **8 / 8 PASSED**；`gate 3` 时序与脉宽映射精准无误 |
| **Day 14（Phase 3）** | `ueventd.rc`（DAC）+ SELinux 策略（MAC）放行普通 App 访问 `/dev/k11c_servo` | ✅ | OverlayFS 落板重启生效；`Enforcing` 模式下非 root 零 `avc: denied` 跑通 `gate 3` |
| **Day 15（Phase 4）** | **Android Studio JNI 工程 `K11cFaceGate` + 新 $180^\circ$ SG90 物理开闸闭环（Pin 10 $3.3\text{ V}$ `hrtimer` 升级）** | ✅ | **真实 `untrusted_app` 沙箱域在 `Enforcing` 模式下连续 3 轮驱动物理舵机精准开合，零 `avc: denied`** |
| **Day 16–17（Phase 4）** | Camera2 API 接入 OV5647 实时预览（5 寸 $720\times 1280$ 竖屏适配 + `ImageReader`） | 🔜 **下一步** | 目标：5 寸屏实时流畅预览 OV5647 画面并稳定回调 NV21 图像帧 |
| **Day 18–21（Phase 4）** | 集成虹软离线人脸识别 SDK，串联“刷脸 1:N 活体通过 $\to$ JNI 舵机开闸” | ⏳ | 目标：本地离线识别并自动触发 3 秒门禁开合闭环 |
| **Day 22–30（Phase 5–6）** | 固化设备树（释放 `gpio3c7`）、全量/差分 OTA 打包、HTTP 升级服务、压测与释放云资源 | ⏳ | 目标：完成远程 OTA 升级、20 次端到端压测，释放 ECS 与 500G 云盘止损 |

---

## 二、Day 15 顺利进展与核心验收实证

### 1. Android Studio 本地 Native C++ 工程搭建与 JNI 首测
* **工程配置**：在 Windows 本地新建 `D:\k11c_app\K11cFaceGate`（包名 `com.k11c.facegate`，`minSdk = 26`，`targetSdk = 33`，`abiFilters.add("arm64-v8a")`），直接复用 Day 13 的三方共用头文件 `k11c_servo_uapi.h`。
* **代码分层落地**：
  * **C++ JNI 层**：`CMakeLists.txt` + `servo_jni.cpp`（编译产出 `libk11c_servo_jni.so`，封装 `open` / `ioctl` / `close` 对应 `SET_ANGLE`、`DISABLE`、`GET_STATE` 与 `strerror`）。
  * **Java 胶水与 UI 层**：`ServoJni.java` + `MainActivity.java`（单线程 `ExecutorService` + `AtomicBoolean` 防重入锁）+ `activity_main.xml`（5 寸深色竖屏控制面板，含 `0°/90°/180°`、泄力、刷新与 3 秒门禁闭环按钮）。
* **沙箱权限实证**：通过 `ps -AZ | grep k11c.facegate` 确认为普通非特权第三方 App 进程（`u:r:untrusted_app:s0:c86,c256,c512,c768 u0_a86`），在 `Enforcing` 强制模式下直接调用 `/dev/k11c_servo` 零报错。

### 2. 新 $180^\circ$ SG90 舵机到货与 Pin 10（$3.3\text{ V}$）`hrtimer` 驱动升级
* 排查出 Pin 28 的 $1.8\text{ V}$ 电压域瓶颈后，采用**零新增硬件成本、免重刷 `boot.img`、免改 App/SELinux** 的架构升级方案：
  * **硬件改线**：将舵机信号线改接至 30-Pin 的 **Pin 10（`GPIO3_C7` / `gpio-119`，归属 $3.3\text{ V}$ `vccio6` 域）**，Pin 8 完好留给 HC-SR501 红外模块。
  * **内核驱动升级**：在云端新编 `hrtimer` 纳秒级高精度 $3.3\text{ V}$ PWM 驱动 `k11c_servo.ko`（`mutex` 串行化用户态调用 + `spin_lock_irqsave` 保护 `hrtimer` 硬中断回调，对外保持 `/dev/k11c_servo` 与 `k11c_servo_uapi.h` 100% 兼容）。
* **最终物理开闸终验结果（`Enforcing` 模式 + `K11cFaceGate` App 点触）**：
  * **启动自检**：`GET_STATE: enabled=0 angle=-1 duty=0 period=20000000`（上电安全停振泄力）。
  * **全行程映射**：手动点按 `0° / 90° / 180°`，回读脉宽精准命中 `500000 / 1500000 / 2500000 ns`，物理摆臂干脆利落转动到位。
  * **连续 3 轮门禁闭环**：在 `07:45:02`、`07:45:23`、`07:45:35` 完整跑通 `0°` 复位 $\to$ `90°` 开闸（精准保持 $3.005$–$3.008\text{ s}$）$\to$ `0°` 关闸 $\to$ `DISABLE` 泄力静音。
  * **SELinux 审计**：`logcat -d | grep -iE 'K11C_SERVO_JNI|avc:.*k11c_servo'` 全程 **零条 `avc: denied`**。

---

## 三、Day 15 踩坑与深度排障复盘（面试高含金量素材）

### 1. 【核心硬核排障】全新 $180^\circ$ SG90 舵机接 Pin 28 纹丝未动
* **故障现象**：
  * 新舵机、外部 $5\text{ V}$ 独立供电与三线共地接线均正确；驱动加载成功，`/sys/kernel/debug/pwm` 显示 `fe6e0030.pwm` 已处于 `requested enabled` 且 `duty: 1500000 ns`，但舵机全程静音、毫无动作。
* **排查过程与连环踩坑**：
  1. **定位硬件 IO 电压域根因**：通过 `adb shell "su 0 dmesg | grep -i iodomain"` 与 `regulator_summary` 查出铁证：
     * `pmuio2(1800000 uV) supplied by vcca1v8_pmu`（实测 **$1800\text{ mV}$**）。
     * `vccio6(3300000 uV) supplied by vcc_3v3`（实测 **$3300\text{ mV}$**）。
     * Pin 28（`GPIO0_C6` / `PWM7_IR`）位于 $1.8\text{ V}$ `PMUIO2` 域，低于 $5\text{ V}$ SG90 约 $2.5\text{ V}$ 的逻辑高电平识别门槛，导致舵机将整路 $1.8\text{ V}$ 方波误判为恒定低电平 `0`。（也合理解释了 Day 12 环回接到 $3.3\text{ V}$ Pin 8 时，因 $1.8\text{ V}$ 刚好擦过 CMOS 翻转中点 $1.65\text{ V}$ 才勉强采到少量 `1`。）
  2. **避开 Shell `usleep` 脉冲畸变陷阱**：将信号线临时借用 $3.3\text{ V}$ 的 Pin 8（`gpio-118`）后，直接用 Android `sh` 的 `for` 循环 + `usleep` 发波仍未转动——原因是 `sh` 每次调用外部 `usleep` 都会 fork/exec 新进程，引入 $2$–$5\text{ ms}$ 额外开销，把原本 $0.6$–$2.2\text{ ms}$ 的高电平脉宽严重拉宽，被数字舵机当作无效信号丢弃。
  3. **NDK C 微秒级波形一锤定音**：利用本地 `D:\sdk\ndk\` 中的 `aarch64-linux-android26-clang` 编译极简 C 程序（`pwrite` + `nanosleep`）在 Pin 8 输出纯净 $3.3\text{ V}$ $50\text{ Hz}$ 方波，**舵机立刻大幅转动**，100% 实证硬件与供电完好。
* **最终方案**：将信号脚迁移至同属 $3.3\text{ V}$ `vccio6` 域的 **Pin 10（`GPIO3_C7` / `gpio-119`）**，用内核 `hrtimer` 实现纳秒级高精度 $3.3\text{ V}$ PWM 驱动，运行时通过 `echo leds > /sys/bus/platform/drivers/leds-gpio/unbind` 释放 `gpio-119`，完美闭环。

### 2. 工具链与调试环境小坑汇总
| 问题场景 | 现象与原因 | 解决方式 |
| :--- | :--- | :--- |
| **Android Studio `Sync Now` 找不到** | 首次导入工程后台正在自动同步（顶部黄色横幅 `in progress...`），同步按钮暂时隐藏/变灰 | 等待右下角进度条完成后，再按 `Ctrl + S` 并点右上角大象图标或 `Ctrl + Shift + O` |
| **`targetSdk = 33` 黄色警告** | Android Studio 提示低于最新 API 37 | **刻意忽略**，锁定 `33` 严格对齐 K11C 的 Android 13 权限模型 |
| **XML 找不到 `Code` 按钮** | 新版 Android Studio 将 `Code / Split / Design` 文字栏改为右上角 3 个小图标 | 点击标签页右侧最左边的四条横线图标 `≡` 切出纯代码视图 |
| **桌面找不到 `K11cFaceGate` 图标** | 原生 AOSP Android 13 不会自动将新装 APK 图标放到主桌面 | 5 寸屏底部上滑打开**应用抽屉**，或用 `adb shell am start -n com.k11c.facegate/.MainActivity` 直接拉起 |
| **Windows `adb` 引号与通配符坑** | ① `adb.exe` 吞掉内层双引号导致 `grep -iE "a\|b"` 把 `\|` 当成管道符；② `Enforcing` 模式下外层普通 `shell` 无法展开 `/sys/kernel/debug/pinctrl/*/` 通配符 | ① 拆分为单关键词 `grep` 命令；② 去掉通配符 `*`，直接写全路径 `/sys/kernel/debug/pinctrl/pinctrl-rockchip-pinctrl/pinmux-pins` |

---

## 四、当前硬件接线基线与重启快速恢复口令

### 1. 30-Pin 排针当前接线表
| 排针位置 | 引脚定义 / Linux 编号 | 电压域 | 当前连接器件 |
| :--- | :--- | :---: | :--- |
| **Pin 4** | `VCC5V0_SYS` | $5\text{ V}$ | HC-SR501 红外 VCC（红线） |
| **Pin 6** | `GND` | $0\text{ V}$ | HC-SR501 红外 GND（黑/棕线） |
| **Pin 8** | `GPIO3_C6`（`gpio-118`） | $3.3\text{ V}$ | HC-SR501 红外 OUT（橙线） |
| **Pin 10** | `GPIO3_C7`（`gpio-119`） | $3.3\text{ V}$ | **SG90 舵机信号线（黄/橙线，新接）** |
| **Pin 29** | `GND` | $0\text{ V}$ | 面包板蓝轨三线共地（外置 $5\text{ V}$ 黑线 + 舵机棕线 + Pin 29 蓝/黑线） |
| *(独立供电)* | 外置 $5\text{ V}/2\text{ A}$ 充电头 | $5\text{ V}$ | 面包板红轨（仅接充电头红线 + 舵机中间红线，严禁连主板） |

### 2. 开发板重启后的 3 行快速恢复口令
由于当前 `k11c_servo.ko` 为热加载模式且 `boot.img` 中 `&leds` 暂仍占着 `gpio3c7`（计划在 Phase 5 编 OTA 固件时一次性在 DTS 注释固化），每次板子重启后执行以下 3 行即可恢复完整门禁开闸能力：
```powershell
adb shell "su 0 sh -c 'echo leds > /sys/bus/platform/drivers/leds-gpio/unbind 2>/dev/null; true'"
adb shell "su 0 insmod /data/local/tmp/k11c_servo.ko"
adb shell "su 0 setenforce 1"
```

---

## 五、本地与云端核心资产索引

* **云端 ECS 状态**：`ecs-user@106.14.146.61` 已处于**节省停机模式**（Day 16–21 全程零算力费）。
* **本地 Windows 关键资产**：
  * `D:\k11c_app\K11cFaceGate\`：Day 15 Android Studio Native C++ 完整工程（含 `servo_jni.cpp`、`ServoJni.java`、`MainActivity.java`、`activity_main.xml`）。
  * `D:\k11c_firmware\day15_servo_3v3\k11c_servo.ko`：最新 **$3.3\text{ V}$ `hrtimer` 版** $180^\circ$ SG90 驱动（当前主力驱动）。
  * `D:\k11c_firmware\day14\`：OverlayFS 落板的 4 份 DAC/MAC 策略备份（`ueventd.rc`、`vendor_file_contexts`、`vendor_sepolicy.cil`、`precompiled_sepolicy`）。
  * `D:\k11c_firmware\day13\`：`k11c_servo_uapi.h`、`servo_test`（ARM64 静态可执行程序）及原版 `&pwm7` 驱动留档。
  * `D:\k11c_firmware\boot_day12_servo_dts.img` / `boot_day10_pir_dts.img`：已刷入的内核镜像备份。

---

## 六、下一步行动清单（Day 16–17：Camera2 实时预览）

1. **权限与硬件声明**：在 `K11cFaceGate` 的 `AndroidManifest.xml` 声明 `CAMERA` 权限，在 `MainActivity` 增加运行时动态权限申请。
2. **Camera2 预览管线**：在界面上方嵌入 `TextureView`（适配 K11C 5 寸 $720\times 1280$ 竖屏方向与宽高比），枚举并打开 OV5647 摄像头拉起实时预览。
3. **算法数据管道**：同步挂载 `ImageReader`（`ImageFormat.YUV_420_888`），实时将帧数据转为虹软 SDK 所需的 `NV21` 格式并验证帧率与内存稳定，为 Day 18–21 离线人脸识别铺平道路。