# 机甲杯机器人电控 V1.5.1

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：
固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。

- **当前版本：V1.5.1**（固件 `1.5.1`、APK `1.5.1`、上位机 `1.5.1`）
- **现状入口：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)**（唯一现行状态文档，冲突时以它为准）
- **硬件依据：[`机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.0.md`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.0.md)**
- **V3.2 勘误：PA4/PA6 只在 24Pin 摄像头座，K1/K2 不做电压回读（V3.2 C01）**
- **工程规范：[`V_1.2.md`](V_1.2.md)**

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（Keil MDK-ARM + 源码 + 工具 + 主机测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.1.hex` | 正式烧录文件（V1.5.1，RUN 配置） |
| `android/` | 安卓遥控源码与 `chen_bot_v1.5.1.apk` |
| `pc_host/` | PC 上位机（Python + pyserial，含**有线串口遥控**） |
| `docs/` | 现行工程文档（状态、协议、硬件接口、引脚、任务、验收、测试报告） |
| `diag_photo/` | 接线图与配电图（`wiring_v1.5.1`、`power_distribution_v1.5.1`） |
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

# 2. 主机单元测试（GCC，16 组用例）
cd chen_bot_v_1_0; python Tools\build.py host

# 3. 三配置固件构建（SIM / BENCH / RUN，armcc）
python Tools\build.py arm --profile all

# 4. 安卓 APK（无 Gradle：aapt2 → javac → d8 → zipalign → apksigner）
cd android; powershell -ExecutionPolicy Bypass -File .\build.ps1

# 5. PC 上位机与协议测试
cd pc_host; python gui.py            # 图形界面
python monitor.py --list-ports       # 列出串口
python -m unittest test_protocol test_vectors -v
```

## 版本纪律

- `chen_bot_v_1_0/Firmware/Config/version.h` 是**唯一版本来源**，数字与字符串必须一致。
- Keil 工程 Define、LCD 显示、VERSION 应答（`0x8B`）、APK `versionName`、上位机页脚、
  文档与交付文件名全部跟随它。
- 交付文件只保留当前版本：`chen_bot_v1.5.1.hex`、`chen_bot_v1.5.1.apk`、
  `wiring_v1.5.1.pdf/.png`、`power_distribution_v1.5.1.pdf`。

## 安全红线（不得为"解锁功能"而削弱）

1. 上电默认无动力：K1/K2 断开、STBY 低、PWM 0。
2. 任何运动都需要**物理再使能**（PE3）＋ 一次 ARM 会话。
3. 急停由硬件切断线圈回路，软件只记录与上报。
4. 200 ms 运动超时、300 ms 舵机超时、500 ms/10 s 两段断链降级。
5. 看门狗只在全部任务健康时喂狗；复位后不恢复运动。
6. AI 不烧录、不带载、不伪造测试数据；烧录与实车验证由负责人执行。

## 未闭合项

见 [`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md) 与 [`docs/OPEN_QUESTIONS.md`](docs/OPEN_QUESTIONS.md)：
编码器串阻与轮径实测、PC4 两点标定、BLE 模块版次与 STA 极性、堵转温升实测、
30 min 连续运行等。这些都需要实物，不影响软件构建与静态验证。
