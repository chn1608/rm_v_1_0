# FreeRTOS 任务与实时性 V1.5.4

> 依据：`APP/app.c`、`Config/profile.h`、`Config/FreeRTOSConfig.h`、`BSP/timebase.c`。V1.5.4 只在 `motor/v1.5.4` 工作区，未合并 `main`；**未烧录、未带载、未做 30 min/现场测试**。下文的“已实现”仅指代码与主机测试层面。

## 1. 任务表（与 `app.c`、`profile.h` 一致）

| 任务 | 函数 | 周期 | 优先级 | 栈（字/字节） | 职责 | 健康窗口 |
|---|---|---:|---:|---:|---|---:|
| control | `control_task` | 5 ms | 5 | 512 / 2048 | ADC 扫描、按键、编码器采样、IMU 原始读取、安全步、请求应用（每拍≤8 条）、输出、快照、健康/喂狗判定 | 30 ms |
| comm | `comm_task` | 5 ms | 4 | 512 / 2048 | 两路 UART 收帧、STOP/DISARM 锁存、只读应答、应答环发送 | 60 ms |
| telemetry | `telemetry_task` | 50 ms（参数 `telemetry_ms` 20–1000） | 2 | 384 / 1536 | PC 周期状态帧（直接写 PC 链路） | 默认 300 ms；有效值 `max(telemetry_ms+100, 300)` |
| hmi | `hmi_task` | 20 ms | 1 | 1024 / 4096 | 按键事件、本地操作、逐带局部刷新 | 150 ms |
| diag | `diag_task` | 1000 ms | 1 | 384 / 1536 | 栈高水位、5 s 健康确认、启动计数归档 | 2500 ms |
| idle | 静态分配 | — | 0 | 128 / 512 | 空闲 | — |

调度：抢占式，`configTICK_RATE_HZ=1000`，`configMAX_PRIORITIES=8`。
所有周期任务用 `vTaskDelayUntil`，不会因为执行时间波动而漂移；没有忙等循环。

## 2. 数据传递

| 通道 | 方向 | 实现 | 容量 |
|---|---|---|---|
| 请求环 | comm/hmi → control | `Request[16]`，SPSC + 临界区；字段含 source/type/length/seq/**session/epoch/rx_ms**/payload[8] | 16 条 |
| 应答环 | control → comm | `ReplySlot[16]`，SPSC + 临界区；按 target 发 PC 或 BLE | 16 条 |
| STOP/DISARM 锁存 | comm/local → control | 独立 `stop_latch`，不占请求环 | 1 位 |
| 按键事件 | control → hmi | `uint8_t[4]` 环 | 4 个 |
| 状态快照 | control → 所有读者 | 临界区整体拷贝 + `publish()` | 1 份 |
| UART 接收 | ISR → 任务 | 环形缓冲 256 B | 每链路 |
| UART 发送 | 任务 → ISR | 发送队列 192 B + 64 B 分块 | 每链路 |

没有动态内存，因此不存在内存泄漏；请求环满时 NAK `ACK_STATE`，应答环满/发送失败计数 `dropped_tx`，均不阻塞。

## 3. V1.5.4 请求批次、STOP、epoch 与 PARAM_SAVE

- **请求入队**：状态变更命令（ARM/MOTION/SERVO/PARAM_SET/PARAM_SAVE 等）由 comm 或 hmi 投递；入队时抓取当前 `session`、`epoch` 和 `rx_ms`，payload 上限 8 B。只读命令（PING/STATUS/HEALTH/VERSION/FAULTS/PARAM_GET/IMU/MOTOR_DIAG/BUILD_INFO）在 comm 任务内 inline 应答，不进环。
- **每拍上限 8 条**：control 任务每 5 ms 最多消费 8 条请求，避免突发命令挤占 STOP/控制截止期；剩余请求留在环中下一拍处理。
- **STOP/DISARM 不走请求环**：comm 收到后立即置 `stop_latch` 并立即回 ACK（不等待控制任务）；本地电机页在已有 owner 时按中心键也直接置 `stop_latch`。任意端口、任意 owner 均可停机，即使请求环已满。control 在下一拍最早处消费：`safety_stop` → 清空请求环并递增 `epoch` → 复位运动/速度环/堵转锁存。远端 STOP 的 ACK 是“收到即应答”，实际输出变化在下一控制拍；真实并发压力尚未台架/自动化验证。
- **陈旧请求拒绝**：消费时若 `epoch` 已变、`session` 不匹配、MOTION 超过 `motion_timeout_ms`（默认 200 ms，参数范围 50–1000）或 SERVO 超过 300 ms，则 NAK `ACK_STATE`，不执行。新入队请求用新 `epoch`；STOP/故障/失权都会使旧请求失效。
- **失权/故障处理**：`safety_step` 后若 active→inactive 或进入故障态，清空请求环、递增 `epoch`、复位运动管线。批处理结束后再次 `safety_step`；若批次内失权，仍清空并复位。新 ARM 会复位斜坡/PID、清软故障与拒因，但保留滚动占空预算窗口（重新 ARM 不能重置预算）。
- **本地请求**：本地按键动作（ARM/MOTION/SERVO/STOP）走同一请求路径，但**不向 BLE/PC 发应答帧**；detail 覆盖层打开时中心/左右键不触发本地动作。
- **PARAM_SAVE**：只在非活动态接受。若已停机但动力仍在（如链路保持），先经安全路径 `safety_stop` 请求断电，再由 handler 校验后保存；活动态直接 NAK `ACK_STATE`，不产生预切动力副作用。保存只追加 128 B 记录，**不在运行时擦除/压缩**；扇区满则 NAK `STATE`，下次启动在调度器/IWDG 启动前压缩（`param_store.c`）。`board_iwdg_hold()` 无调用者，参数保存不再依赖“holding 代喂”。
- **遥测窗口**：telemetry 任务周期取 `PARAM_TELEMETRY_MS`；控制任务判定其健康时使用 `max(telemetry_ms+100, 300)`，因此调大遥测周期不会误判 telemetry 卡死。

## 4. 优先级反转与饥饿

- 没有互斥量，所有共享结构都用 `taskENTER_CRITICAL` 极短临界区保护（几个赋值），不存在“持锁睡眠”。
- UART 发送是非阻塞入队，comm 任务不会被慢速链路拖死。
- 低优先级 `hmi` 与 `diag` 同时为 1：两者都是 1 s / 20 ms 级，实际运行中不会互相饿死；`diag` 的窗口是 2.5 s，允许被 HMI 的整屏刷新挤占。
- 已知风险：ADC 轮询与 IMU SPI 读取仍在 control 任务内，单次最长可阻塞到各自超时；V1.5.4 未改（见 §7 与 `V1.5.4_MOTOR_AUDIT.md` P1-16）。

## 5. 实时性测量

- `DWT->CYCCNT` 记录每次 `control_step` 的真实执行时间，最大值写入状态帧（偏移 32）与健康帧。
- 超过 `CHEN_TASK_DEADLINE_MS`（20 ms）会置软故障 `overrun`（撤权、需重新 ARM）。**按代码核实：喂狗判定只看 5 个任务心跳窗口，`overrun` 本身不会停止喂狗**，因此单拍超时不会直接触发 IWDG 复位（旧文档“同时停止喂狗”不准确）。
- 该字段在实机上由 DWT 产生，不是估算；但 **V1.5.4 没有上电/带载/长跑**，当前没有 V1.5.4 实测值。历史 V1.5.3 截图值不能替代本版验证；主机测试也不能证明 20 ms 截止期。

## 6. 看门狗策略

```c
mask = 0;
if (now - beat[control]   < 30)   mask |= CONTROL;
if (now - beat[comm]      < 60)   mask |= COMM;
if (now - beat[hmi]       < 150)  mask |= HMI;
uint32_t tw = params.value[PARAM_TELEMETRY_MS] + 100u;
if (tw < 300u) tw = 300u;
if (now - beat[telemetry] < tw)   mask |= TELEMETRY;
if (now - beat[diag]      < 2500) mask |= DIAG;
if (mask == HEALTH_ALL) board_iwdg_feed();
```

- 只有“全部健康”才喂狗：任何一个任务卡死都会在 500 ms 内复位。
- 复位原因写入 RTC 备份寄存器，启动时转成 `FAULT_WATCHDOG` 并锁存，同时置 `reenable_required`；**不会自动恢复运动**，需 PE3 后再 ARM。
- **panic/WFI 的真实行为（易误读）**：`board_panic()` 先断输出、记录原因并递增 panic 计数，计数 ≤3 时复位；第 4 次（计数 >3）进入 `__WFI()` 停靠。**若 IWDG 已启动（`app_start` 在 `vTaskStartScheduler` 前启动它），WFI 并不会阻止 IWDG 计数，约 500 ms 后仍会复位**，因此“停靠”不是永久锁存，反复故障可能形成复位循环；要彻底停在安全态需断电。若在 IWDG 启动前失败（`board_fatal`，如早期时钟/初始化失败），则 WFI 后无看门狗，停在断电状态。
- `board_boot_mark_healthy()` 在连续健康运行 5 s 后清启动/panic 计数；因此“连续”指未获得 5 s 健康运行。
- **IWDG hold 未使用**：`board_iwdg_hold()/board_iwdg_held()` 仍存在，TIM6 回调也调用 `board_iwdg_tick()`，但全工程没有任何 `board_iwdg_hold()` 调用点，持有期代喂是死代码。`PARAM_SAVE` 只追加写，不擦除；满扇区压缩只在启动、IWDG 启动前发生，因此当前不需要该 hold。

## 7. 中断约束与阻塞点

- ISR 只做字节搬运、重新挂接收、唤醒发送，符合 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 约束；不做协议解析、阻塞等待或日志。
- 不使用 DMA，避免 STM32H7 D-Cache 一致性问题进入安全相关路径。
- 有界等待：ADC **每级 1 ms**（2 级顺序扫描合计上限约 2 ms，不是旧文档写的“ADC 2 ms”）；IMU 每次传输 10 ms；VOS 就绪 100 ms；LSI 就绪与 IWDG 寄存器更新有循环上限。
- 这些轮询/SPI 等待发生在 control 任务上下文，不在 ISR。若 ADC 或 IMU 实际耗时接近超时，会挤压 5 ms 控制拍；该阻塞风险在 V1.5.4 未消除，列入 V1.5.4.1/硬件验证。

## 8. 栈高水位

`diag` 任务每秒调用 `uxTaskGetStackHighWaterMark()` 取 5 个任务的最小剩余字数，写入状态帧与健康帧（`stack_min_free`）。V1.5.4 未上电，尚无实物高水位；实物长跑时应观察该值不趋近 0，建议保留 ≥25% 余量。启动栈（`main` 前 1 KB）也未经实测。
