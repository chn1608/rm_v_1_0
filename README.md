# 机甲杯机器人电控 V1.5.3M1（PC 维护候选）

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：
固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。

- **维护版本：V1.5.3M1（仅 PC 上位机）**；固件 `1.5.3`、APK `1.5.3`、硬件/接线与 V1.5.3 相同。
- **成功基线**：`v1.5.3-servo-pass-20261214`（`ead9f73`）；2026-12-14 负责人实测确认 PC 有线舵机角度控制子项成功
  （仅该子项；证据与边界见 [`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §5.1）。
- **维护分支**：`maintenance/v1.5.3m1`；候选标签 `v1.5.3m1-candidate`。M1 尚待负责人现场复测，未合并主线、未建正式 `v1.5.3m1` 标签。
- **现状入口**：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)（唯一现行状态文档，冲突时以它为准）。
- **硬件依据**：[`硬件方案 V3.0`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.0.md)（V3.2 勘误优先）；接线图仍为 V1.5.3。
- **工程规范**：[`V_1.2.md`](V_1.2.md)。
- **V1.5.3 台架策略**：PE2 急停仍显示但不再拦截 ARM；PE3 只用于清硬故障，不再是 ARM 前提；
  200 ms 运动死手仅在非零运动指令期间生效，收到 `(0,0)` 立即清除，空闲不会 timeout。**上实车前需重新评估。**

> **M1 不重新烧录、不重装 APK**：固件、HEX、APK、协议、接线、参数与控制/保护全部未改。PC 工具标题/页脚为
> `V1.5.3M1`；连接后顶部仍如实显示固件 `1.5.3 · RUN`。不要用改名或改字符串伪造 M1 固件。

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（V1.5.3，未改；Keil MDK-ARM + 源码 + 工具 + 主机测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` | 正式烧录文件（V1.5.3 RUN；M1 复用，不重烧） |
| `android/` | 安卓遥控源码与 `chen_bot_v1.5.3.apk`（versionCode 10；M1 未改） |
| `pc_host/` | PC 上位机 V1.5.3M1（Python + pyserial；有线串口遥控、会话保持、主动遥测接收/度显示） |
| `docs/` | 现行工程文档（状态、协议、硬件接口、引脚、任务、验收、测试报告、PC 维护说明） |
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

# 2. 固件（本轮未改；需要重建时；输出仍为 V1.5.3，不是 M1 固件）
cd ..\chen_bot_v_1_0
python Tools\build.py host               # 主机 17 组 + SIM
# Keil: D:\keil5\UV4\UV4.exe -b MDK-ARM\chen_bot_v_1_0.uvprojx -j0

# 3. 安卓（本轮未改）
cd ..\android; powershell -ExecutionPolicy Bypass -File .\build.ps1
```

**M1 现场复测**：关闭旧 V1.5.3 上位机 → 运行 `pc_host\gui.py` → 标题 `V1.5.3M1`、连接后固件 `1.5.3 · RUN`。
舵机滑块显示“目标脉宽（松开发送）”；指标区“舵机指令角度 (°)”与“舵机输出脉宽 (µs，软件计算)”可能短时不同。
现场 A/B 与边界见 `docs/TEST_REPORT.md` §7.4。**未人工复测前，M1 只是软件维护候选。**

## V1.5.3M1 维护说明

- **只改 PC**：接收/刷新延迟、度显示、快照/事件分离、有界队列、回归测试和模拟延迟测量。固件/APK/接线/协议/参数均未改。
- **不重烧**：原 `chen_bot_v1.5.3.hex` 与 `chen_bot_v1.5.3.apk` 保留原哈希；PC 工具为 `V1.5.3M1`。
- **不改 CSV/API**：`monitor.py` 与 `protocol.py` 的 `servo_mdeg` 等字段保持兼容；仅 GUI 显示转成度。
- **成功基线不被覆盖**：标签 `v1.5.3-servo-pass-20261214` 不移动；M1 只在 `maintenance/v1.5.3m1`。
- **回滚**：从成功基线标签或本机备份 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207` 的 `_SUCCESS_RESTORE\pc_host`
  运行原 V1.5.3 上位机；无需改固件/APK。恢复步骤/哈希见备份 `BACKUP_MANIFEST.txt` 与 `_SUCCESS_RESTORE\RESTORE_STEPS.txt`。
- **模拟数据**：延迟对比来自 `pc_host/bench_latency.py` 的虚拟 MCU/模拟串口 40 样本，不是现场实物；机械响应/实际参数仍需负责人复测。

## 版本纪律

- 固件版本唯一来源仍是 `chen_bot_v_1_0/Firmware/Config/version.h`（1.5.3）；不因 M1 修改它或重造 M1 HEX。
- 维护包/PC 工具身份为 `V1.5.3M1`（GUI 标题/页脚、README、文档）；M1 的改动只在 PC 与文档/测试。
- 成功基线的 `chen_bot_v1.5.3.hex`、`chen_bot_v1.5.3.apk`、`wiring_v1.5.3.*`、`power_distribution_v1.5.3.*` 继续有效，不重画/不替换。
- M1 人工复测前不合并 `main`/`development/v1.2`，不建立正式 `v1.5.3m1` 标签。

## V1.5.3 控制策略

1. 上电默认无动力：K1/K2 断开、STBY 低、PWM 0；ARM 后才接通。
2. **ARM 会话**决定控制权；BLE/PC/本地互斥；ARM 成功才可 MOTION/SERVO。
3. **急停 PE2 仅显示**：不再产生 `FAULT_ESTOP`，不再阻止 ARM；硬件 NC1（若保留接线）仍会
   物理切断 13 V 线圈。
4. **PE3 再使能**：不再作为 ARM 前提；仍用于清除链路/电源等硬故障。
5. 200 ms 运动死手（仅非零运动指令期间；收到 `(0,0)` 清除）、300 ms 舵机超时、500 ms / 10 s 两段断链降级。
6. 电压窗口、堵转限时、编码器监视、看门狗保留。
7. `V1.5.3` 是台架放宽版；上实车前必须重新评估并恢复急停/再使能策略。
8. AI 不烧录、不带载、不伪造测试数据；烧录与实车验证由负责人执行。

## 未闭合项

见 [`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、[`docs/OPEN_QUESTIONS.md`](docs/OPEN_QUESTIONS.md) 与
[`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §5/§7：

- **V1.5.3M1 现场 A/B**：同一台 V1.5.3 RUN 板、同一安全行程，对比原 V1.5.3 与 M1 上位机的舵机动作、刷新、
  ACK/NAK、timeout 与 STOP；**尚未执行**。M1 不是硬件验证通过。
- 已有进展：PC 有线舵机角度控制子项已实测（2026-12-14）；PC 方向/STOP/断链、PE2 只显示/PE3 清硬故障实测、
  待机 ARM 与会话保持、底盘电机与编码器、IMU 读数、电压两点标定、堵转温升、BLE 真机遥控、30 min 连续运行等仍待验。
- 现场实际 `servo_slew_us`、`telemetry_ms`、舵机限位等参数未读取；上实车安全策略未恢复。
