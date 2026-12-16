# FreeRTOS 任务与实时性 V1.5.3

> **V1.5.4.4 增补（2026-12-16）**：任务表/栈/周期/优先级**未改**。健康 mask 现在要求每任务 `beat_seen` 首次真实心跳；`board_iwdg_start` 更新超时不声明 running，`app_start` 检查失败 `board_fatal`；`telemetry_ms` 上限从 1000 收紧到 250（<300 ms 健康窗、<500 ms IWDG）。未见任务结构/优先级反转证据；真实栈高水位、最坏调度/阻塞、独立看门狗复位注入仍未实测。时间换向在 control 任务按 HAL tick 实测零时长，未改变 5 ms 节拍。详见 `V1.5.4.4_SAFETY_GATES.md`。

> **V1.5.4.3 增补（2026-12-15）**：任务栈/周期/优先级**未改**；`control_step` 每拍最多处理 8 条请求，STOP/局部电机锁存不改变任务结构。
> 局部电机故障不会调用 `safety_soft_fault`，因此不撤舵机/owner/session；10 s 断链、电源越界、强故障/看门狗仍全局。
> 真实栈高水位/最坏调度/IWDG 仍需实物/长测；见 `V1.5.4.3_MOTOR_AUDIT.md` §9。

## 1. 任务表（与 `Firmware/APP/app.c`、`Config/profile.h` 一致）

| 任务 | 函数 | 周期 | 优先级 | 栈（字/字节） | 职责 | 健康窗口 |
|---|---|---:|---:|---:|---|---:|
| control | `control_task` | 5 ms | 5 | 512 / 2048 | ADC 扫描、按键消抖、安全步、请求应用、输出、快照、喂狗判定 | 30 ms |
| comm | `comm_task` | 5 ms | 4 | 512 / 2048 | 两路 UART 收帧、只读应答、应答环发送 | 60 ms |
| telemetry | `telemetry_task` | 50 ms | 2 | 384 / 1536 | PC 周期状态帧 | 300 ms |
| hmi | `hmi_task` | 20 ms | 1 | 1024 / 4096 | 按键事件、本地操作、逐带局部刷新 | 150 ms |
| diag | `diag_task` | 1000 ms | 1 | 384 / 1536 | 栈高水位、启动计数归档 | 2500 ms |
| idle | 静态分配 | — | 0 | 128 / 512 | 空闲 | — |

调度：抢占式，`configTICK_RATE_HZ=1000`，`configMAX_PRIORITIES=8`。
所有周期任务用 `vTaskDelayUntil`，不会因为执行时间波动而漂移；没有忙等循环。

## 2. 数据传递

| 通道 | 方向 | 实现 | 容量 |
|---|---|---|---|
| 请求环 | comm/hmi → control | `Request[16]`，SPSC + 临界区 | 16 条 |
| 应答环 | control → comm | `ReplySlot[16]`，SPSC + 临界区 | 16 条 |
| 按键事件 | control → hmi | `uint8_t[4]` 环 | 4 个 |
| 状态快照 | control → 所有读者 | 双缓冲式的整体拷贝 + 临界区 | 1 份 |
| UART 接收 | ISR → 任务 | 环形缓冲 256 B | 每链路 |
| UART 发送 | 任务 → ISR | 发送队列 192 B + 64 B 分块 | 每链路 |

没有动态内存，因此不存在内存泄漏；队列满时**丢弃并计数**（`dropped_tx`），不会阻塞。

## 3. 优先级反转与饥饿

- 没有互斥量，所有共享结构都用 `taskENTER_CRITICAL` 极短临界区保护（几个赋值），
  不存在"持锁睡眠"。
- UART 发送是非阻塞入队，comm 任务不会被慢速链路拖死。
- 低优先级 `hmi` 与 `diag` 同时为 1：两者都是 1 s / 20 ms 级，实际运行中不会互相饿死；
  `diag` 的窗口是 2.5 s，允许被 HMI 的整屏刷新挤占。

## 4. 实时性测量

- `DWT->CYCCNT` 记录每次 `control_step` 的真实执行时间，最大值写入状态帧（偏移 32）与健康帧。
- 超过 `CHEN_TASK_DEADLINE_MS`（20 ms）会置软故障 `overrun`，同时停止喂狗直到恢复。
- 数值来自实机运行，不是估算；当前无实物长跑数据，见 `TEST_REPORT.md`。

## 5. 看门狗策略

```c
mask = 0;
if (now - beat[control]   < 30)   mask |= CONTROL;
if (now - beat[comm]      < 60)   mask |= COMM;
if (now - beat[hmi]       < 150)  mask |= HMI;
if (now - beat[telemetry] < 300)  mask |= TELEMETRY;
if (now - beat[diag]      < 2500) mask |= DIAG;
if (mask == HEALTH_ALL) board_iwdg_feed();
```

- 只有"全部健康"才喂狗：任何一个任务卡死都会在 500 ms 内复位。
- 复位原因写入 RTC 备份寄存器，启动时转成 `FAULT_WATCHDOG` 并锁存，**不会自动恢复运动**。
- 连续 3 次异常重启后固件停在安全态（输出已断开），避免输出级反复上电。

## 6. 中断约束

- ISR 只做字节搬运、重新挂接收、唤醒发送，符合 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 约束。
- 不使用 DMA，避免 STM32H7 D-Cache 一致性问题进入安全相关路径。
- 所有外设等待都有超时：ADC 2 ms、VOS 就绪 100 ms、LSI 就绪与 IWDG 寄存器更新有循环上限。

## 7. 栈高水位

`diag` 任务每秒调用 `uxTaskGetStackHighWaterMark()` 取 5 个任务的最小剩余字数，
写入状态帧与健康帧（`stack_min_free`）。实物长跑时应观察该值不趋近 0；建议保留 ≥ 25 % 余量。
