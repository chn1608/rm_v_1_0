# 外设与资源占用 V1.5.4

> 代码依据：`board_config.h`、`board.c`、`timebase.c`、`imu.c`、`uart_link.c`、`FreeRTOSConfig.h`、`param_store.c`；硬件依据 [V3.2](../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md) §5/§7.5。
> V1.5.4 未做硬件/台架测量；标【计算】的值为按时钟树/RM 推算，标【实测】的只引用已有回执/日志，不伪造读数。

时钟：HSE 24 MHz → PLL1 480 MHz SYSCLK，AHB 240 MHz，APB1/2/3/4 = 120 MHz（定时器时钟 240 MHz）。
HAL 时基为 TIM6（1 ms），独立于 FreeRTOS SysTick。

## 定时器

| 定时器 | 用途 | 关键配置 | 备注 |
|---|---|---|---|
| TIM1 | 舵机 PWM（PE9 / CH1） | PSC 239 → 1 MHz，ARR 19999 → 50 Hz | HAL 时基在 TIM6，无冲突 |
| TIM2 | **保留** | 不初始化 | 未来 CAN 电机 1 ms 节拍，避免复用时冲突 |
| TIM3 | 左编码器 | TI12，ARR `0xFFFF`，`CKD=DIV4`，`ICxF=15`，AF2 | PB4/PB5；约 4.27 µs 滤波为【计算】；PB4/PB5 冲突见 `GPIO_MAP.md` §0 |
| TIM4 | 右编码器 | 同上 | PB6/PB7；PB6/PB7 冲突见 `GPIO_MAP.md` §0 |
| TIM5 | 电机 PWM A/B（PA0 CH1 / PA2 CH3） | PSC 11 → 20 MHz，ARR 999 → 20 kHz；OC1PE/OC3PE | `240 MHz/(11+1)/(999+1)=20 kHz`【计算】；波形未实测 |
| TIM6 | HAL 时基 | 1 MHz，ARR 999；中断优先级 **15** | 旧文档写 0 是错误；`TICK_INT_PRIORITY=15`，不受 RTOS 调度影响 |

- 编码器为自由运行 16 位计数器差值（首拍 seed，读后不清零），不是“读后清零”；16 位回绕由有符号差值处理。
- TIM3/4 时钟 240 MHz，`CKD=DIV4` 得 tDTS≈16.67 ns；`ICxF=15`（fDTS/32、N=8）约 4.27 µs。该值**待台架/示波器确认**；V1.5.3 的滤波 4 约 50 ns，是旧注释与实现不一致的遗留。

## 串口

| 外设 | 引脚 | 波特率 | 中断 | 缓冲 | 说明 |
|---|---|---|---:|---|---|
| USART1 | PA9 / PA10 | 115200 | 优先级 7 | RX 环 256 B / TX 队 192 B（64 B 分块） | PC 有线遥控 |
| UART7 | PE8 / PE7 | 115200 | 优先级 7 | 同上 | BLE 透传 |

- 接收为逐字节中断（不用 DMA，避免 D-Cache 一致性进入安全路径）；发送为中断驱动队列，调用方不阻塞。
- 链路出错时无条件重挂接收；发送队列满返回 `DEV_IO` 并计入 `dropped_tx`，不阻塞。
- V1.5.4 中 PC 与 BLE 都是 remote owner；链路监督按各自最近有效帧计算（V3.2 §6.3/§6.7）。

## SPI

| 外设 | 引脚 | 用途 | 参数 |
|---|---|---|---|
| SPI1 | PB3(SCK) PD7(MOSI) PE15(CS) PD10(DC) PB10(BLK) PB11(RST)；模块 MISO=PB4（固件不用；手册标为 SCL/SDA，实际模块定义待确认） | ST7789V2 LCD | 主机，8 bit |
| SPI2 | PB13(SCK) PC1(MOSI) PC2_C(MISO)，CS：PC0(ACCEL) / PC3(GYRO) | BMI088 | 主机，模式 3；PLL1 Q=80 MHz，/16 = **5 MHz** |

- `imu.c` 注释“120 MHz / 16”是**注释错误**；实际 `board.c` PLL1Q=6（480/6=80 MHz），SPI2 内核取 PLL1 Q，预分频 16 → 5 MHz。
- PC2_C/PC3_C 在模拟开关之后，`board_imu_init()` 清 `SYSCFG_PMCR_PC2SO | PC3SO` 切数字；两片选空闲高。
- IMU 每次传输 10 ms 超时，WHO_AM_I（ACC 0x1E / GYRO 0x0F）不匹配即判未贴装；只输出原始计数。

## ADC 与电压门槛

| 项 | 值 |
|---|---|
| 实例 | ADC1，12 bit，异步时钟取 PLL2（ADC 预分频 /8，见 `board.c`） |
| 序列 | 固定 2 级：INP4(PC4 母线) → INP19(PA5 五向键)；PA4/PA6 未配置（V3.2 C01） |
| 触发 | 软件触发，每 5 ms 由 control 任务全扫一次 |
| 采样时间 | 32.5 周期 |
| 轮询超时 | **每级 1 ms**；2 级顺序扫描合计上限约 2 ms（有界，不会死等） |
| 默认换算 | `raw × 8864 / 1000` mV（11:1、3.3 V 基准）；两点标定可覆盖 |
| 欠压/过压 | 欠压默认 12000 mV；`BOARD_VBAT_OVERVOLT_MV=17500`；`PARAM_VBAT_MAX` 默认 17400 |
| **有效过压** | **`min(17500, 默认 17400) = 17400 mV`**（`power_ok` 同时要求 ≥ 欠压且 ≤ 17500 且 ≤ `vbat_max`） |
| 标定目标 | PC4 两点标定后目标收紧到 **16800 mV**；当前 A-4 **未完成** |

- 通道号必须经 `__LL_ADC_DECIMAL_NB_TO_CHANNEL()` 转换；直接传十进制会被解码成通道 0。
- V3.2 §11.1/M16 记 PC4 分压“已实测符合”，但仓库没有两点标定记录/误差值，固件读数仍为 `DATA_UNCALIBRATED`；A-4 按未完成处理，不能据 V3.2 该行声称已标定。
- 注：旧文档只写 17500；V1.5.4 的实际保护值是 17400（由参数默认上限先到），文档与协议统一按“有效 17400、目标 16800”。

## 存储

| 区域 | 地址 | 用途 |
|---|---|---|
| Flash 扇区 0–6 | `0x0800_0000`–`0x080D_FFFF` | 代码与常量（scatter 限制在 896 KB） |
| Flash 扇区 7 | `0x080E_0000`–`0x080F_FFFF` | 参数记录（128 KB，128 B/条 × 1024 条） |
| DTCM | `0x2000_0000` + 128 KB | RW + ZI + 各任务栈（静态分配） |
| RTC 备份寄存器 | BKP0…BKP7 | 启动计数、复位原因、panic 计数/原因、参数幻数 |

- 参数：22 项，记录版本 2；版本 1 记录（含 K1/K2 标定项）被拒绝并回落默认值。
- **保存只追加**：`param_store_save()` 向首个空槽写 128 B，不在运行时擦除扇区；槽满时拒绝保存（`store_ok=false`），留待下次启动压缩。
- **启动整理**：`param_store_load()` 扫描并选出最后一条有效记录，**写回活动参数**；`next_slot` 取首个空槽，不覆盖最后有效记录后的脏槽；若整扇区已用但无有效记录，或有效记录已占满扇区，则在调度器与 IWDG 启动前擦除并回写最新有效记录。
- 因此 `PARAM_SAVE` 不会带来 1–2 s 运行时擦除；`board_iwdg_hold()` 的“参数写入代喂”也已无调用者（见看门狗）。

## 中断与优先级

| 中断 | 抢占优先级 | 说明 |
|---|---:|---|
| TIM6_DAC | **15**（`TICK_INT_PRIORITY=15`） | HAL 1 ms 时基，不受 RTOS 调度影响；**不是 0** |
| USART1 / UART7 | 7 | 数值高于 `configMAX_SYSCALL_INTERRUPT_PRIORITY`(5) = 更低优先级，可安全调用 FromISR |
| SysTick / PendSV / SVC | 15 / 15 / — | FreeRTOS 内核 |

规则：ISR 只做搬运与重新挂接收，不做协议解析、不做阻塞等待、不打日志。

## Flash 使用

| 版本 | Code | RO-data | RW-data | ZI-data | 说明 |
|---|---:|---:|---:|---:|---|
| V1.5.3 冻结（历史） | 63,304 B | 10,896 B | 164 B | 25,140 B | `build/v153_keil.log`；旧文档 63,360 为更早记录 |
| **V1.5.4** | **68,220 B** | **10,928 B** | **180 B** | **25,540 B** | Keil RUN 0 Error/0 Warning；HEX 223,178 B；Code 约占 896 KB 的 **7.4%** |

> 数据来自 Keil 工程实际构建（`build/v154_keil.log`、`docs/TEST_REPORT.md` §10）；`Tools/build.py arm` 与 Keil 的优化/产物路径不同，不能混用体积。V1.5.4 未烧录，体积不代表运行验证。

## 协议、诊断命令与功能位（V1.5.4）

- 协议版本仍为 **0x10**；STATUS 仍为 **48 B（layout 2）**、兼容 36 B；VERSION 仍 **12 B**；ACK/NAK 5 B 不变。
- 新增只读命令（comm 任务 inline 应答，不改任务/定时器资源）：
  - `MOTOR_DIAG 0x0F → 0x8F`：**64 B layout 1**。含 owner、last_deny、左右指令/输出、PWM CCR 编程值、方向、STBY、K1/K2 命令意图、编码器 delta/total、RPM 及有效位、堵转/预算/编码器无效标志、闭环 setpoint/output/integral、轮速上限、机制字节（2 = 按轮反馈堵转 + 共享占空预算）。CCR 是定时器比较值，不是示波器波形；K1/K2 只是命令意图。
  - `BUILD_INFO 0x12 → 0x92`：**16 B layout 1**（layout、长度、≤12 B 版本字符串、保留）；V1.5.4 返回 `"1.5.4"`。
  - 0x10/0x11 故意跳过，避免 `request|0x80` 与 ACK 0x90/NAK 0x91 冲突。
- 功能位（VERSION 的 u24，V1.5.4 RUN 预期 **`0x007F37`**）：bit0–2=1，**bit3 继电器反馈=0**，bit4/5=1，bit6 电流=0，bit7 舵机反馈=0，bit8–12=1，**bit13 MOTOR_DIAG=1、bit14 BUILD_INFO=1**。bit3=0 与 STATUS 40/42=`0xFFFF` 一致。

## 栈与堆

`configSUPPORT_STATIC_ALLOCATION=1`、`configSUPPORT_DYNAMIC_ALLOCATION=0`：没有堆，所有任务栈与 TCB 都是静态数组；`diag` 任务每秒记录 5 个任务的最小剩余栈字数并写入状态帧。V1.5.4 未做实物长跑，栈高水位只有代码/主机层面的检查。

## 看门狗

| 项 | 值 |
|---|---|
| 实例 | IWDG1，LSI ≈ 32 kHz，预分频 /32 → 1 kHz |
| 超时 | 500 ms（RLR=500） |
| 喂狗点 | control 任务，仅在 5 个任务心跳全部在窗口内时 |
| 健康窗口 | control 30 / comm 60 / hmi 150 / telemetry **max(telemetry_ms+100, 300)** / diag 2500 ms |
| 复位原因 | RTC 备份寄存器；启动转 `FAULT_WATCHDOG` 并置 `reenable_required` |
| 参数写入例外 | **不存在**：`board_iwdg_hold()` 全工程无人调用，属于未使用/死 API；`PARAM_SAVE` 只追加，不擦除 |

- TIM6 回调会调用 `board_iwdg_tick()`，但只有 `board_iwdg_hold()` 被调用后才会代喂；当前没有任何调用点，因此**不能**把“参数写入期间由 1 ms 时基代喂”当作现有行为。
- 启动阶段满扇区擦除发生在调度器与 IWDG 启动之前，不依赖 hold。
- 若 IWDG 已启动，`board_fatal()`/`board_panic()` 的 WFI 停靠路径仍会被 IWDG 复位；启动前失败则不会。详见 `FREERTOS_TASKS.md` §6。
