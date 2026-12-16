# 电机开发版本 · 机甲杯机器人电控 V1.5.4.5m1 改进版（基于 V1.5.3 成功基线）

> ## 当前状态（2026-12-16）：V1.5.4.5m1 改进版；V1.5.4.4 永久废除
>
> - 本版从 **V1.5.3 成功冻结基线 `0949ca7`** 新起（分支 `motor/v1.5.4.5`）；**不包含 V1.5.4.4 任何代码**。
> - V1.5.4.5 已实测：V1.5.3 标准下全部功能正常，LCD 显示 V1.5.4.5，RST 0x12 正常；电机页方向/使能当时显示未知，指令/占空比/转速为 0，故障码正常（F20）。
> - **V1.5.4.5m1 只补电机页方向/使能显示并把版本标识加 m1**；运动控制、安全、启动、ADC/NVM、继电器/舵机、协议、PC/Android 均未改；**不增加额外安全限制**。
> - 工程入口仍为 **ARM MDK**：`chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`；`CreateHexFile=0`，不交付 HEX。
> - **V1.5.4.5m1 尚未现场复测**；现场按 [`docs/V1.5.4.5m1_FIELD_TEST_CARD.md`](docs/V1.5.4.5m1_FIELD_TEST_CARD.md) 验证（LCD 应显示 `V1.5.4.5m1`；未 ARM 时方向=停止、使能=禁用，不再未知；ARM+MOTION 后再看指令/输出）。异常回退 V1.5.3（[`docs/V1.5.3_RECOVERY_CARD.md`](docs/V1.5.3_RECOVERY_CARD.md)）。
> - 现行状态：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)；m1 清单：[`docs/V1.5.4.5m1_RELEASE_MANIFEST.md`](docs/V1.5.4.5m1_RELEASE_MANIFEST.md)；事故记录：[`docs/V1.5.4.4_INCIDENT_REPORT.md`](docs/V1.5.4.4_INCIDENT_REPORT.md)。
> - 本文件夹已整合为“电机开发版本”：活动工程/构建为 V1.5.4.5m1；旧 V1.5.4.4/V1.5.4.5/V1.5.3 构建产物已移出活动目录；V1.5.3 成功 HEX 放在 `recovery\V1.5.3\`，事故证据放在 `docs\evidence\`。
>
> 以下正文为 V1.5.3M1 / V1.5.3 历史说明；硬件、接线、PC M1/Android M1a 仍沿用 V1.5.3 冻结组合。

## 历史版本：V1.5.3M1 / Android M1a（PC + Android 维护候选）

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：
固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。

- **维护版本：PC `V1.5.3M1` + Android `V1.5.3M1a`（BLE/UI 维护 + 启动兼容性热修）**；固件 `1.5.3`、硬件/接线与 V1.5.3 相同。
- **成功基线**：`v1.5.3-servo-pass-20261214`（`ead9f73`）；2026-12-14 负责人实测确认 PC 有线舵机角度控制子项成功
  （仅该子项；证据与边界见 [`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §5.1）。原成功产物
  `chen_bot_v1.5.3.hex`、`chen_bot_v1.5.3.apk` 保留，不覆盖。
- **维护分支**：`maintenance/v1.5.3m1`；当前候选标签 `v1.5.3m1a-candidate`（`v1.5.3m1-candidate2` 的 Android code 11 启动闪退，已撤回；`v1.5.3m1-candidate` 为更早 PC-only 候选）。
  M1/M1a 尚待负责人现场复测（PC + Android BLE/UI），未合并主线、未建正式 `v1.5.3m1` 标签。
- **现状入口**：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)（唯一现行状态文档，冲突时以它为准）。
- **硬件依据**：[`硬件方案 V3.0`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.0.md)（V3.2 勘误优先）；接线图仍为 V1.5.3。
- **工程规范**：[`V_1.2.md`](V_1.2.md)。
- **V1.5.3 台架策略**：PE2 急停仍显示但不再拦截 ARM；PE3 只用于清硬故障，不再是 ARM 前提；
  200 ms 运动死手仅在非零运动指令期间生效，收到 `(0,0)` 立即清除，空闲不会 timeout。**上实车前需重新评估。**

> **重烧/重装说明**：**固件不重烧**（无任何固件/HEX/协议/接线/参数改动，成功后 `chen_bot_v1.5.3.hex` 继续用）。
> PC 工具为 `V1.5.3M1`（无需重装，重启即可）。Android 端因 BLE 会话与顶部遮挡修复，需安装新的
> `android/chen_bot_v1.5.3m1a.apk`（1.5.3M1a / versionCode 12）；原 `chen_bot_v1.5.3.apk` 保留可回退。
> **M1a 是 code 11 启动闪退后的兼容性重建**：移除了 Android API 29/30 类引用和 Manifest 主题覆盖，改用平台默认主题 +
> `requestWindowFeature` 去掉旧标题条；旧版 M1 code 11 不再分发（历史 tag 保留）。PC/固件未变。
> PC 工具版本为 `V1.5.3M1`、Android 为 `1.5.3M1a`；连接后显示的固件版本仍如实为 `1.5.3 · RUN`。

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（V1.5.3，未改；Keil MDK-ARM + 源码 + 工具 + 主机测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` | 正式烧录文件（V1.5.3 RUN；M1 复用，不重烧） |
| `android/` | 安卓源码；成功版 `chen_bot_v1.5.3.apk`（1.5.3 / code 10，保留）＋ M1a `chen_bot_v1.5.3m1a.apk`（1.5.3M1a / code 12） |
| `pc_host/` | PC 上位机 V1.5.3M1（Python + pyserial；主动遥测接收、度显示、有线遥控） |
| `docs/` | 现行工程文档（状态、协议、硬件接口、引脚、任务、验收、测试报告、PC/安卓维护说明） |
| `diag_photo/` | 接线图与配电图（`wiring_v1.5.3`、`power_distribution_v1.5.3`；M1 硬件相同） |
| `hard1/` | 原厂资料与厂商库（只读，不进 Git：HAL / CMSIS / FreeRTOS / 手册） |

## 构建依赖

厂商库不进 Git（`hard1/` 约 2.4 GB）。克隆后需把原厂 `mc02_control` 放到
`hard1/hard_lib_1/MC02_data/mc02_control/`，Keil 工程与脚本按相对路径引用，
路径清单见 [docs/DEBUG_GUIDE.md](docs/DEBUG_GUIDE.md#0-构建依赖不在-git-内)。

## 快速开始

```powershell
# 1. M1 PC 上位机（使用已验证的 V1.5.3 固件；无需重新烧录）
cd pc_host
python gui.py            # 图形界面，标题应为 “chen_bot V1.5.3M1 上位机”
python gui.py --demo     # 无硬件演示
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v   # 40 项 PC 回归
python bench_latency.py --pc-host . --out m1.json                              # 模拟延迟基准（不开串口）

# 2. M1a 安卓 APK（BLE 会话保持 + 顶部安全区；code 11 闪退后的兼容性重建）
cd ..\android
powershell -ExecutionPolicy Bypass -File .\build.ps1     # 输出 chen_bot_v1.5.3m1a.apk (code 12 / 1.5.3M1a)
# 安装 android\chen_bot_v1.5.3m1a.apk；旧 chen_bot_v1.5.3.apk 保留用于回滚
# 协议向量 + BLE 策略测试命令见 docs/ANDROID.md §6

# 3. 固件（本轮未改；需要重建时；输出仍为 V1.5.3，不是 M1 固件）
cd ..\chen_bot_v_1_0
python Tools\build.py host               # 主机 17 组 + SIM
# Keil: D:\keil5\UV4\UV4.exe -b MDK-ARM\chen_bot_v_1_0.uvprojx -j0
```

**现场复测**：关闭旧上位机/旧 APK → 运行 PC M1 与新的 Android M1a APK。PC 标题 `V1.5.3M1`、连接后固件 `1.5.3 · RUN`；
Android 标签应为 `chen_bot 遥控`、版本 1.5.3M1a/12。Android 在 PC 占用控制权时按 ARM 会提示“释放并接管”，
或先 DISARM 再 ARM。Android 的 BLE 控制与顶部布局**未在本次真机验证**，边界见 `docs/TEST_REPORT.md` §8。

## V1.5.3M1 维护说明

- **PC 只改接收/显示**：主动遥测连续读、回退查询、最新快照/事件分离、30 ms 数值/100 ms 曲线、度显示、目标/输出区分；
  100 ms keepalive、零/非零运动、STOP/DISARM、断线/关闭清理保留。
- **Android 只改 BLE 会话/UI**：状态轮询 500→200 ms；ARM 后 100 ms `MOTION` 心跳；方向键由统一心跳驱动；
  PC/本地占用时提供“释放并接管”；离开前台只释放蓝牙自己的会话；去掉 ActionBar、修正乱码标签、API 30+ 边到边顶部/底部安全区。
- **M1a 启动兼容性热修**：M1 code 11 在真机点开即退出；M1a 移除了全部 Android API 29/30 类/方法引用（`Insets`、
  `WindowInsets.Type`、`WindowInsetsController`、`setDecorFitsSystemWindows`、状态栏/导航栏颜色设置）及 Manifest 主题覆盖，
  恢复平台默认主题并用 `requestWindowFeature` 去标题条；仅 Android 15+ 用旧版 `WindowInsets` getter 加安全区，旧版用系统默认 fit；
  所有新 UI 调用都有 try/catch 保护。**M1a 尚未真机验证启动/BLE。**
- **固件/HEX/协议/接线/参数/保护/PC 工具**不变；无 M1 固件；原成功 APK 保留；M1a 安卓 APK 用同 debug 签名覆盖安装。
- **不改 CSV/API**：`monitor.py` 与 `protocol.py` 的 `servo_mdeg` 等字段保持兼容（毫度）；仅 GUI 显示转度。
- **成功基线不被覆盖**：标签 `v1.5.3-servo-pass-20261214` 不移动；M1 只在 `maintenance/v1.5.3m1`。
- **回滚**：PC 从成功基线标签或备份 `_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3；Android 可回装 `chen_bot_v1.5.3.apk`（同签名）；
  固件/HEX 不需要改。恢复步骤见备份 `BACKUP_MANIFEST.txt` / `_SUCCESS_RESTORE\RESTORE_STEPS.txt`。
- **模拟数据**：PC 延迟对比来自 `pc_host/bench_latency.py` 的虚拟 MCU/模拟串口 40 样本，不是现场实物；
  Android BLE/UI 修复也仅经过构建、协议向量、策略测试，需负责人真机复测。

## 版本纪律

- 固件版本唯一来源仍是 `chen_bot_v_1_0/Firmware/Config/version.h`（1.5.3）；不因 M1 修改它或重造 M1 HEX。
- 维护包身份：PC 工具 `V1.5.3M1`、Android `1.5.3M1a`（code 12）；固件版本仍 1.5.3，连接显示不变。
- 成功基线的 `chen_bot_v1.5.3.hex`、`chen_bot_v1.5.3.apk`、`wiring_v1.5.3.*`、`power_distribution_v1.5.3.*` 继续有效，不重画/不替换。
- M1/M1a 人工复测前不合并 `main`/`development/v1.2`，不建立正式 `v1.5.3m1` 标签。

## V1.5.3 控制策略

1. 上电默认无动力：K1/K2 断开、STBY 低、PWM 0；ARM 后才接通。
2. **ARM 会话**决定控制权；BLE/PC/本地互斥；ARM 成功才可 MOTION/SERVO。
3. **急停 PE2 仅显示**：不再产生 `FAULT_ESTOP`，不再阻止 ARM；硬件 NC1（若保留接线）仍会物理切断 13 V 线圈。
4. **PE3 再使能**：不再作为 ARM 前提；仍用于清除链路/电源等硬故障。
5. 200 ms 运动死手（仅非零运动指令期间；收到 `(0,0)` 清除）、300 ms 舵机超时、500 ms / 10 s 两段断链降级。
6. 电压窗口、堵转限时、编码器监视、看门狗保留。
7. `V1.5.3` 是台架放宽版；上实车前必须重新评估并恢复急停/再使能策略。
8. AI 不烧录、不带载、不伪造测试数据；烧录与实车验证由负责人执行。

## 未闭合项

见 [`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、[`docs/OPEN_QUESTIONS.md`](docs/OPEN_QUESTIONS.md) 与
[`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §5/§7/§8：

- **M1 现场 A/B**：同一台 V1.5.3 RUN 板、同一安全行程，对比原 V1.5.3 与 M1 上位机的舵机动作、刷新、ACK/NAK、timeout 与 STOP；
  **尚未执行**。PC M1 不是硬件验证通过。
- **M1a 安卓真机**：安装 `chen_bot_v1.5.3m1a.apk`，验证能正常启动、BLE ARM/方向/舵机/STOP、PC 日志蓝牙连接稳定、PC owner 接管、
  切后台/回前台、以及顶部不再被系统条遮挡；**尚未执行**。BLE 真机遥控仍不能算通过。
- 已有进展：PC 有线舵机角度控制子项已实测（2026-12-14）；PC 方向/STOP/断链、PE2 只显示/PE3 清硬故障实测、
  待机 ARM 与会话保持、底盘电机与编码器、IMU 读数、电压两点标定、堵转温升、30 min 连续运行等仍待验。
- 现场实际 `servo_slew_us`、`telemetry_ms`、`link_timeout_ms`、舵机限位等参数未读取；上实车安全策略未恢复。
