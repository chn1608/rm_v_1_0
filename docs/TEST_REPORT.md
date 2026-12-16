# 测试报告 V1.5.3 / V1.5.3M1 / Android M1a

> ## 最终状态（2026-12-16 15:08）：V1.5.4.4 永久废除；测试记录仅作历史审计
>
> V1.5.4.4 首次上机启动失败（F18）；BOOT0 进入系统 Bootloader 后擦除并重烧 V1.5.3，**全部功能回归**（F19）。V1.5.4.4 的 host/ARM/Keil/PC/Android 软件测试通过**不能代替目标板启动验证**。  
> **V1.5.4.4 版本号永久废除；开发暂停。** 下方 V1.5.4.4 增补及所有 V1.5.4.4 “未烧录/未上电”记录均为事故前历史，已废止。  
> 事故路径、根因与教训见 [`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md)；现行唯一可运行/可交付固件为 V1.5.3。

> **V1.5.4.4 增补（2026-12-16，实际执行）**：  
> 本轮在 V1.5.4.3 工作树上增量构建 V1.5.4.4 软件候选；**未烧录、未上电、未进行 V1.5.4.4 实物测试**。  
> 执行命令与结果：`python Tools\build.py host` 通过（`tests.exe`、`tests_sim.exe`、`tests_motor_app.exe`）；  
> `python Tools\build.py arm --profile all` 通过（SIM/BENCH/RUN）；Keil RUN **0 Error/0 Warning**（Code=67712 RO=10924 RW=180 ZI=25380）；  
> PC M1 冻结回归 **40 项**通过（PC 未改）；Android 冻结回归 **协议 5 向量 + BLE 策略**通过（APK/源码未改，未真机）；  
> 新 `pc_motor_debug` **8 项**通过；CLI `--help` 通过。完整日志在 `build\v1544_logs\`；产物哈希见 [`V1.5.4.4_RELEASE_MANIFEST.md`](V1.5.4.4_RELEASE_MANIFEST.md)。  
> 新增覆盖：当前拍母线/50 ms 年龄、PE2 配置/未配置、PE3 活动拒绝、STOP 出队/中途、SAVE 拒绝不切电、BLE 非零隔离、首因跨 STOP 保留、无编码器开环、99/100 ms 时间换向、首因 64 B 解析、PC 状态过期/写失败/STOP/新会话。  
> 工程入口改为 ARM MDK（`MDK-ARM\chen_bot_v_1_0.uvprojx`，`CreateHexFile=0`）；本轮不生成/不交付 HEX，故无 HEX 回归项；旧冻结归档历史 HEX 仅审计。  
> **未执行**：V1.5.4.4 烧录/上电、VERSION/LCD 实物核对、K1 后 VM、PWM/STBY/方向波形、电机实际转动/停止、编码器/闭环、双轮/带载、温升/长测、NC1/NC2 实测、Android 真机 BLE 电机（本轮明确隔离）。F13 仍无新第一首因现场证据，**未知**。

日期：2026-12-14　｜　版本：固件 1.5.3（成功基线）＋ PC 维护 V1.5.3M1 ＋ Android 维护 V1.5.3M1a（软件候选）
环境：本机 Windows，Keil V5.06 update 5，GCC 8.1.0，
Python 3.14，JDK 17，Android build-tools 34.0.0 / android-35

**规则**：本报告只记录**实际执行过**的结果。需要实物才能判定的项目列在 §5，未打勾。

**范围**：§1–§5 是 2026-12-14 **V1.5.3 成功基线**的历史记录；§7 是 **V1.5.3M1 PC** 回归与模拟延迟对比；
§8 是 **V1.5.3M1 → M1a Android BLE/UI 与启动兼容性**修复的构建与主机测试。M1/M1a 未修改固件/HEX；原成功 APK（1.5.3/10）保留，
新增 Android M1a APK（1.5.3M1a/12）；M1 code 11 真机启动闪退已撤回；PC/Android 的现场真机复测均未执行。

成功基线：`v1.5.3-servo-pass-20261214`（`ead9f7333b5044529f66ca8c3a083e256b4d44bf`）。成功版固件/APK 与维护基线相同，详见 §5.1。

## 1. 构建

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error(s), 0 Warning(s)** |
| 镜像尺寸 | — | Code 63,304 / RO-data 10,896 / RW-data 164 / ZI-data 25,140 |
| ARM SIM | `python Tools\build.py arm --profile SIM` | 通过，无警告 |
| ARM BENCH | `python Tools\build.py arm --profile BENCH` | 通过，无警告 |
| ARM RUN | `python Tools\build.py arm --profile RUN` | 通过，无警告 |
| 安卓 APK | `powershell -File android\build.ps1` | 通过；`aapt2`：`com.chenbot.remote` versionCode 10 / versionName 1.5.3 / targetSdk 35 |

## 2. 主机单元测试（GCC，`python Tools\build.py host`）

17 组用例（`-DCHEN_PROFILE=2`）+ SIM 契约（`-DCHEN_PROFILE=1`），全部通过：

| 组 | 覆盖内容 |
|---|---|
| protocol | 编码/CRC、逐字节重组、前导噪声、损坏 CRC 拒绝、连续两帧 + 半帧过期 |
| params | 22 项默认值、越界拒绝、类别停机约束、舵机耦合限位、命名查找、无 K1/K2 参数 |
| param_store | 记录版本 2、版本 1 记录被拒、编解码往返、单比特翻转拒绝、CRC 合法但越界拒绝、无 Flash 时如实失败 |
| safety_arm | **V1.5.3：新鲜启动无需 PE3 即可 ARM；STOP 后无需 PE3 再 ARM**；BLE/PC 两种 owner；会话号递增；序列号严格递增；越界拒绝；软故障清除 |
| safety_link | 500 ms 降级（保动力）、10 s 断电锁存、恢复后需 PE3 清硬故障、会话号前进 |
| safety_pc_link | PC 会话按 PC 链路监督；BLE 死链不影响 PC 会话 |
| safety_estop | **V1.5.3：PE2 置为触发时状态仍为 STANDBY/REMOTE_ACTIVE；不产生 FAULT_ESTOP；ARM 仍成功** |
| safety_idle_arm | **V1.5.3：ARM 后未发 MOTION、或发出 `(0,0)` 后超过 200 ms 仍保持 active；只有非零 MOTION 后 200 ms 无刷新才退 STANDBY** |
| safety_servo | 300 ms 舵机超时不影响底盘、保持最后脉宽、越界拒绝 |
| chassis | 斜坡、转向分配、换向经过零点、无权限归零 |
| stall_guard | 满占空 500 ms 触发、释放后复位、低占空长时间不触发 |
| servo | 中位、速率限制、限位夹紧、非法标定拒绝 |
| pid | 比例输出、饱和与抗积分饱和、非法参数拒绝 |
| speed_loop | 关闭时直通、无测量退化开环、单位增益输出、零命令复位 |
| keys | 官方窗口判定、间隙不误触发、消抖与释放回弹 |
| snapshot | 48 字节 layout 2、40/42 发送 `0xFFFF`、flags/flags2、20 字节健康帧 |
| debug | 只读/状态变更分流、版本 12 字节与功能位图（RELAY 位 = 0）、PC owner ARM/MOTION、任意来源 STOP、**硬故障锁存时 ARM 返回 `NAK 7` 且 PE3 清除后成功**、运动中拒存参数 |
| SIM 契约（独立可执行文件，`-DCHEN_PROFILE=1`） | `CHEN_REAL_OUTPUTS==0`；ARM 仍被拒；MOTION/SERVO 被拒；`want_power` 恒 false |

## 3. PC、安卓与上位机冒烟

| 项目 | 命令 | 结果 |
|---|---|---|
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | **15 项通过**（含 0xFFFF 未装配哨兵、ACK sequence、负舵机角度） |
| 安卓协议向量 | `javac` + `java com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt` | `android protocol vectors ok (5 vectors)` |
| PC GUI 冒烟 | Tk 窗口 + 模拟串口链路（本地脚本，非仓库测试） | 状态/控制权中文显示；ARM 后自动发 100 ms MOTION；STOP 后停止保持；断线清状态；NAK 前缀，通过 |

本轮同时修复了上位机负舵机角度解码：`STATUS` 的舵机角度为有符号 16 位，旧 `decode_status`
把负值再按 `H` 无符号打包，导致轮询线程抛出 `'H' format requires 0 <= number <= 65535`；
GUI 的错误路径自动发 STOP 并断开。新实现直接使用有符号字段，`test_negative_servo_angle` 覆盖。

V1.5.3 进一步修复：200 ms 死手只在非零运动指令期间启用，`(0,0)` 清除，ARM 后空闲/松手不再出现
`0x00000008 (timeout)`；PC 事件区的 NAK 前缀改为 `NAK ...`，不再显示成 ACK。

## 4. 构建产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1.5.3.hex` | 209,220 B | `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| `chen_bot_v1.5.3.apk` | 29,075 B | `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681` |
| `wiring_v1.5.3.png` | 452,683 B | `9257BA16B8BB630DDEC47DEA556FC2D141BBF68F457B2509AB15781A832EB82B` |
| `power_distribution_v1.5.3.png` | 304,363 B | `2975748F071046A92273F7464804B40872B67959EC0276F1885D445E0068C18B` |

`aapt2 dump badging` 确认包名 `com.chenbot.remote`、versionCode 10、versionName 1.5.3、minSdk 23。

## 5. 实物验证

### 5.1 V1.5.3 舵机实物验证里程碑（2026-12-14，负责人回执）

**结论**：负责人明确报告 V1.5.3 舵机角度控制已在实物上成功：PC 上位机下发的 SERVO 指令使 LD-220MG
产生相应动作，固件 STATUS 中的舵机角度与脉宽能够回传并在 PC 上显示。该结论**仅覆盖 PC 有线、已验证
安全行程内的舵机指令响应**，不等同于全部动力设备、完整角度精度、舵机全行程或整车安全验收。

| 项目 | 实际记录 |
|---|---|
| 日期 / 来源 | 2026-12-14；负责人现场实测回执；现场截图本地留存，未上传公开仓库 |
| 固件 / 配置 | V1.5.3 RUN；PC 连接显示 `固件 1.5.3 · RUN`；COM10 / 115200 / 协议 0x10 |
| 成功基线 | `ead9f7333b5044529f66ca8c3a083e256b4d44bf`；标签 `v1.5.3-servo-pass-20261214`（已推送）；维护分支 `maintenance/v1.5.3m1` |
| 现场镜像 | `chen_bot_v1.5.3.hex`；209,220 B；SHA-256 `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| 实际 PC 工具 | `pc_host/gui.py` SHA-256 `E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18`；`protocol.py` `31B6101075F02F741A8A47A577195C654720CB2A8097C71CC5061850A9F80B10`；`serial_link.py` `499037E4A81F7BC524F35D724A766403831DC89455CB095255520C64AE0058DC` |
| 现场截图数据 | 电池 14.62 V；遥测脉宽 1760 µs；指令角度 23400 m°（+23.4°）；左右轮输出 0‰、转速 0 rpm；有效帧 36029、错误帧 0；最大循环 120 µs；运行时间 1944 s；K1/K2 后电压未装配；远程 / PC 控制 / 动力已接通 |
| 实际动作 | 负责人确认舵机在 PC 指令后有相应运动；固件角度与脉宽回传并在 PC 显示 |
| 观察但未归因 | 滑块本地值 1610 µs 与该帧遥测 1760 µs 不同；历史事件区曾出现 code 5。截图只能证明当时状态，不能据此断言历史 NAK 已消失或滑块差异的唯一原因 |
| 反馈性质 | LD-220MG 无外部位置反馈；回传是指令角度及软件计算的输出脉宽，不是独立测量的机械位置；没有闭环位置精度结论 |
| 参数记录 | `servo_slew_us`、`telemetry_ms`、实际舵机限位等现场值未读取，**待负责人确认**；本轮未自动烧录、未读取或改写板上 Flash |
| 备份 | 本机桌面完整备份 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`：3955 文件 / 4,652,009,474 B，含 `.git`；逐文件 SHA-256 比对 0 不匹配；快速恢复集 `_SUCCESS_RESTORE` |

**未测边界**：底盘电机、编码器、堵转、BLE 真机遥控、PC 有线方向/STOP、ARM 空闲保持与断链、
急停仅显示与 PE3 清硬故障、舵机全行程/机械中位/角度精度/负载、30 min 连续运行均未被本次回执覆盖。
本里程碑**不自行给中期考核任何项目记分**；详见 §5.2 与 §6。

### 5.2 其余实物验证项

| # | 项目 | 判据 | 状态 |
|---|---|---|---|
| H1 | 烧录后版本 | LCD `V1.5.3`；VERSION 应答 1/5/3；配置 RUN；功能位 relay-fb = 0 | 部分：PC 显示 V1.5.3 RUN（2026-12-14）；LCD/VERSION/功能位完整独立核对待做 |
| H2 | 急停仅显示 | **PE2 触发时 LCD/PC 显示“急停触发”，但状态不变、ARM 仍成功**；不产生故障码 `0x20` | 未执行 |
| H3 | PC 有线遥控 | 不按 PE3，直接 ARM 成功；方向/舵机/STOP 生效；ACK/NAK 带命令名 | 部分：PC 有线舵机控制已实测（§5.1）；方向/STOP、待机 ARM 保持、断链待验 |
| H4 | PC 断链 | 拔 USB-UART：500 ms 停运动，10 s 断电锁存 | 未执行 |
| H5 | BLE 回归 | 安卓 1.5.3 扫描/连接/ARM/方向/舵机/STOP 全部可用 | 未执行 |
| H6 | 无继电器回读 | LCD K1/K2 显示 N/A、继电器反馈 N/A；STATUS 40/42 = 0xFFFF | 部分：截图显示 K1/K2 后电压未装配；STATUS 40/42 = 0xFFFF 待协议核对 |
| H7 | IMU | LCD IMU 行显示正常；`0x0E` 原始计数随姿态变化 | 未执行 |
| H8 | PE3 硬故障清除 | 制造硬故障（如 10 s 断链）后 ARM 报 `NAK 7`；按 PE3 后可 ARM | 未执行 |
| H9 | 断链两段（BLE） | 500 ms 停、10 s 断电锁存 | 未执行 |
| H10 | 堵转限时 | 满占空 2 s 归零并报 stall | 未执行 |
| H11 | 电压标定 | PC4 两点标定误差 <2% | 未执行 |
| H12 | 30 min 连续 | 无复位、无热关断 | 未执行 |
| H13 | 看门狗复位 | 人为制造任务卡死 → 复位 + `FAULT_WATCHDOG` | 未执行 |
| H14 | 空闲 ARM 与保持 | ARM 后空闲/发出 (0,0) 后 >200 ms 不 timeout；只有非零运动中断才报 0x8；松开方向会话保持；STOP 后正常退出 | 未执行（截图中的 1944 s 运行时间不能替代受控空闲保持测试） |
| H15 | 现有接线兼容 | PE2/PE3 保持现有接线，急停 NC1（若保留）按下时 K1/K2 硬件释放 | 未执行 |

## 6. 局限

- 编码器 4680 计数/圈只用器件参数换算，**未在实车核对**；轮径 65 mm 未实测，因此不输出 m/s。
- 速度闭环默认关闭，PID 与 `motor_max_rpm` 都是未标定的占位值。
- Flash 参数区的追加写与启动整理只在主机侧验证了记录编解码，**未做掉电中断测试**。
- 看门狗只在代码层面成立，实际复位行为未验证。
- 安卓端只做了构建与静态校验，未在真机上完成一次完整遥控。
- 2026-12-14 已实际验证 PC 有线舵机角度控制子项（§5.1）；急停/再使能放宽、待机 ARM、PC 会话保持、
  底盘电机、编码器、BLE 真机遥控、PC 有线方向/STOP 等仍未验证。
- 舵机回传为目标/软件计算的指令角度与输出脉宽，不是独立机械位置测量；全行程、机械中位、角度精度、
  负载特性未验收。
- 本次没有做"清空历史工程后从头克隆"的复现；本次从同一工作区重建。
- V1.5.3M1 的延迟数据来自虚拟 MCU + 模拟串口 + 真实 Tk GUI/DataWorker 的软件对比，**不是现场串口/机械响应延迟**；
  现场实际 `servo_slew_us`、`telemetry_ms` 与舵机机械响应未读取/未测量。
- V1.5.3M1/M1a 未修改固件/HEX，未做新的现场 M1 A/B 复测；Android M1 code 11 真机启动闪退已撤回；M1a 仅完成构建、
  协议向量、BLE 策略测试、清单与 API 引用核对，**未在真机验证启动/BLE 控制/顶部安全区**。
  M1/M1a 仍是软件维护候选，不宣称 M1 实物或 BLE 真机验证通过。

## 7. V1.5.3M1 PC 维护回归与延迟对比（2026-12-14）

### 7.1 冻结基线与本轮范围

- 成功基线：`v1.5.3-servo-pass-20261214` → `ead9f7333b5044529f66ca8c3a083e256b4d44bf`；
  完整备份 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（本机，3955 文件/4,652,009,474 B，逐文件 SHA-256 全部一致）。
- 维护分支：`maintenance/v1.5.3m1`。提交（截至文档提交前）：`23613c1` 里程碑记录、`4a79c85` 度显示、
  `93b16ff` 接收/UI、`ef08407` 基准工具。
- **未改固件/HEX**：`chen_bot_v1.5.3.hex` SHA-256 仍为 `A9B82E...6E3A08`；未重建 Keil，未烧录。
原成功 APK `chen_bot_v1.5.3.apk` 仍为 `48EEDA...986681`；M1a 新增 Android 维护 APK 见 §8。
- **PC 工具仍为 V1.5.3M1**；Android M1a 维护（BLE/UI）单独在 §8 记录，不改变本节的 PC 模拟延迟数据。
- 实际 PC 文件：成功版 `gui.py` `E4059B...422D18`（33,588 B）→ M1 `gui.py` `388E54...B3340B1A`（46,781 B）；
  `protocol.py`、`serial_link.py` 未改，`monitor.py`/CSV 未改（`servo_mdeg` 仍为毫度）。

### 7.2 本轮实际执行的测试

| 项目 | 命令 | 实际结果 |
|---|---|---|
| PC 全量回归 | `cd pc_host; python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v` | **40 项通过**：原 15 项协议/向量 + 新增 25 项显示/接收/UI；约 1.5 s；Python 3.14.6 |
| 主机固件回归 | `cd chen_bot_v1_0; python Tools\build.py host` | 17 组 + SIM 通过（重跑；固件源码未改） |
| 固件/APK 完整性 | SHA-256 核对 | 与成功基线一致，没有新固件/新 APK |
| 固件 Keil/ARM、Android 构建 | — | 本轮未重建（无源改动）；沿用 V1.5.3 基线记录，产物哈希已核对 |

新增测试覆盖（25 项）：角度正/负/零/缺失与字段单位；同读块混合 STATUS/ACK/NAK/VERSION/HEALTH 全解析；
分片重组；主动流期间 0 次 STATUS 查询；无主动流时 200 ms 级回退；主动流中断/恢复；故障/状态/控制权/链路/急停/BLE
事件在快照合并下不丢失；坏 STATUS 不杀后台线程；串口读异常上报；事件队列满不阻塞最新快照；
滑块释放/回中、ARM 会话/100 ms keepalive/零运动/非零运动、STOP/DISARM、关闭时 STOP、旧会话清理、事件处理有界。
原 `test_protocol.py`/`test_vectors.py` 未删改。

### 7.3 模拟延迟对比（同一场景，软件模拟，不是现场实测）

方法：`pc_host/bench_latency.py`（已入库，`ef08407`）；对基线成功版 PC 副本与 M1 分别运行。虚拟 MCU 以 50 ms 周期主动发
STATUS（序列号 0），响应 VERSION/HEALTH/STATUS 查询、ARM/MOTION/SERVO/STOP；真实 Tk GUI 与真实 `DataWorker` 运行；
40 个 SERVO 样本/版本（1240–1760 µs 安全范围，间隔 0.8 s），默认软件斜坡 8 µs/5 ms，收尾 2.5 s；不打开任何串口、不驱动硬件。
**所有数字均为虚拟串口/软件路径结果，不能当作现场 USB 桥或机械响应延迟。**

| 指标 | V1.5.3 成功版 PC（基线） | V1.5.3M1 | 备注/判定 |
|---|---:|---:|---|
| 界面刷新率 | 9.95 Hz | **20.0 Hz** | M1 达 15–20 Hz 目标 |
| 释放→目标角度 UI 显示 P50 / P95 / 最大 | 6,493.1 / 11,505.0 / 12,117.7 ms（n=29/40） | **39.5 / 68.7 / 74.0 ms（40/40）** | M1 P95 < 150 ms 目标；基线 11 个目标未在窗口内显示 |
| UI 接收→显示（解码→应用）P50 / P95 | 55.5 / 102.9 ms（n=350） | **20.0 / 35.8 ms（n=701）** | M1 P95 < 80 ms 接收→显示目标 |
| 解码→目标 UI 显示 P50 / P95 | 67.8 / 93.1 ms（n=29） | 18.6 / 36.7 ms（40/40） | 仅 UI 段；不含 50 ms 主动帧间隔 |
| 释放→首帧目标角度解码 P50 / P95 | 6,421.9 / 11,450.4 ms（n=29） | **24.8 / 43.5 ms（40/40）** | 基线受后台积压影响 |
| 释放→ACK 解码 P50 / P95 | 6,818.0 / 11,783.6 ms（n=14/40） | **0.19 / 0.30 ms（40/40）** | 基线 26 个 ACK 未被处理 |
| 释放→ACK 日志显示 P50 / P95 | 6,884.8 / 11,818.3 ms（n=14） | 16.3 / 34.3 ms（40/40） | 日志随 UI tick 批处理 |
| 活动 STATUS 预期 / 解码 / 应用 | 703 / 233 / 232 | **701 / 701 / 700** | M1 有 1 帧被最新快照合并；无重复应用 |
| 重复应用 | 0 | 0 | — |
| 后台 STATUS 查询数（ARM 后窗口） | 350 | **0** | M1 主动流期间不轮询 |
| keepalive MOTION 最大间隔 / >200 ms 次数 | 114.3 ms / 0 | 115.4 ms / 0 | 未改变 100 ms 会话保持行为 |
| 目标输出脉宽到目标 P95 | 11,673.4 ms（n=29） | 301.7 ms（40/40） | 含 8 µs/5 ms 模拟斜坡与显示；非纯显示延迟 |
| 模拟斜坡到目标 P95 | 244.1 ms | 244.1 ms | 仅默认参数仿真，实际 `servo_slew_us` 未读取 |

**基线为何出现秒级目标延迟**：基线后台每轮只处理一条 STATUS 后 break 并固定 sleep，运行中又持续发送 STATUS 查询；
在 20 Hz 主动流下只能解码 233/703 条活动帧，并丢弃同批次后续 ACK/NAK，因此命令反馈/目标显示严重积压（29/40 目标、14/40 ACK）。
M1 连续读、同批全解析、主动流优先且只显示最新快照，因此达到 40/40 目标与 ACK、20 Hz 刷新。

**参数选择**：数值刷新先测 40 ms（另一轮 40 样本：UI 19.8 Hz、UI 应用 P95 45.3 ms、目标显示 P95 78.4 ms、
keepalive 最大 116.5 ms），再测 30 ms（上表：20.0 Hz、35.8 ms、68.7 ms、115.4 ms）；两者均未使 keepalive 超 200 ms，
30 ms 留出的延迟余量更大，故采用 30 ms。曲线保持 100 ms 重绘。

### 7.4 M1 现场状态与人工复测要求

- **本轮未做现场 M1 复测，不能声称 M1 舵机/整车验证通过。** 仅可称“软件维护候选已完成”。
- 现场复测要求：使用原 V1.5.3 RUN 固件与 M1 PC 上位机，保持同一安全行程；分别用原 V1.5.3 PC 与 M1 PC
  对比正/负/零角度动作、遥测刷新与目标/输出值、ACK/NAK、是否出现 timeout、STOP 是否正常；保存事件日志。
- PC A/B 无需重新烧录固件或重装 APK；M1 不改变控制、保护、接线或固件版本。Android M1a 需安装新 APK，
  真机验证见 §8。实际参数 `servo_slew_us`/`telemetry_ms` 仍待负责人确认；现场机械延迟/全行程/角度精度不在本次软件结论内。
- 人工复测前不合并主线、不打正式 `v1.5.3m1` 标签；成功基线标签/备份保持不动。

## 8. V1.5.3M1 → M1a Android BLE/UI 与启动兼容性维护（2026-12-14，构建与主机测试；真机待验）

### 8.1 反馈与根因（基于源码/现场截图分析，待真机确认）

- 反馈：PC M1 正常、延迟明显下降；安卓 BLE **能读状态但不能稳定操控**；PC 日志长期出现“蓝牙已连接/未连接”循环；
  安卓顶部被系统/标题条遮挡。
- **BLE 会话根因**：固件 V1.5.3 用最近有效应用帧判断 BLE owner 是否在线，`link_timeout_ms` 默认且最小 500 ms。
  旧 App 的 STATUS 轮询间隔恰为 500 ms，且 ARM 后没有心跳；轮询稍晚即 `ble_link=false`，固件降级并 `disarm_motion`，
  会话反复丢失。状态查询本身会刷新链路，因此表现为“能读状态、不能操控”和约 1 Hz 的连接/断开显示。
- **控制权根因**：现场截图里 PC 已 ARM 并持有控制权；固件同一时刻只允许一个 owner，旧 App 只显示 `NAK code 6`，
  没有释放/接管入口。该原因与 BLE 节奏问题同时存在。
- **生命周期根因**：旧 `onPause` 只发 `(0,0)` 并 `removeCallbacksAndMessages(null)`，没有 `onResume` 恢复；
  后台超过 10 s 会 hard link-loss；回前台无轮询/心跳。
- **UI 根因**：Manifest 未去 ActionBar，应用标签为乱码 `chen_bot 閬ユ帶`；targetSdk 35 强制边到边，
  `ScrollView` 未处理系统栏/刘海 inset，内容被顶部条覆盖。
- **M1 code 11 启动闪退（新反馈）**：负责人安装首个 Android M1（code 11）后点开即退出。该构建新增了 API 29/30 类/方法
  （`android.graphics.Insets`、`WindowInsets.Type`、`WindowInsetsController`、`setDecorFitsSystemWindows`、状态栏/导航栏颜色）
  并覆盖了 Manifest 主题，在旧机型/旧 ROM 上存在类校验/资源风险。M1a（code 12）撤回并移除这些引用与主题覆盖，
  恢复平台默认主题 + `requestWindowFeature` 去旧标题条；仅 Android 15+ 用旧 `WindowInsets` getter，所有新 UI 调用加 try/catch。

### 8.2 修改摘要

- 代码提交：`d1d2670`（Android BLE/UI，M1 code 11 已撤回）、`a56a086`（M1a 启动兼容性热修）；候选标签 `v1.5.3m1a-candidate`
  （PC-only 旧候选 `v1.5.3m1-candidate` 与 code 11 候选 `v1.5.3m1-candidate2` 保留为历史）。
- 状态轮询 500 → **200 ms**；ARM ACK 后 **100 ms** `MOTION` 心跳（方向/0,0，与 PC M1 一致）；方向键由统一心跳驱动；
  `BleSessionPolicy` + JVM 测试锁定 200/100/500 ms 关系。
- 遥测显示控制权与提示；PC/本地占用时按 ARM 弹“释放并接管”（DISARM→等待 STANDBY→ARM）；不改变单 owner 规则。
- 离开前台只释放蓝牙自己拥有的会话；监视 PC/本地时不发 DISARM；`onResume` 恢复 VERSION/STATUS 轮询；ARM 期间保持亮屏。
- ACK/NAK 映射命令名；`MOTION_REPLY(0x88)` 静默；NAK 给出 owner 提示。
- M1a UI：不覆盖 Manifest 主题；`requestWindowFeature(FEATURE_NO_TITLE)` 去掉旧标题条（try/catch）；标签仍为 `chen_bot 遥控`。
  移除全部 API 29/30 类/方法引用；仅 Android 15+（系统强制边到边）用 API 23 已有的 `WindowInsets` getter 加 ScrollView 安全区，
  旧版使用系统默认 fit；浅色图标用旧 flags；全部新 UI 调用有异常保护。
- 版本：M1a `1.5.3M1a` / versionCode **12**；输出 `android/chen_bot_v1.5.3m1a.apk`；旧 M1 code 11 APK 已从分支移除；
  原 `chen_bot_v1.5.3.apk` 保留；debug 签名相同，可覆盖安装。
- **未改**：固件/HEX、BLE AT/GATT 流程、协议帧、PC 工具、接线与保护参数。

### 8.3 本轮实际执行结果

| 项目 | 命令/方式 | 结果 |
|---|---|---|
| 固件/HEX 完整性 | SHA-256 核对 | HEX 仍 `A9B82E...6E3A08`；未重建、未烧录 |
| 原 APK 保留 | SHA-256 核对 | `48EEDA...986681`，未被覆盖 |
| 协议向量 | `ProtocolVectorTest pc_host\vectors.txt` | **5 条通过** |
| BLE 策略 | `BleSessionPolicyTest`（纯 JVM） | **通过**：200 ms 轮询、100 ms 心跳、500 ms 窗口、owner 判定 |
| APK 构建 | `cd android; powershell -ExecutionPolicy Bypass -File .\build.ps1` | 成功（build-tools 34.0.0 / android-35 / JDK 17.0.21.1）；仅旧 `WindowInsets` getter 的 deprecated 警告 |
| 签名/元数据 | `apksigner verify --print-certs`、`aapt2 dump badging/xmltree` | 证书同上（`4a22a956...e9989c3a`）；包 `com.chenbot.remote`、code 12、versionName 1.5.3M1a、label `chen_bot 遥控`、**无自定义 Manifest 主题** |
| API 兼容性审计 | `dexdump` 搜索 M1a `classes.dex` | `WindowInsetsController`/`WindowInsets$Type`/`android.graphics/Insets`/`setDecorFitsSystemWindows`/`setStatusBarColor`/`setNavigationBarColor` 引用均为 **0**；`getSystemWindowInsetTop` 1 处、`requestWindowFeature` 1 处 |
| APK 产物 | `android/chen_bot_v1.5.3m1a.apk` | 33,171 B；SHA-256 `B1C23512FDD32EBDFBE1E9963163463A1140210CD59E16971AC5B30814E1631C` |
| 真机启动/BLE/UI | 负责人安装测试 | **未执行**；M1 code 11 真机启动闪退已确认并撤回；本机无 adb/设备 |

### 8.4 真机复测清单（必须由负责人完成）

1. 安装 `android/chen_bot_v1.5.3m1a.apk`（code 12；同签名覆盖 code 11）；确认应用标签为 `chen_bot 遥控`，安装信息 versionName 1.5.3M1a/12。
2. **启动**：点开 App，首先确认能停留在界面、不闪退；若仍退出，记录手机型号/Android 版本、是否弹“屡次停止运行”，
   并在可用时提供 `adb logcat -d -s AndroidRuntime:E`。**启动未通过前不再评估 BLE/布局。**
3. **顶部布局**：打开 App，确认连接状态栏从系统状态栏/刘海下方开始，无标题条/文件名称条遮挡；滚动到底部不被手势栏遮挡。
4. **BLE 控制**：在 PC 不占用控制权（或使用“释放并接管”）时连接模块，观察 PC 日志 BLE 是否稳定；ARM、方向、松手归零、舵机、STOP/DISARM。
5. **PC 占用场景**：PC 已 ARM 时，安卓按 ARM 应弹“释放并接管”；确认 PC 被释放、安卓成功接管，或先手动 DISARM 再 ARM。
6. **生命周期**：ARM 后切后台/回前台，确认行为（自己拥有会话时 DISARM，回前台重新 ARM）；监视 PC 会话时切后台不应误断 PC。
7. 保存 PC 事件日志、手机型号/Android 版本；若仍出现蓝牙连接/断开循环，记录发生时段和是否处于 App 前台。
   **本次没有真机结果，不能把构建/策略测试当作 BLE 真机通过。**

## 9. V1.5.4.3 电机重启（2026-12-15，以 0949ca7 为唯一母版）

### 9.1 工作树与冻结基线

- 新 worktree/分支：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean` / `motor/v1.5.4.3-clean`；父提交 `0949ca7`（V1.5.3 成功冻结源码）。
- 成功基线复建（冻结源码 + 成功备份 hard1）：host 通过；ARM SIM/BENCH/RUN 通过；Keil RUN **0 Error/0 Warning**，`Code=63304 RO=10896 RW=164 ZI=25140`；重建 HEX 与冻结成功 HEX **SHA-256 完全一致** `A9B82E41...6E3A08`。
- 成功归档 ZIP 重新 SHA-256 核对 `FB2C584B...FFB123`；本轮从 ZIP 流式核对 `SHA256SUMS_ALL.txt` **4204 项全部匹配（0 missing/0 mismatch，4206 entries）**；bundle `739769D1...71A8D`，`git bundle verify` 通过；关键 HEX/PC/Android 哈希均匹配。旧 `_verify/extracted` 树被历史 Android 构建改写，不作为原件。
- 2026-12-15 23:13 负责人更正：此前一次负面反馈基于旧根目录工程（`motor/v1.5.4.2-recovery`，HEX `14A94EAD...`）；负责人已撤回，旧工程结果不算 V1.5.4.3。实际 V1.5.4.3 候选在桌面新路径测试：**遥控使能成功、舵机角度控制成功、电机仍不动**（F12/F13）。
- 本地 reflog/分支/tag/文件搜索未发现可确认的 V1.5.4.1 独立身份，记录为“待追溯”，未使用。

### 9.2 实际修改（仅电机范围）

- 版本：`1.5.4.3`；VERSION 三段保持 1/5/4；LCD 四段显示 V1.5.4.3；无新协议命令，PC M1/Android M1a 直接复用。
- BSP：`board_motor_set/enable` 可返回失败；CCR 预装载；自由运行编码器差值/回绕；CCR/方向/STBY/状态诊断；翻转防护；SIM 不启动 TIM5/TIM1 电机/舵机输出。
- 速度环：关闭时显式开环透传；开启但反馈无效/未就绪返回 0 + invalid，不再静默开环。
- 控制：按轮 encoder watch；stall/encoder/driver/supply/e-stop 局部锁存，只停电机保留舵机；STOP/ARM 清局部；请求 epoch/session、STOP/失权清队列、每拍 8 条；电机输出在最终仲裁后先 STBY 低再清零；最终供电/PE2/故障门控。
- **未改**：ADC init/poll/EOS/分压/阈值、NVM/param_store、继电器/舵机 PWM/斜坡/限位、通信/协议、PC/Android 源码、全局 PE2/PE3 状态机、`VERSION`/STATUS/VERSION 字节布局。
- 新增测试：`Tests/test_core.c` 的 motor contract/HAL EOS 桩/speed loop/局部 latch；`Tests/test_motor_app.c`（`Tests/fake_motor_bsp.c` + fakes）覆盖输出顺序、局部故障、供电/PE2 latch、旧 session/STOP 队列、按轮 encoder watch（未驱动轮不误判、驱动轮冻结 1 s 触发）、电源阶段 mock（K2→K1，K1→K2）。

### 9.3 实际执行结果

| 项目 | 命令 | 实际结果 |
|---|---|---|
| Host | `python Tools\build.py host` | `tests.exe`、`tests_sim.exe`、`tests_motor_app.exe` 全部通过 |
| ARM | `python Tools\build.py arm --profile all` | SIM/BENCH/RUN 全部通过 |
| Keil RUN | `UV4.exe -r MDK-ARM\...uvprojx -j0` | **0 Error/0 Warning**；`Code=64984 RO=10896 RW=176 ZI=25352` |
| HEX | Keil FromELF | 见 `V1.5.4.3_RELEASE_MANIFEST.md` 的 SHA-256/大小 |
| PC | `cd pc_host; python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive` | 冻结 M1 40 项通过（未改 PC） |
| Android | JVM `ProtocolVectorTest`、`BleSessionPolicyTest` | 5 向量通过；BLE 策略通过（未改 APK/未真机） |
| 真机/实物（F12/F13） | 负责人 | 桌面新路径 V1.5.4.3 候选：**遥控使能成功、舵机角度控制成功；电机不动**；未提供 STATUS/FAULTS/烧录 SHA/波形；其余 T17/T18 未执行 |

### 9.4 T01–T18 映射

| 编号 | 本轮软件证据 | 状态/边界 |
|---|---|---|
| T01 | 冻结基线与重建 HEX 哈希一致；成功归档/恢复包可读 | 软件通过；现场未执行 |
| T02 | actual HAL poll 语义桩：两次 poll 成功但 EOS 被清；V1.5.4.2 postcheck 会误拒；本版 ADC 原样 | 软件证据；现场波待测 |
| T03 | `tests_motor_app` 供电无效/PE2 开路：电机停/锁存、舵机保留；`chassis_motor_permit` 组合 | 软件通过；真实 ADC 正常/无效/越界待测 |
| T04 | ADC/NVM 冻结域未改；V1.5.4.2 差异审计 | 软件审计；现场参数读取待负责人 |
| T05 | 原成功 STOP/重组/控制权测试保留；新增旧 session/STOP 队列测试 | 软件通过 |
| T06 | 继电器/电源代码未改；成功基线重建一致；app fake board 验证 K2 先于 K1 与断电反序（未代表实际触点/电压） | 软件 mock 通过；真实时序/触点仍待负责人 |
| T07 | `board_motor_permille_to_ccr`/direction/range 与 16 位编码器回绕测试；实际 BSP 范围/失败返回代码 | 部分软件；无动力 PWM 待负责人 |
| T08 | `speed_loop` 开环/闭环、invalid 停止、回绕、局部 latch 控制器测试 | 软件通过；真实编码器待标定 |
| T09 | app fake-board：先 STBY 低再 CCR 清零；局部/供电/PE2/驱动失败；STOP/ARM 清锁存 | 软件通过；波形/真实负载待负责人 |
| T10 | 500 ms/10 s 原安全测试保留；SIM PWM 隔离代码；成功/候选构建 | 软件/构建通过；真实断链/看门狗待负责人 |
| T11 | 速度环 invalid、编码器自由运行回绕；旧速度残留边界 | 软件；低速/复位/真实符号待负责人 |
| T12 | 局部锁存保留舵机（safety_motion 拒绝、safety_servo 接受、app servo 继续） | 软件通过；实物舵机待负责人 |
| T13 | 旧 PC M1 协议/向量/接收/UI 测试 40 项；旧 Android 向量/策略 | 软件通过；未真机 |
| T14 | 旧 Android APK 未改；编译兼容/协议测试；无新 APK | 软件通过；真机未执行 |
| T15 | 迭代/故障/告警不阻断；成功源与候选构建/仿真 | 软件/构建通过；现场实物未执行 |
| T16 | host/ARM/Keil/PC/Android 实际构建与日志 | 通过；未烧录 |
| T17 | 冻结成功组合读档复核 | **负责人已现场确认部分**：F07–F10 电压/继电器/舵机/回传恢复；未提供独立测量细节 |
| T18 | 候选无动力/单轮/双轮/反馈/STOP | **负责人部分执行**：F12 遥控使能/舵机成功；F13 电机仍不动；无动力 PWM/方向/STBY、单双轮、编码器、STOP 未验证 |

### 9.5 未闭合项

独立电池/电源测量、ST-Link/SWD、PWM/方向/STBY 波形、电机单双轮、编码器/RPM、温升/30 min、Android 真机仍待验证；F13 电机不动的门控/硬件原因尚未定位，优先回读 STATUS/FAULTS 与 PE2/供电状态。PE2 全局策略仍为成功版历史台架行为 + 本轮电机局部门控；硬件 PB4/PB5/PB6/PB7、PC13–15、编码器电平/掉电、TB6612 端子顺序仍是带载阻断项。详见 `V1.5.4.3_MOTOR_AUDIT.md`。
