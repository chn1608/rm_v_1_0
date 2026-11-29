# 待确认问题答复（Q-01…Q-10）

更新：2026-11-29　当前固件版本：**1.3.0**（串口实机验证通过的基线）

> 交付规则：由负责人本人烧录，AI 不执行烧录；每次更新同步
> `MDK-ARM/VERSION.txt`、`Firmware/Config/version.h` 与带版本号的 hex。

## Q-01 版本号与 VERSION 命令

- 当前版本 **1.0.0**（`Firmware/Config/version.h` 为唯一来源），HMI 显示 `V1.30`。
- `MSG_VERSION(0x0B)` 应答 9 字节：

| 偏移 | 含义 |
|---|---|
| 0–2 | major / minor / patch = 1 / 3 / 0 |
| 3 | `CHEN_PROFILE` |
| 4 | 协议版本 `0x10` |
| 5–8 | 参数表修订号 u32（LE） |

- 版本规则：MAJOR.MINOR.PATCH；MAJOR 为架构级（链路/任务模型），MINOR 为功能批次，
  PATCH 为不改接口的修复。版本字符串同时写进 Keil 工程 Define，打开工程即可见。

## Q-02 USB-UART 桥的三根针

| 桥 | 形态 |
|---|---|
| 达妙 USB2CAN 适配器 UART 透传口 | GH1.25 3P，丝印 `GND / TX / RX` |
| 任意 3.3 V USB-TTL | 2.54 排针 `GND / TXD / RXD`（VCC 不接） |

接线：桥 `RX` ← **PA9(TX)**，桥 `TX` → **PA10(RX)**，`GND` ↔ `GND`。

## Q-03 编码器 A/B 引脚（建议值，未签认）

| 轮 | A | B | 定时器 |
|---|---|---|---|
| 左 | PB4 | PB5 | TIM3_CH1/CH2 |
| 右 | PB6 | PB7 | TIM4_CH1/CH2 |

四脚在 V3.0 引脚表中空闲；PB4 默认 NJTRST，本工程只用 SWD，可释放。
签认后才会写入 `board_config.h`。

## Q-04 编码器 5 V 容忍与分压

STM32H723 的 FT 引脚可承受 5 V 输入（绝对最大 5.5 V），PB4–PB7 属 FT；
仍建议串 100–330 Ω 并预留 10 k/20 k 分压。分压与限流由硬件负责人出图。

## Q-05 ATK-BLE02

官方资料（ATK-MW579 手册 V1.3 / BLE02 旧资料）已确认：

| 项 | 值 |
|---|---|
| 服务 UUID | `9ECADC24-0EE5-A9E0-93F3-A3B50100406E` |
| TX（通知） | `9ECADC24-0EE5-A9E0-93F3-A3B50300406E` |
| RX（写） | `9ECADC24-0EE5-A9E0-93F3-A3B50200406E` |
| LINK | 低=已连接 |
| 供电/电平 | 3.3–5 V 供电，IO 3.3 V |
| 串口 | 115200 8N1 |

实物仍待确认：板上焊接的是 BLE02 还是 MW579 芯片、STA 极性、20 字节分包配置。

## Q-06 LCD

驱动 IC 为 **ST7789V2**（官方资料含规格书），初始化序列在 `Firmware/BSP/lcd.c`，
显示与五向键已实测可用。

## Q-07 PE2 与 PA6

| 引脚 | 用途 |
|---|---|
| PE2 | 急停 2NC 干接点输入（闭合=健康） |
| PA6 | K2 触点后电压，ADC1_INP3，11 倍分压 |

软件中 `in.estop` 仅来自 PE2。

## Q-08 谁开动力

`CHEN_FEATURE_ACTUATION` 只能由负责人在硬件签认与电气验收后改为 1，
并出对应版本镜像；在此之前保持 0。

## Q-09 题1 遥控口径

按 V2.0 确认：BLE 透传即算遥控，使用安卓 APK，不用 SBUS/2.4G。

## Q-10 触点粘连的独立切断

硬件负责。软件只能读 PA4/PA6 触点后电压并锁存故障、立即拉低 K1/K2/STBY，
不能替代物理切断；需硬件提供与触点串联的独立切断路径。
