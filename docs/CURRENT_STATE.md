# 现行工程状态 · V1.5.3

更新：2026-12-14　｜　唯一现行状态文档：本文与其他文档冲突时，以本文为准。
基线：V1.5.2（`370ed65`）。成功基线：`v1.5.3-servo-pass-20261214`（`ead9f73`）；维护分支：`maintenance/v1.5.3m1`。
配套：[`HARDWARE_INTERFACE.md`](HARDWARE_INTERFACE.md)、
[`PROTOCOL.md`](PROTOCOL.md)、[`TEST_REPORT.md`](TEST_REPORT.md)、[`DEBUG_GUIDE.md`](DEBUG_GUIDE.md)。

## 1. 一句话状态

V1.5.3 是**台架放宽版**：在 V1.5.2 基础上保留其全部功能（V3.2 C01、BMI088 修正、PC 有线遥控、
BLE 全部功能），并按台架需求解除急停的软件联锁：

- **PE2 急停输入仍采样、仍显示，但不再锁存 `FAULT_ESTOP`、不再阻止 ARM。**
- **PE3 再使能不再是 ARM 的前提**；它只用于清除已经锁存的硬故障（链路丢失、电源、
  互锁、看门狗等）。
- **V1.5.3：200 ms 运动死手只在非零运动指令期间运行**；收到 `(0,0)` 立即清除，
  ARM 后空闲不会 timeout。PC 上位机虽然仍每 100 ms 发 `MOTION(0,0)`，但零指令不再启动死手。
- 接线、引脚不变；急停、再使能的物理接线保持原样。若急停 NC1 仍串在 13 V 线圈回路里，
  按下急停仍会**硬件**切断 K1/K2 线圈，软件不参与。

> 本版按台架实验需求放宽；如果要上实车，必须重新恢复/评估急停与再使能策略。

## 1.1 已完成实物里程碑（2026-12-14）

- 负责人现场实测并回执：**V1.5.3 PC 有线舵机角度控制子项成功**。PC 下发 SERVO 后 LD-220MG 作出相应动作，
  固件 STATUS 回传指令角度与输出脉宽并在 PC 显示。
- 现场截图数据（本地留存，未上传）：V1.5.3 RUN、COM10 / 115200 / 协议 0x10、远程、PC 控制权、动力已接通、
  母线 14.62 V、遥测脉宽 1760 µs、指令角度 23400 m°（+23.4°）、左右轮 0‰ / 0 rpm、有效帧 36029 / 错误帧 0、
  最大循环 120 µs、运行 1944 s、K1/K2 后电压未装配；滑块本地值 1610 µs 与该帧遥测不同，历史事件区曾见 code 5。
  截图只能证明当时显示状态，不能据此断言历史 NAK 已消失或滑块差异的唯一原因。
- **边界**：本次只证明 PC 有线舵机指令响应与回传显示；底盘电机、编码器、BLE 真机遥控、PC 方向/STOP、
  急停/PE3、断链、空闲保持、舵机全行程/机械中位/角度精度/负载均未验收。LD-220MG 无位置反馈，
  回传不是独立机械测量。
- 成功基线：`ead9f73` / 标签 `v1.5.3-servo-pass-20261214`（已推送）；备份目录
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（本地，不入库）。完整证据见 `TEST_REPORT.md` §5.1。
- 现场参数 `servo_slew_us`、`telemetry_ms`、限位等未读取，**待负责人确认**；未自动烧录/读取/改写 Flash。

## 2. 版本与交付物

| 项目 | 版本 | 产物 |
|---|---|---|
| 固件 | 1.5.3（`CHEN_FW_VERSION_*`） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` |
| Keil 工程 | Define `CHEN_FW_VERSION_STR="1.5.3"`，`CHEN_PROFILE=3`（RUN） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v_1_0.uvprojx` |
| LCD | `V1.5.3` | `HMI_VERSION = CHEN_FW_VERSION_CODE` |
| 安卓 | versionName `1.5.3` / versionCode `10` / targetSdk 35 | `android/chen_bot_v1.5.3.apk` |
| PC 上位机 | `1.5.3`（监测 + 有线遥控 + 会话保持） | `pc_host/gui.py`、`pc_host/monitor.py` |
| 接线图 | `V1.5.3` | `diag_photo/wiring_v1.5.3.pdf/.png` |
| 配电图 | `V1.5.3` | `diag_photo/power_distribution_v1.5.3.pdf/.png` |

## 3. 报错码与“看不懂的状态词”（对截图）

LCD 实拍显示：`急停 未触发`、`故障码 正常`、`IMU 正常`、`系统状态 待机`、
`控制模式 无控制权`、`动力使能 已关闭`。这说明**急停已经解除、没有故障，只是还没有 ARM**。

| 上位机字样 | 含义 | V1.5.3 处理 |
|---|---|---|
| `NAK：reenable (code 7)` | 固件版本 ≤1.5.1 时：ARM 需要先按 PE3 再使能（未按/已过期/已使用） | 1.5.3 从待机 ARM 不再需要 PE3；只有硬故障锁存时才返回 7，按 PE3 清除即可 |
| `NAK：not-armed (code 5)` | 没有有效的 ARM 会话，MOTION/SERVO 被拒 | 1.5.3：ARM 后空闲/松开方向不会因 200 ms 无 MOTION 掉线（`(0,0)` 清除死手）；若仍见到 5，说明会话已因 STOP/断链/硬故障结束 |
| `ACK MOTION: 尚未 ARM…`（实际是 NAK） | 1.5.2 的日志前缀 bug：NAK 也写成 ACK | 1.5.3 改为 `NAK MOTION`；code 5 表示没有 ARM 会话，不是 ACK |
| `故障 0x00000008 (timeout)` / 中控屏同报 | 旧 1.5.2 把 200 ms 死手从第一次 MOTION 起算；PC keepalive 的 `(0,0)` 会启动计时；GUI/串口短暂停顿 >200 ms 即超时 | 1.5.3：只有非零运动指令才启用死手，`(0,0)` 清除；空闲不再 timeout，驱动中断仍保留 200 ms 保护 |
| `ACK：命令已执行`（无命令名） | 1.5.1 的上位机没有记录是哪个命令的 ACK | 1.5.3 改为 `ACK ARM` / `ACK STOP` / `ACK PING` 等；NAK 也带命令名 |
| `错误: 'H' format requires 0 <= number <= 65535` | PC 把有符号舵机角度（<1500us 为负）按无符号打包，轮询线程异常，GUI 自动发 STOP 并断开 | 1.5.3 PC 端已修复：直接使用有符号字段；新增负角度回归测试；断线时顶部状态清零 |
| `再使能已确认（60 s 内有效）` | 1.5.1 中 PE3 按过一次，ARM 需在 60 s 内完成 | 1.5.3 不需要按 PE3 就能 ARM；此提示不再显示 |
| `系统状态 standby` / `控制权 none` | 未 ARM 的待机状态，当前没有控制端拥有权限 | 1.5.3 显示为 `待机` / `无控制权`；ARM 成功后控制权变为 `PC` 或 `蓝牙` |
| `动力断开` | 没有 ARM 会话，K1/K2 处于断开；不是急停故障 | 1.5.3 显示“动力未接通（未 ARM）”；ARM 成功后变为“动力已接通” |
| `急停正常` | PE2 急停触点闭合（未触发）；不是报错 | 1.5.3 显示为“急停正常（仅显示）”，不再要求它参与 ARM |
| LCD `急停 未触发` / `故障码 正常` | 急停和故障码都正常 | 继续保持：V1.5.3 不再因急停产生 `FAULT_ESTOP` |

**`没有控制权` 的意思**：`owner = none`，即当前没有本地/蓝牙/PC 控制端拥有 ARM 会话。
点 ARM 成功后，`owner` 变为 `pc` 或 `ble`，状态变为 `remote`，动力接通，才可发 MOTION。

**为什么 ARM 后也会出现 0x00000008 timeout**：1.5.1 在 ARM 时就开始 200 ms 计时；
1.5.2 改为第一次 MOTION 后开始，但 PC 上位机的 `MOTION(0,0)` keepalive 也算 MOTION。
只要 GUI 或串口停顿 >200 ms，中控屏和上位机就会同时报 timeout，随后 MOTION 变成 `NAK 5`。
V1.5.3 改为**只有非零运动指令才启用死手**，收到 `(0,0)` 清除；空闲会话不再退出，
同时保持“非零运动中断 200 ms 就停”的保护。

## 4. V1.5.3 改动

### 固件

- `safety_step()`：删除急停锁存分支；`in.estop` 仅用于 LCD/STATUS 显示。
- `safety_arm()`：删除 PE2 急停检查和 PE3 再使能门限。
- `Safety` 的 `motion_timeout_armed` 只在非零 MOTION 时置位，`(0,0)` 或下一次 ARM 清零；空转不 timeout。
- `app.c`：PE3 仍可清除硬故障（调用 `safety_reenable(..., true, ...)`）；e-stop 不再参与。
- `debug_service.c`：ARM 失败时区分“硬故障锁存（NAK 7）”与“链路/电压/权限等（拒绝或状态错误）”。
- 版本 1.5.3；接线、参数表、协议帧、STATUS/VERSION 布局都不变。

### PC 上位机

- ARM 成功即启动 100 ms 会话保持；方向键松开后继续发 `MOTION(0,0)`，直到 STOP/DISARM/
  断链/硬故障。
- ACK/NAK 带命令名（`ACK ARM`、`NAK ARM`、`ACK STOP` 等）。
- 状态、控制权显示中文化：`待机`/`远程`、`无控制权`/`PC` 等；提示语按固件版本切换。
- 1.5.3 固件下隐藏“再使能已确认”，急停显示“仅显示/不拦截”。
- 修复负舵机角度解码：1100us 等低于中位的状态不再触发 `'H' format` 异常/自动断开；
  断线时顶部动力/急停状态与固件版本清零。
- 1.5.3：NAK 日志前缀修正；PC 窗口事件会显示固件版本，避免与上位机版本混淆。

### 安卓

- versionCode 10 / versionName 1.5.3。
- 1.5.3 固件下急停行显示“仅显示/不拦截”，不再显示“可再使能”。
- BLE 原有扫描/连接/ARM/方向/舵机/STOP 全部保留。

## 5. 仍然保留的保护

| 保护 | 状态 |
|---|---|
| 上电无动力（K1/K2 断开、STBY 低、PWM 0） | 保留 |
| ARM 会话、控制权互斥、session 递增 | 保留 |
| MOTION 200 ms 死手（仅非零运动指令期间） | 保留 |
| SERVO 300 ms 超时、保持脉宽 | 保留 |
| 500 ms / 10 s 两段断链监督（按 owner 链路） | 保留 |
| 电压窗口（PC4 母线） | 保留 |
| 堵转限时、编码器监视、IWDG | 保留 |
| 硬故障锁存与 PE3 清除 | 保留 |
| 急停 PE2 软件联锁 | **V1.5.3 取消（仍显示）** |
| PE3 作为 ARM 前置条件 | **V1.5.3 取消（仅硬故障清除）** |

## 6. 构建与测试结果（本次实际执行）

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error / 0 Warning**，Code 63,304 / RO 10,896 / RW 164 / ZI 25,140 |
| ARM SIM / BENCH / RUN | `python Tools\build.py arm --profile all` | 通过，无警告 |
| 主机单元测试 + SIM | `python Tools\build.py host` | 17 组 + SIM 契约通过（新增 ARM 无需 PE3、急停不锁存、待机 ARM 不超时、硬故障 NAK 7 回归、`(0,0)` 清除死手） |
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | 15 项通过（ACK 带序列号、负舵机角度） |
| 安卓构建 | `powershell -File android\build.ps1` | 通过；`aapt2`：`com.chenbot.remote` versionCode 10 / versionName 1.5.3 |
| 安卓向量 | 桌面 JVM 跑 `pc_host\vectors.txt` | 5 条通过 |
| PC GUI 冒烟 | Tk 窗口 + 模拟链路 | 状态/控制权中文显示、ARM 后 100 ms 保持、STOP 后停止保持、断线清状态、NAK 前缀，通过 |

## 7. 交付产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1_0/MDK-ARM/chen_bot_v1.5.3.hex` | 209,220 B | `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| `android/chen_bot_v1.5.3.apk` | 29,075 B | `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681` |
| `diag_photo/wiring_v1.5.3.png` | 452,683 B | `9257BA16B8BB630DDEC47DEA556FC2D141BBF68F457B2509AB15781A832EB82B` |
| `diag_photo/power_distribution_v1.5.3.png` | 304,363 B | `2975748F071046A92273F7464804B40872B67959EC0276F1885D445E0068C18B` |

## 8. 使用方式（当前接线不变）

1. ST-Link 烧 `chen_bot_v1_0/MDK-ARM/chen_bot_v1.5.3.hex`；LCD 软件版本应为 `V1.5.3`。
2. 串口仍为 PA9/PA10、115200 8N1、3.3 V TTL，桥 VCC 不接。
3. **直接点 ARM** 即可；不需要按 PE3，也不需要把 PE2 短到 GND。你的现有急停/再使能接线可以保留。
4. ARM 成功后控制权显示 `PC`，状态 `远程`，动力接通；按住方向键驾驶，松开后上位机保持会话。
5. 按 STOP/DISARM 或在窗口关闭时退出；断链仍按 500 ms/10 s 两段处理。
6. 如果遇到硬故障锁存（状态 `故障`），排除原因后按车上绿色 PE3 清除，再 ARM。
7. 急停触点状态仍会显示在 LCD/上位机；它不再拦截 ARM。若急停 NC1 串在 13 V 线圈中，按下急停仍会硬件释放继电器。

## 9. 仍需验证（除已确认的舵机子项）

1. PC 已显示 V1.5.3 RUN（2026-12-14）；LCD 版本、VERSION 应答 1/5/3、功能位 bit3（relay）= 0 的完整独立核对仍待做。
2. PE2 断开时 LCD/上位机只显示急停触发，ARM 仍成功（V1.5.3 的核心验收项）。
3. PE3 不按也能 ARM；硬故障锁存后按 PE3 能清除。
4. ARM 后受控空闲、发过 `(0,0)` 或松开方向超过 200 ms 仍保持；只有非零运动中断才报 0x8。截图中的 1944 s 运行时间不能替代本项。
5. PC 拔线：500 ms 停运动、10 s 断电锁存；BLE 急停/断链回归。
6. IMU 读数、电压窗口、堵转、编码器、30 min 连续运行。
7. 急停 NC1 硬件切断仍按现有接线工作（软件不参与）。
8. 底盘电机/编码器、BLE 真机遥控、PC 方向/STOP、舵机全行程/机械中位/角度精度/负载特性。

## 10. 规则

- AI 不烧录、不带载、不伪造测试结果；实物验证由负责人完成。
- 2026-12-14 舵机实物成功只覆盖 PC 有线舵机指令响应子项；不得外推为无线对频、底盘、全行程精度或整车安全验收。
- 成功基线 `v1.5.3-servo-pass-20261214` 不可移动；维护只在 `maintenance/v1.5.3m1` 进行，未人工复测不合并主线、不覆盖成功产物。
- 备份与回滚：本机桌面 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（含 `.git` 与 `_SUCCESS_RESTORE`），恢复步骤与哈希清单见备份 `BACKUP_MANIFEST.txt` 及 `DEVELOPMENT_STATUS.md` §9。
- V1.5.3 的急停/再使能放宽只针对台架；上实车前重新评估。
- 版本号统一：固件 1.5.3、APK 1.5.3/10、上位机/文档/文件名 1.5.3。
