# 当前进度（唯一权威状态）

更新：2026-11-28　提交：`8e727a1`（`main` 与 `development/v1.2` 同步）

> 本文件是工程状态的唯一权威入口。其它文档若与本文冲突，以本文为准；
> 标有「历史」的文档仅保留过程记录。

## 1. 硬件基线

V2.0（详见 `docs/HARDWARE_V2.md`）：

| 项 | 当前值 |
|---|---|
| 主控 | DM-MC-Board02 / STM32H723VGT6，VIN 12–24 V |
| 行走电机 | 1:90 霍尔编码器 TT ×2，13 线，**4680 计数/圈**，6 V/200 mA，堵转 1.3 A，180 rpm |
| 电机接口 | PH2.0-6P（电机± + 编码器 A/B/VCC/GND） |
| 驱动 | TB6612FNG，VM=5 V（经 K1），连续 1.0 A/通道 |
| 舵机 | LD-220MG，PE9，500–2500 µs，UBEC 7.4 V（经 K2） |
| 传感器 | PC4 母线（11 倍）、PA4 K1 后、PA6 K2 后；PE2 急停健康；PE3 人工再使能 |
| 电源 | 4S 3300 mAh → 15 A 保险 → LM2596S 13 V（线圈）/ DFR0831 5 V / UBEC 7.4 V |

## 2. 引脚（固件常量以此为准）

| 功能 | 引脚 |
|---|---|
| 电机 PWM | **PA0 / PA2**（TIM5_CH1/CH3，20 kHz；TIM2 留给 CAN 节拍） |
| AIN1/AIN2 | **PE13 / PE14** |
| BIN1/BIN2 | **PC12 / PC11** |
| STBY | **PC10** |
| K1 / K2 | **PE1 / PE0**（ULN2003A，1=吸合） |
| 急停健康 / 再使能 | **PE2 / PE3** |
| 舵机 | **PE9**（TIM1_CH1） |
| LCD | PE15 / PB3 / PD7 / PD10 / PB10 / PB11 / PA5 |
| BLE | PE7 / PE8 / PD14 / PD15 |
| CAN | PD0 / PD1（FDCAN1，1 Mbps，0x600/0x601） |
| 禁止占用 | **PA1 / PB0 / PA3**（W25Q64） |
| 编码器 A/B | **待分配**（5 V→3.3 V 兼容未确认，禁止接线） |

## 3. 固件状态

| 项 | 状态 |
|---|---|
| 编译 | Keil 0 错误 0 警告，Code 55492 / RO 10564 / RW 136 / ZI 22440 |
| 任务 | control 5 ms、comm 5 ms、telemetry 50 ms、hmi 20 ms、diag 1000 ms（静态分配） |
| 五向键 | 官方 RAW 窗口判键，实物已验证可用 |
| 继电器时序 | `board_power_ready()` + 非阻塞 K2→100 ms→K1；断电反序 |
| 致命路径 | `board_fatal()` 直接写 BSRR 关断 K1/K2/STBY，不依赖时基 |
| CAN | 节点已启动（CCCR INIT=0），适配器仍无 ACK，待厂商工具配置 |
| 动力 | `CHEN_FEATURE_ACTUATION=0`（未启用） |

## 4. 审查报告处置（2026-11-28）

已修：P0-02（引脚掩码）、P0-04（电源状态/致命路径）、P1-09（收帧时间戳）；
部分修：P0-01、P0-03、P1-01、P1-07、P1-10、P1-12、P1-13、P1-14、P1-15；
未处理：P1-02/03/05/08（架构或需实测）、P1-04 旧资源表、P1-06 与 P2 全项（硬件/交付流程）。
逐条批注见根目录 `只读审查报告_2026-11-28.MD`。

## 5. 上位机与安卓

| 端 | 位置 | 状态 |
|---|---|---|
| PC 图形 | `soft1/development/PC_Debug/gui.py` | 单实例；断开清空遥测；「配置适配器」显式按钮 |
| PC 命令行 | `soft1/development/PC_Debug/monitor.py` | `--usb2can --port COMx [--configure]`、`--can`、`--sim`、`--replay` |
| USB2CAN 驱动 | `usb2can_link.py` | 打开只读，`configure()` 才发停止/握手/波特率 |
| Android | `android/` | APK `chen_bot_v1_0.apk`（20.9 KB，minSdk 23 / target 33，debug 签名） |
| 协议一致性 | — | STATUS/MOTION/SERVO 三帧 Java 与 Python 逐字节一致 |

## 6. 接线图

- **现行**：`chen_bot_v_1_0/docs/wiring_v2.pdf`（同名 `.png`，V2.0，绿/黄/红三级）
- **历史**：`wiring_chen_bot_v1_0.pdf`（V1.x，勿用于接线，文件被预览占用暂未删除）

## 7. 文档索引

| 文档 | 用途 |
|---|---|
| `docs/HARDWARE_V2.md` | 硬件接口基线 |
| `docs/PROTOCOL.md` | 通信协议（含单位） |
| `docs/CAN_LINK.md` | CAN 链路与适配器配置 |
| `docs/ANDROID.md` | 安卓端说明与依赖矩阵 |
| `docs/DEVELOPMENT_STATUS.md` | 分期状态与阻塞 |
| `docs/AI_Collaboration/COLLABORATION.md` | 双模型协作记录 |
| `docs/TEST_REPORT.md` | 构建与测试证据 |

## 8. 未闭合项（软件不可代偿）

编码器电平与引脚、编码器轮径、TB6612 堵转保护、急停/再使能实物接线、
触点粘连切断路径、BLE 型号与 GATT、PC4/PA4/PA6 两点标定、CAN 适配器配置。
