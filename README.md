# 机甲杯机器人电控 V1.5.3

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：
固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。

- **当前版本：V1.5.3**（固件 `1.5.3`、APK `1.5.3`、上位机 `1.5.3`）
- **2026-12-14 实物里程碑**：V1.5.3 PC 有线舵机角度控制已由负责人实测成功（仅舵机指令响应子项；证据与边界见 [`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §5.1）。
- **成功基线**：`v1.5.3-servo-pass-20261214`（`ead9f73`）；M1 维护在 `maintenance/v1.5.3m1`，不移动成功基线。
- **现状入口：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)**（唯一现行状态文档，冲突时以它为准）
- **硬件依据：[`硬件方案 V3.0`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.0.md)**（V3.2 勘误优先）
- **工程规范：[`V_1.2.md`](V_1.2.md)**
- **V1.5.3 台架策略**：PE2 急停仍显示但不再拦截 ARM；PE3 只用于清硬故障，不再是 ARM 前提；
  200 ms 运动死手仅在非零运动指令期间生效，收到 `(0,0)` 立即清除，空闲不会 timeout。**上实车前需重新评估。**

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（Keil MDK-ARM + 源码 + 工具 + 主机测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` | 正式烧录文件（V1.5.3，RUN 配置） |
| `android/` | 安卓遥控源码与 `chen_bot_v1.5.3.apk`（versionCode 10） |
| `pc_host/` | PC 上位机（Python + pyserial，含**有线串口遥控**与会话保持） |
| `docs/` | 现行工程文档（状态、协议、硬件接口、引脚、任务、验收、测试报告） |
| `diag_photo/` | 接线图与配电图（`wiring_v1.5.3`、`power_distribution_v1.5.3`） |
| `hard1/` | 原厂资料与厂商库（只读，不进 Git：HAL / CMSIS / FreeRTOS / 手册） |

## 构建依赖

厂商库不进 Git（hard1/ 约 2.4 GB）。克隆后需把原厂 mc02_control 放到
hard1/hard_lib_1/MC02_data/mc02_control/，Keil 工程与脚本按相对路径引用，
路径清单见 [docs/DEBUG_GUIDE.md](docs/DEBUG_GUIDE.md#0-构建依赖不在-git-内)。

## 快速开始

```powershell
# 1. 固件：用 Keil µVision 打开工程并编译（或命令行）
#    chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx
D:\keil5\UV4\UV4.exe -b chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx -j0
#    产物：build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex
#    交付：MDK-ARM\chen_bot_v1.5.3.hex

# 2. 主机单元测试（GCC，17 组用例 + SIM 契约）
cd chen_bot_v_1_0; python Tools\build.py host

# 3. 三配置固件构建（SIM / BENCH / RUN，armcc）
python Tools\build.py arm --profile all

# 4. 安卓 APK（无 Gradle：aapt2 → javac → d8 → zipalign → apksigner）
cd ..\android; powershell -ExecutionPolicy Bypass -File .\build.ps1

# 5. PC 上位机与协议测试
cd ..\pc_host; python gui.py            # 图形界面
python monitor.py --list-ports       # 列出串口
python -m unittest test_protocol test_vectors -v
```

## 版本纪律

- `chen_bot_v_1_0/Firmware/Config/version.h` 是**唯一版本来源**，数字与字符串必须一致。
- Keil 工程 Define、LCD 显示、VERSION 应答（`0x8B`）、APK `versionName`、上位机页脚、
  文档与交付文件名全部跟随它。
- 交付文件只保留当前版本：`chen_bot_v1.5.3.hex`、`chen_bot_v1.5.3.apk`、
  `wiring_v1.5.3.pdf/.png`、`power_distribution_v1.5.3.pdf`。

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

见 [`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md) 与 [`docs/OPEN_QUESTIONS.md`](docs/OPEN_QUESTIONS.md)：
PC 有线遥控的**舵机角度控制子项已实测**（2026-12-14，见 TEST_REPORT §5.1）；PC 方向/STOP/断链、
PE2 只显示/PE3 清硬故障实测、待机 ARM 与会话保持、底盘电机与编码器、IMU 读数、电压两点标定、
堵转温升、BLE 真机遥控、30 min 连续运行等仍待验。这些都需要实物，不影响软件构建与静态验证。
