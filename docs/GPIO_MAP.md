# GPIO 与引脚分配 V1.5.3

> **V1.5.4.4 增补（2026-12-16）**：GPIO 表**未改**。首轮使用已核实的 PA0/PA2 TIM5、PE13/PE14、PC12/PC11、PC10 STBY、PE0/PE1 K1/K2、PE2/PE3；编码器 PB4–7 首轮不接（F16）、不改上下拉/不换脚。  
> R14：V3.2 右轮 H1.3/H1.4 与模块图冲突，先按实板针 1/丝印/断电通断核对，不能靠固件反相掩盖；R13 PB4–7 共享网络/电平未确认前不接 AB。K1 后 VM 和 NC1/NC2 实线仍需负责人确认；F17 只证明继电器听觉动作，不是触点实测。

> **V1.5.4.3 增补（2026-12-15）**：GPIO 表未改；硬件依据 V3.2 勘误优先。PA0/PA2 TIM5 20 kHz、PE13/PE14、PC12/PC11、PC10 STBY、
> PB4/PB5 TIM3、PB6/PB7 TIM4、PE9 TIM1、PC4/PA5 等保持。**PB5=CAN2_RX 与 PB4=LCD SPI1_MISO 的争用、PB6/PB7 连接器、
> PC13–15 供电、TB6612 端子顺序未确认前不电机带载、不拆收发器/不换脚。** 详见 `V1.5.4.3_MOTOR_AUDIT.md` §7。

来源：`Firmware/Config/board_config.h`（唯一常量来源）+ V3.0 §5 引脚定版表。
证据级别：**L0** 板载固定；**L1** 人工接线并确认；**L2** 规划未接线。

## 电机驱动（TB6612FNG）

| 信号 | MCU | 复用 | 方向 | 级别 | 备注 |
|---|---|---|---|---:|---|
| PWMA | PA0 | TIM5_CH1 | 输出 | L1 | 20 kHz |
| PWMB | PA2 | TIM5_CH3 | 输出 | L1 | 20 kHz |
| AIN1 | PE13 | GPIO | 输出 | L1 | 左路方向 |
| AIN2 | PE14 | GPIO | 输出 | L1 | |
| BIN1 | PC12 | GPIO | 输出 | L1 | 右路方向 |
| BIN2 | PC11 | GPIO | 输出 | L1 | |
| STBY | PC10 | GPIO | 输出 | L1 | 高=使能；上电保持低 |

## 编码器

| 信号 | MCU | 定时器 | 级别 | 备注 |
|---|---|---|---|---|
| E1A / E1B（左） | PB4 / PB5 | TIM3_CH1/CH2 | L1 | FT 引脚；建议串 100–330 Ω |
| E2A / E2B（右） | PB6 / PB7 | TIM4_CH1/CH2 | L1 | 同上；PB4 默认 NJTRST，本工程只用 SWD |

四倍频 13 线 × 90 减速 × 4 = **4680 计数/输出圈**。

## 安全链

| 信号 | MCU | 方向 | 级别 | 说明 |
|---|---|---|---|---|
| K1 驱动 | PE1 | 输出 | L1 | → ULN IN1 → K1 线圈−（5 V → TB6612 VM） |
| K2 驱动 | PE0 | 输出 | L1 | → ULN IN2 → K2 线圈−（16.8 V → UBEC） |
| 急停健康 | PE2 | 输入 | L1 | 2NC 干接点，内部上拉，**闭合=健康**；V1.5.3 仅显示、不拦截 ARM |
| 人工再使能 | PE3 | 输入 | L1 | NO 按钮，内部上拉，闭合=按下；40 ms 消抖；V1.5.3 仅清硬故障 |

> V1.5.3：上述两个安全输入仍按原接线采样；软件不再把 PE2/PE3 作为 ARM 前置条件。

## IMU（BMI088，SPI2）

| 信号 | MCU | 说明 |
|---|---|---|
| SPI2_SCK | PB13 | AF5 |
| SPI2_MOSI | PC1 | AF5 |
| SPI2_MISO | PC2_C | AF5；需清 `SYSCFG_PMCR_PC2SO` 切数字 |
| ACCEL_CS | PC0 | 输出，空闲高 |
| GYRO_CS | PC3 | 输出，空闲高 |

引脚取自厂商板级支持包（`mc02_control/Core/Src/spi.c` 与 `main.h`），不是猜测。

## 模拟采样（ADC1，固定 2 级序列）

| 级 | 通道 | 引脚 | 分压 | 满量程 | 用途 |
|---:|---|---|---|---:|---|
| 1 | INP4 | PC4 | 板载 100k/10k = 11× | 36.3 V | 母线（电池） |
| 2 | INP19 | PA5 | 模块电阻梯 | 3.3 V | 五向键 |

V3.2 C01：PA4（DCMI_HSYNC）与 PA6（DCMI_PIXCLK）只在 24Pin 摄像头座上，
扩展排针取不到，**不能**做 K1/K2 后级采样。V1.5.1 已删除这两路配置。

## 通信

| 接口 | 引脚 | 参数 | 级别 |
|---|---|---|---|
| USART1 TX / RX | PA9 / PA10 | 115200 8N1，3.3 V TTL | L1 |
| UART7 TX / RX | PE8 / PE7 | 115200 8N1，BLE 模块 | L2 |
| BLE LINK | PD14 | 输入，低=已连接 | L2 |
| BLE STA | PD15 | 输入，极性未确认，仅诊断 | L2 |
| SWDIO / SWCLK | PA13 / PA14 | ST-Link V2 | L0 |

## LCD（SPI1）

| 信号 | 引脚 | 信号 | 引脚 |
|---|---|---|---|
| SCK | PB3 | DC | PD10 |
| MOSI | PD7 | BLK | PB10 |
| CS | PE15 | RST | PB11 |
| KEY | PA5 | — | — |

## 舵机

| 信号 | 引脚 | 参数 |
|---|---|---|
| PWM | PE9 | TIM1_CH1，50 Hz，500–2500 µs，中位 1500 µs |

## 禁止占用 / 保留

| 引脚/资源 | 原因 |
|---|---|
| PA1 / PB0 / PA3 | 板载 W25Q64（OCTOSPI），不得作外部控制 |
| PB15 / PA15 | 板载蜂鸣器与用户按键，本工程不驱动 |
| TIM2 | 保留给未来 CAN 电机 1 ms 节拍，**不复用** |
| PD0 / PD1 | CAN 已移除，现为普通 GPIO 预留 |
| PB4 | 默认 NJTRST；本工程只用 SWD，已释放给 TIM3 |
| PA4 / PA6 | 24Pin 摄像头座 DCMI_HSYNC / DCMI_PIXCLK，V3.2 C01 起不作继电器回读 |

## 与 V1.5.0 的差异（V1.5.1）

| 项 | V1.5.0 | V1.5.1 |
|---|---|---|
| PA4 / PA6 | 当 K1/K2 回读，ADC 4 级 | **不接**：只在 24Pin 摄像头座（V3.2 C01）；ADC 2 级（PC4 + PA5） |
| K1/K2 状态 | 由 PA4/PA6 电压推断 | 不可观测：STATUS 40/42 = `0xFFFF`，HMI 显示 N/A，无 K1/K2 标定参数 |
| PC 串口 | 只监测 | 与 BLE 同级的**有线遥控**（ARM/DISARM/MOTION/SERVO/STOP） |
| 急停 | 只用 PE2 | 未变（PE2 经 NC2 到 GND，闭合=健康） |
