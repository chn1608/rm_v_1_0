# 现行工程状态 · V1.5.1

更新：2026-12-14　｜　唯一现行状态文档：本文与其他文档冲突时，以本文为准。
基线：V1.5.0（`bfddb31`）。配套：[`HARDWARE_INTERFACE.md`](HARDWARE_INTERFACE.md)、
[`DEVELOPMENT_STATUS.md`](DEVELOPMENT_STATUS.md)、[`TEST_REPORT.md`](TEST_REPORT.md)。

## 1. 一句话状态

在 V1.5.0 基础上完成 **V1.5.1**：修正 V3.2 勘误（PA4/PA6 不能做继电器回读）、按厂商序列重做 BMI088
初始化、把 PC 串口升级为与蓝牙同级的**有线遥控**（ARM/DISARM/STOP/MOTION/SERVO/PING），
并保留原有 BLE 遥控的全部功能。软件与文档已就绪；实物项仍需负责人验证（第 7 节）。

| 项目 | 版本 | 产物 |
|---|---|---|
| 固件 | 1.5.1（`CHEN_FW_VERSION_*`） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.1.hex` |
| Keil 工程 | Define `CHEN_FW_VERSION_STR="1.5.1"`，`CHEN_PROFILE=3`（RUN） | `MDK-ARM/chen_bot_v_1_0.uvprojx` |
| LCD | `V1.5.1` | `HMI_VERSION = CHEN_FW_VERSION_CODE` |
| 安卓 | versionName `1.5.1` / versionCode `8` / targetSdk 35 | `android/chen_bot_v1.5.1.apk` |
| PC 上位机 | `1.5.1`（监测 + 有线遥控） | `pc_host/gui.py`、`pc_host/monitor.py` |
| 接线图 | `V1.5.1` | `diag_photo/wiring_v1.5.1.pdf/.png` |
| 配电图 | `V1.5.1` | `diag_photo/power_distribution_v1.5.1.pdf/.png` |

## 2. 报错分析（依据 2026-12-14 实机截图）

| 现象 | 判定 | 处置 |
|---|---|---|
| 故障码 `0x00000020` | bit5 = `FAULT_ESTOP`。RUN 配置下 PE2 经急停 NC2 接 GND，**闭合=健康**；断开即锁存 ESTOP | **不是固件缺陷**。检查急停 NC2 接线与按钮状态；旋出后按 PE3 再使能。台架未装急停时用 BENCH 构建，或把真实急停接好 |
| `K1 后电压 11.5V`、`K2 后电压 6.2V`、`继电器反馈 已闭合` | **悬空引脚假读数**：V3.2 C01 已确认 PA4/PA6 只在 24Pin 摄像头座上（DCMI_HSYNC / DCMI_PIXCLK），没有接到 K1/K2 后级 | V1.5.1 删除回读通道：`RELAY_FEEDBACK=0`，ADC 降为 2 级（PC4 + PA5），STATUS 40/42 = `0xFFFF`，HMI 显示 N/A，参数表删去 4 个 K1/K2 标定项 |
| `IMU 异常` | V1.5.0 在加速计还处于 I2C 上电态时就写软复位（缺两次哑读），复位后等待也偏短；陀螺带宽缺必置位 | V1.5.1 按厂商序列：先读两次 chip id → 软复位 → 等 80 ms → 再读两次 → 写后回读校验；`GYRO_BANDWIDTH=0x82`、`GYRO_RANGE=±1000 dps`、`GYRO_LPM1=普通模式` |
| `RST 0x00000012` | 0x02（复位引脚）+ 0x10（软件复位）：烧录/调试复位后的正常记录；`FAULT` 位（0x40）未置 | 无需处理 |
| `电流反馈 未知`、`系统异常 未知` | 电流无硬件（诚实 absent）；`HMI_SYSTEM_ERROR` 从未被填充 | 电流行显示 N/A；系统异常行填入故障字；设置页删除 4 个从未实现的参数占位行 |
| `蓝牙连接 未连接` | 手机未连接 BLE | 正常 |

**没有做的事**：没有短接 PE2、没有伪造回读、没有放宽急停/再使能/超时/链路监督。0x20 仍然会在
急停链断开时出现——这是安全设计。

## 3. 本轮实际改动（V1.5.1）

### 3.1 V3.2 勘误落地
- `CHEN_FEATURE_RELAY_FEEDBACK = 0`；`BOARD_ADC_RANKS = 2`（PC4 母线、PA5 五向键）。
- 删除 `PARAM_K1/K2_*` 四个参数；参数记录版本 **1 → 2**（旧记录被拒绝，回落默认值）。
- STATUS 偏移 40/42 固定发送 **`0xFFFF` 未装配哨兵**；flags bit6/7 不再表示继电器闭合。
- HMI 故障页：K1/K2 行删除，继电器反馈显示 N/A，新增 IMU 行；`系统异常` 填故障字。
- PC/安卓解码器把 `0xFFFF` 显示为“未装配”。

### 3.2 IMU 初始化
- 加速计：两次哑读选 SPI → 软复位 → 80 ms → 两次读 ID（期望 `0x1E`）。
- 每个配置寄存器写后回读校验；陀螺软复位后读 ID（期望 `0x0F`），带宽寄存器补必置位 `0x80`。
- SPI2 内核时钟显式选 PLL1 Q（与厂商 BSP 一致），不再依赖复位默认。

### 3.3 有线串口遥控（V1.5.1 主要功能）
- **权限**：`OWNER_PC` 可 ARM/DISARM/STOP/MOTION/SERVO；仍需要物理再使能（PE3），仍受
  200 ms 运动超时、300 ms 舵机超时、电压窗口与 500 ms/10 s 断链监督约束。
- **链路监督按 owner 区分**：BLE 会话看 BLE 链路，PC 会话看 PC 链路；另一条链路的帧不能
  让当前会话“续命”。
- **STOP/DISARM 不排队**：通信任务收到后直接置 `stop_latch` 并立即回 ACK，控制任务在下一个
  5 ms 周期最优先处理；任意端口、任意 owner 都可停机。
- **PC 上位机**（`pc_host/gui.py`）：新增“有线串口遥控”面板——ARM/DISARM/STOP/PING、
  方向键（按住 100 ms 重发，松开回 0）、速度滑条、舵机滑条（松开发送）与中位按钮；
  ACK/NAK 原因码日志、故障只记录变化不刷屏；断开/关窗时先发 STOP。
- **BLE 功能保留**：安卓端仍可扫描、连接、ARM/DISARM/STOP/MOTION/SERVO/PING、看遥测；
  `versionName 1.5.1`、`versionCode 8`，`STATUS 0xFFFF` 显示“未装配”。

### 3.4 顺带修正
- 安卓 `BleLink.java` 去掉 UTF-8 BOM（此前 `javac -encoding UTF-8` 会报非法字符）。
- PC `SerialLink.write` 加锁（状态线程与遥控按钮同时写串口）。
- HMI 的 `FMT_ABSENT` 新增 N/A 渲染。

## 4. 构建与测试结果（本次实际执行）

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error / 0 Warning**；Code 63,360 / RO 10,896 / RW 164 / ZI 25,140 |
| ARM 三配置 | `python Tools\build.py arm --profile all` | SIM/BENCH/RUN 全部通过，无警告 |
| 主机单元测试 | `python Tools\build.py host` | 16 组用例 + SIM 契约通过 |
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | 14 项通过（含 0xFFFF 哨兵） |
| 安卓构建 | `powershell -File android\build.ps1` | 通过；`aapt2`：versionCode 8 / versionName 1.5.1 |
| 安卓协议向量 | 桌面 JVM 跑 `vectors.txt` | 5 条通过 |

## 5. 交付物与哈希

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.1.hex` | 209,384 B | `CEAEDB0A4EF8223A1BF2ACEC0863F08E2EA79F31C5C5C8C3D5AD1D442AAB7CC3` |
| `android/chen_bot_v1.5.1.apk` | 29,075 B | `84791CD8FAEDD1133BD6EC257F16B58FC62C8A18AFF6FB43B49B6EDC4511FCCC` |
| `diag_photo/wiring_v1.5.1.png` | 443,580 B | `FFABF9105BA33E63959ED58BFE5FE4E9F2BBCB9F47CF0AEDE480E4F083BCF0FE` |
| `diag_photo/power_distribution_v1.5.1.png` | 303,872 B | `A2D3F11583077EA0DD7FDB64215C9844F6F4422BFD0DB4D12CA773596255A79B` |

## 6. 运行配置与操作纪律

| 配置 | 用途 | 真实输出 | 急停输入 | PC 遥控 |
|---|---|---|---|---|
| SIM | 主机算法验证 | 禁止（编译期） | 不监控 | 不可（无输出） |
| BENCH | 台架调试（急停常常未接） | 允许（需 ARM） | 不监控，显示“未知” | 允许 |
| RUN | 整车（交付 hex） | 允许（需 ARM） | **强制**：PE2 未闭合 → 锁存 ESTOP | 允许 |

- 上电顺序：舵机 1500 µs → 人工按 PE3 再使能 → K2 → 100 ms → K1 → STBY。
- **ARM 前三件事**：急停链闭合（PE2 低）、按过 PE3（60 s 内）、链路有新鲜帧。
- PC 遥控与 BLE 遥控互斥：同一时刻一个 owner；用 STOP/DISARM 结束后另一个端口才能 ARM。
- 台架没有急停时：用 BENCH 构建（LCD 急停显示“未知”，不会伪装成正常）；或者把真实
  急停 NC2 接好。**不要短接 PE2 当验收**。

## 7. 尚未完成的实物验证（需要负责人执行）

1. 烧录 `chen_bot_v1.5.1.hex`：LCD 显示 `V1.5.1`，`0x0B` 返回 1.5.1/RUN，`0x0D` 等仍可用。
2. 急停：按下失电并显示触发；旋出后按 PE3 才能再 ARM（0x20 清除）。
3. PC 有线遥控：GUI 连接 COM，PE3 后再 ARM；方向键、舵机、STOP 生效；ACK/NAK 正确。
4. PC 断链：拔 USB-UART 后 500 ms 停运动、10 s 断电锁存，日志不刷屏。
5. BLE 与原安卓功能回归：扫描/连接/ARM/方向/舵机/STOP 全通。
6. IMU：LCD 与 PC 显示正常，原始计数随姿态变化。
7. 电压：PC4 读数与万用表比对（RUN 的欠压/过压门槛仍按 17.5 V 过压放宽，见 OPEN_QUESTIONS）。
8. 30 min 连续运行、堵转温升、编码器方向/比例、舵机限位。

## 8. 规则

- **AI 不烧录、不带载、不执行实测**；实物结论由负责人给出。
- 不能测量的物理量报 `absent` / `N/A`，不编造读数；例如 K1/K2 无回读、电流无硬件。
- 版本号、文件名、文档版本必须与 `version.h` 一致。
- 每个改动有提交说明与可复现的构建/测试证据。
