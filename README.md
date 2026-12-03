> **当前进度（2026-11-29）**：架构已升级到 **V3.0 UART**，CAN 为历史方案。
> 状态以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为准。

# 机甲杯机器人电控 V1.2

> **当前进度（2026-11-28）**：工程状态以 [`chen_bot_v_1_0/docs/CURRENT_STATE.md`](chen_bot_v_1_0/docs/CURRENT_STATE.md) 为准。

## 唯一正式工程

自 V2.0 起，正式固件工程为 **`chen_bot_v_1_0/`**（分层框架、V2.0 引脚、Keil 工程、
图形上位机与安卓遥控端）。本目录与 `soft1/development/` 的早期工程仅作历史台架与对照，
不再接受新功能。

| 入口 | 位置 |
|---|---|
| 固件工程 | `chen_bot_v_1_0/MDK-ARM/chen_bot_v_1_0.uvprojx` |
| 当前状态 | `chen_bot_v_1_0/docs/CURRENT_STATE.md` |
| 硬件基线 V2.0 | `chen_bot_v_1_0/docs/HARDWARE_V2.md` |
| 接线图（现行） | `chen_bot_v_1_0/diag_photo/wiring_v1.4.2.pdf`（历史：`wiring_chen_bot_v1_0.pdf`） |
| PC 图形上位机 | `soft1/development/PC_Debug/gui.py` |
| PC 命令行 | `soft1/development/PC_Debug/monitor.py` |
| 安卓遥控 | `android/chen_bot_v1.4.2.apk`（源码 `android/`） |
| 审查报告与批注 | `只读审查报告_2026-11-28.MD` |

## 构建与测试

```powershell
# 固件：Keil µVision（ST-Link V2，1 MB @ 0x08000000）
# 最近一次：0 错误 0 警告，Code 55492 / RO 10564 / RW 136 / ZI 22440

# 主机单元测试（GCC，9 组用例）
cd chen_bot_v_1_0
python Tools\build.py host

# 安卓 APK（无 Gradle：aapt2 → javac → d8 → zipalign → apksigner）
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## 硬件基线摘要（V2.0）

- 行走电机 1:90 霍尔编码器 TT ×2，4680 计数/圈，6 V/200 mA，堵转 1.3 A；
- 电机 PWM **PA0/PA2（TIM5_CH1/CH3）**，TIM2 保留给 CAN 节拍；
- STBY **PC10**、BIN1/BIN2 **PC12/PC11**、K1/K2 **PE1/PE0**、急停健康 **PE2**、再使能 **PE3**；
- 动力分切：K2（16.8 V→UBEC 7.4 V 舵机）→100 ms→ K1（5 V→TB6612 VM）→ STBY；
- **PA1/PB0/PA3 属板载 W25Q64，禁止占用**。

## 运行配置

| 配置 | 行为 |
|---|---|
| SIM | 模拟设备，状态标注 simulated |
| BENCH | 台架调试，未完成互锁时自检锁存故障 |
| RUN | 正式运行，同一安全保护 |

当前交付配置 `CHEN_PROFILE=2`（BENCH）且 `CHEN_FEATURE_ACTUATION=0`：动力未启用，
自检不会放行真实输出。

## 未闭合项

编码器电平/引脚与轮径、TB6612 堵转保护、急停与再使能实物接线、触点粘连切断、
BLE 型号与 GATT、PC4/PA4/PA6 两点标定、CAN 适配器配置。详见 `CURRENT_STATE.md` 第 8 节。
