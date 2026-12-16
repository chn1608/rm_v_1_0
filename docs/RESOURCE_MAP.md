# 外设与资源占用 V1.5.3

> **V1.5.4.4 增补（2026-12-16）**：外设分配**未改**；TIM5/TIM1/TIM3/TIM4/TIM6/ADC/GPIO 全部保持。代码尺寸/内存因新增诊断、时间换向、健康首心跳和电机状态而增加：Keil RUN `Code=67712 RO=10924 RW=180 ZI=25380`（同批 HEX/BIN/MAP/AXF 见 `V1.5.4.4_RELEASE_MANIFEST.md`）；栈高水位、真实电流/温升、最坏 WCET 仍未实测。未新增 DMA/NVIC/大诊断平台。

> **V1.5.4.3 增补（2026-12-15）**：外设分配未改；TIM5（PA0/PA2，20 kHz）双路电机、TIM3/TIM4 编码器、TIM1 舵机、TIM6 HAL 时基保持。
> 仅 TIM5 比较预装载使能（CCMR1/CCMR2）；未新增 DMA/NVIC/协议诊断资源。真实电流/温升/最坏栈和定时器占用未重新实测。

时钟：HSE 24 MHz → PLL1 480 MHz SYSCLK，AHB 240 MHz，APB1/2/3/4 = 120 MHz（定时器 240 MHz）。
HAL 时基为 TIM6（1 ms）。

## 定时器

| 定时器 | 用途 | 关键配置 | 备注 |
|---|---|---|---|
| TIM1 | 舵机 PWM（PE9 / CH1） | PSC 239 → 1 MHz，ARR 19999 → 50 Hz | 时基在 TIM6，无冲突 |
| TIM2 | **保留** | 不初始化 | 未来 CAN 电机 1 ms 节拍，避免复用时冲突 |
| TIM3 | 左编码器 | 编码器模式 TI12，ARR 0xFFFF，滤波 4 | PB4/PB5，AF2 |
| TIM4 | 右编码器 | 同上 | PB6/PB7，AF2 |
| TIM5 | 电机 PWM A/B（PA0 CH1 / PA2 CH3） | PSC 11 → 20 MHz，ARR 999 → 20 kHz | |
| TIM6 | HAL 时基 | 1 MHz，ARR 999 | 同时负责看门狗"持有期"喂狗 |

## 串口

| 外设 | 引脚 | 波特率 | 中断 | 缓冲 | 说明 |
|---|---|---|---:|---|---|
| USART1 | PA9 / PA10 | 115200 | 优先级 7 | RX 环 256 B / TX 队 192 B（64 B 分块） | PC 上位机 |
| UART7 | PE8 / PE7 | 115200 | 优先级 7 | 同上 | BLE 透传 |

接收为逐字节中断（不用 DMA，避免 D-Cache 一致性进入安全路径）；发送为中断驱动的队列，
调用方永不阻塞。任一链路出错会**无条件重挂接收**，不会像 V1.4.1 之前那样停摆。

## SPI

| 外设 | 引脚 | 用途 | 参数 |
|---|---|---|---|
| SPI1 | PB3(SCK) PD7(MOSI) PE15(CS) PD10(DC) | ST7789V2 LCD | 主机，8 bit |
| SPI2 | PB13(SCK) PC1(MOSI) PC2_C(MISO)，CS：PC0(ACCEL) / PC3(GYRO) | BMI088 | 主机，模式 3；V1.5.1 显式选 PLL1 Q（80 MHz）/16 = 5 MHz |

PC2_C 在模拟开关之后，`board_imu_init()` 会清除 `SYSCFG_PMCR_PC2SO` 把它切到数字功能。
IMU 每次传输 10 ms 超时，WHO_AM_I 不匹配即判定未贴装（不影响启动）。

## ADC

| 项 | 值 |
|---|---|
| 实例 | ADC1，12 bit，异步时钟 PLL2（分频 8） |
| 序列 | 固定 2 级：INP4(PC4) → INP19(PA5)；PA4/PA6 未配置（V3.2 C01） |
| 触发 | 软件触发，每 5 ms 由 control 任务全扫一次 |
| 采样时间 | 32.5 周期 |
| 轮询超时 | 每级 1 ms（有界，不会死等） |

通道号必须经 `__LL_ADC_DECIMAL_NB_TO_CHANNEL()` 转换——直接传十进制会被解码成通道 0。

## 存储

| 区域 | 地址 | 用途 |
|---|---|---|
| Flash 扇区 0–6 | `0x0800_0000`–`0x080D_FFFF` | 代码与常量（scatter 明确限制在 896 KB） |
| Flash 扇区 7 | `0x080E_0000`–`0x080F_FFFF` | 参数记录（追加写，启动时整理） |
| DTCM | `0x2000_0000` + 128 KB | RW + ZI + 各任务栈（静态分配） |
| RTC 备份寄存器 | BKP0…BKP7 | 启动计数、复位原因、异常原因、参数幻数 |

## 中断与优先级

| 中断 | 抢占优先级 | 说明 |
|---|---:|---|
| TIM6_DAC | 由 `HAL_Init` 设定（0） | HAL 1 ms 时基，不受 RTOS 调度影响 |
| USART1 / UART7 | 7 | 高于 `configMAX_SYSCALL_INTERRUPT_PRIORITY`(5) 的数值 = 更低优先级，可安全调用 FromISR |
| SysTick / PendSV / SVC | 15 / 15 / — | FreeRTOS 内核 |

规则：ISR 只做搬运与重新挂接收，不做协议解析、不做阻塞等待、不打日志。

## Flash 使用

| 项 | 值 |
|---|---|
| Code | 63,360 B |
| RO-data | 10,896 B |
| RW-data | 164 B |
| ZI-data | 25,140 B |
| 占用率（896 KB 可用） | ≈ 6.9 %（Code） |

## 栈与堆

`configSUPPORT_STATIC_ALLOCATION=1`、`configSUPPORT_DYNAMIC_ALLOCATION=0`：没有堆，
所有任务栈与 TCB 都是静态数组；`diag` 任务每秒记录 5 个任务的最小剩余栈字数并写入状态帧。

## 看门狗

| 项 | 值 |
|---|---|
| 实例 | IWDG1，LSI ≈ 32 kHz，预分频 /32 → 1 kHz |
| 超时 | 500 ms（RLR=500） |
| 喂狗点 | control 任务，仅在 5 个任务心跳全部在窗口内时 |
| 健康窗口 | control 30 / comm 60 / hmi 150 / telemetry 300 / diag 2500 ms |
| 例外 | 参数写入期间由 1 ms 时基中断代喂，且持有上限 4 s，超时自动失效 |
