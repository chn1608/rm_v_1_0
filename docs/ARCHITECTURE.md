# 软件架构 V1.5.4

> 范围：V1.5.4 工作区（`motor/v1.5.4`，未合并 `main`）。冻结的 V1.5.3M1 舵机基线不改；硬件依据 [V3.2](../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md)；差异与未关闭项见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md)。
> 本文的“已实现/已修复”只指代码、主机测试和构建层面。**V1.5.4 未烧录、未上电、未带载、未做手机/台架/30 min 测试**，不能据此宣称电机或整机通过。

## 1. 分层

```
APP         app.c          任务创建、请求环/应答环、控制步、快照发布
Control     safety.c       安全状态机（唯一权威）
            chassis.c      斜坡/换向/限幅/占空预算/反馈堵转
            servo_ctrl.c   角度→脉宽映射、速率限制
            speed_loop.c   轮速闭环（默认关闭，失效停机而非退回开环）
            pid.c          整数 PID
Service     protocol.c     帧编解码、CRC、解析器
            snapshot.c     状态快照与线编码（STATUS/MOTOR_DIAG/BUILD_INFO/HEALTH）
            param_store.c  参数记录编解码 + Flash 追加写入
            faults.c       故障位名称
Debug       debug_service.c 只读 inline 应答 + 状态变更应用（权限矩阵）
Config      version.h / features.h / profile.h / board_config.h / params.c
Device      devices.h      设备函数表（motor/servo/power/voltage/speed/relay…）
            Real/          真实设备适配（调用 BSP）
            Mock/          SIM 用模拟设备
            keys.c         五向键窗口与消抖（纯逻辑）
BSP         board.c        时钟、PWM、ADC、编码器、继电器时序、PE2/PE3、IWDG、备份寄存器
            uart_link.c    两路 UART 中断环形缓冲 + 发送队列
            imu.c          BMI088 SPI2 原始计数
            lcd.c/panel    ST7789V2 SPI 面板
            timebase.c     HAL 时基 = TIM6
            layout.sct     代码限于扇区 0–6，扇区 7 留参数
HMI         hmi.c/hmi_text.h 页面、局部刷新、文本目录
```

**HAL 包含事实（更正旧文档）**：并非“只有 BSP 碰 HAL 头文件”。实际包含 `stm32h7xx_hal.h` 的源文件为 `main.c`、`APP/app.c`（`HAL_GetTick`）、`Device/Real/real_devices.c`（`HAL_GetTick`）、`Service/param_store.c`（仅 `STM32H723xx` 下）、以及 BSP 的 `board.c/imu.c/lcd.c/timebase.c/uart_link.c`。边界规则应表述为：**只有 BSP 直接读写外设寄存器；APP/Control/Service/Debug 通过 `board`/`devices` 适配访问硬件，不直接操作寄存器**；`param_store` 的 Flash 段用 `#if defined(STM32H723xx)` 隔离，主机测试只编解码记录。

## 2. 任务与所有权

| 任务 | 周期 | 优先级 | 栈（字） | 职责 |
|---|---:|---:|---:|---|
| control | 5 ms | 5 | 512 | 采集、安全步、请求应用、输出、快照、健康/喂狗判定 |
| comm | 5 ms | 4 | 512 | 两路 UART 收帧、STOP/DISARM 锁存、只读应答、应答发送 |
| telemetry | 50 ms（参数可调） | 2 | 384 | PC 周期状态帧 |
| hmi | 20 ms | 1 | 1024 | 按键事件消费、本地操作、局部刷新 |
| diag | 1000 ms | 1 | 384 | 栈高水位、启动计数归档 |

**唯一所有者**：只有 control 任务写 `Safety`、执行器输出与 `Snapshot`；只有 control 采集 ADC 并发布按键原始值。comm 与 hmi 只能投递请求（`Request[16]`），control 逐条应用并回填应答环。V1.5.4 的请求携带入队时的 `session`、`epoch`、`rx_ms`，每拍最多处理 8 条；过期/旧 session/旧 epoch 的请求 NAK `ACK_STATE`，不执行。

**例外（停机路径）**：STOP/DISARM 不进请求环。comm 收到后立即置 `stop_latch` 并立即回 ACK；本地电机页在已有 owner 时按中心键也直接置 `stop_latch`。`stop_latch` 不占环、不看 owner，即使请求环满也能停机；control 在下一拍最早处消费，执行 `safety_stop`、清空请求环并递增 `epoch`，再复位运动/速度环/堵转锁存。故障或失权同样清空队列并递增 `epoch`。因此旧目标不能在 STOP/故障后被重放。

数据流：

```
BLE/PC 帧 → comm 解析 → 只读? ─是→ debug_inline（从快照）→ 应答环 → 发送
                        └否→ 请求环（session/epoch/rx_ms）→ control:
                             debug_apply(本拍真实 SafetyInputs) → 应答环
STOP/DISARM（远端）→ stop_latch → control 下一拍最早处执行 + 立即 ACK；本地 STOP 无线上 ACK
LCD 按键 → control 消抖 → 事件环 → hmi → 本地 STOP 直接 stop_latch / 其余入请求环
```

- 本地请求（ARM/MOTION/SERVO）与 BLE/PC 走同一权限与安全路径，但**不产生线上应答**，不会把本地 seq/ACK/NAK 注入 BLE。
- `debug_inline()` 只读快照；`debug_apply()` 由 control 用本拍采集的真实安全输入调用，不用上一拍快照。
- 静态分配、无堆；请求环满 NAK、应答环满丢弃计数，均不阻塞。

## 3. 安全状态机

```
BOOT → SELF_TEST → STANDBY ⇄ {LOCAL_ACTIVE, REMOTE_ACTIVE}
                      ├→ FAULT（硬故障锁存，PE3 清除）
                      └→ ESTOP（PE2 断开，硬件 NC1 同时切断线圈；释放后仍需 PE3）
```

**ARM 前置（V1.5.4）**：状态 `STANDBY`；无硬故障；`reenable_required=false`；互锁有效（RUN/BENCH 下 PE2 闭合）；本拍母线有效且在窗口内；BLE/PC 作为 owner 时本链路有新鲜有效帧；本地 owner 需中心键确认；`!estop`；SIM 不可 ARM/输出（`CHEN_REAL_OUTPUTS=0`）。
- 欠压/过压：默认下限 12000 mV；上限由 `BOARD_VBAT_OVERVOLT_MV=17500` 与参数 `vbat_max` 默认 17400 共同决定，**有效过压 = 17400 mV**；标定后目标 16800 mV（A-4 未完成）。电压无效或越界一律 `FAULT_POWER`（fail-closed），ARM 也拒绝；BENCH 与 RUN 同样执行。
- `arm_require_local` 是遗留项：远程 owner 的 ARM 不要求本地确认，只有本地 owner 需要 `local_ack`；当前没有修改该参数的可用入口（见 §6）。

**PE2 急停（V1.5.4 恢复联锁）**：RUN/BENCH 监控 NC2；断开即 `FAULT_ESTOP`、状态 `ESTOP`、撤权、清运动/舵机、请求断电、拒绝 ARM；释放后仍需 PE3 才能回 `STANDBY`。SIM 不监控真实输入。硬件 NC1 仍独立切断 13 V 线圈回路，软件不得用“STBY 低/PWM 0”替代急停（V3.2 §3.3）。

**PE3 再使能**：必须按在**上电/复位、硬故障、长断链（10 s）、链路恢复、急停释放后**；普通 STOP 与软故障（超时/堵转/编码器/overrun）后可直接重新 ARM，无需 PE3。活动态按 PE3 被拒绝，防止清掉活动会话并重放旧目标；PE3 确认单次消费，`reenable_ok` 在 60 s 后自动失效但**仅作诊断**，ARM 的实际门限是 `reenable_required=false` 且无硬故障（当前代码不把 60 s 过期重新置为必需）；清除硬故障并回 `STANDBY`。V1.5.3 的“PE2 仅显示、PE3 不参与 ARM”已作废。

**链路监督**：按授予会话的链路（BLE 或 PC）分别监督。500 ms 无有效帧 → 停运动、撤权、保留 K1/K2（`link_stage=DEGRADED`）；持续 10 s → `FAULT_LINK`，按 K1→K2 断电；链路恢复后置 `reenable_required`，需 PE3 再 ARM。短断链不立刻掉电，重连不需要继电器循环。

**命令有效期**：200 ms 运动死手只在非零 MOTION 期间运行，`(0,0)` 立即清除；ARM 后空闲不 timeout；`motion_timeout_ms` 参数（默认 200，50–1000）已接入。SERVO 超时 300 ms 只置 `servo_valid=false` 并保持最后脉宽，不触发底盘故障（保持冻结舵机行为）。

**PC/BLE 权限差异（保留并登记）**：V1.5.4 的 PC 与 BLE 都是 remote owner，PC 可 ARM/DISARM/MOTION/SERVO/STOP；这**不同于 V3.2 §6.2 的“PC 不能 ARM/MOTION/SERVO”**。为保护已现场验证的 PC 有线舵机路径，V1.5.4 有意保留 PC 权限；两者同样受 PE2/PE3/电压/链路/超时约束。安全/标定参数对 PC 一律拒绝。

**K1/K2 语义**：V3.2 C01 后无继电器反馈；`K1/K2` 只有命令意图。状态显示 `power_stage`/`k1_cmd`/`k2_cmd` 不能当作触点已吸合；STATUS 40/42=`0xFFFF`，`CHEN_FEATURE_RELAY_FEEDBACK=0`（feature bit3=0）。

## 4. 动力与执行时序

```
ARM → want_power → board_power_set(true)
      K2 吸合 → 100 ms → K1 吸合 → power_ready
      舵机在 power_ready 前保持 1500 µs，之后按指令斜坡到目标
      STBY 仅在 (已 ARM ∧ power_ready ∧ 母线有效 ∧ !estop) 时拉高
断电：K1 断 → 100 ms → K2 断（board_power_set(false) 逐 tick 推进）
```

- T0（MCU 刚复位）：执行器引脚先由 `board_safe_defaults()` 置安全低（PE13/14、PC11/12、PC10、PE0/1）；HAL/时钟初始化在之后。RUN/BENCH 的 PB4–PB7 与 PE2/PE3 配置在 BSP 初始化中完成（SIM 跳过真实外设初始化）。
- 急停 NC1 断开 → K1/K2 线圈失电 → K1 释放（VM 断）→ K2 释放（UBEC 输入断）；主控走 U4 常电，仍可记录/上报（V3.2 §3.1/§6.8）。软件 PE2 联锁与 NC1 是两条独立证据。
- 斜坡只在 `drive_allowed`/`permit` 为真（ARM ∧ power_ready ∧ 母线有效 ∧ !estop）时推进；STOP/故障/失权同拍禁止新斜坡。
- 最终输出仲裁使用所有 guard 之后的**最新**安全状态：失权/故障时先断 STBY 再清零 CCR/方向，健康驱动时先写命令再拉高 STBY。
- 硬件阻断（PB5/PB4/PB6/PB7、PC13–15/BLE 供电、编码器电平）未关闭前不得带载；见 §10 与 `HARDWARE_TODO.md`。

## 5. 电机控制链（V1.5.4）

1. **采样**：control 每拍 `board_analog_refresh()`（2 级 ADC，每级 1 ms 超时）；`encoder_update()` 通过 `real_speed()` 读取 `board_encoder_delta()`（自由运行 16 位差值，首拍 seed，读后不清零），以 ≥20 ms 窗口换算 rpm 并给出有效位；`board_encoder_total()` 供诊断。
2. **安全步与请求**：`safety_step()` 后应用请求；`safety_motion()` 要求 owner/session 匹配、序号严格递增、范围 ±1000；`safety_servo()` 独立于运动心跳。
3. **允许条件**：`drive_allowed = 已 ARM ∧ REAL_OUTPUTS ∧ power_ready ∧ 母线有效 ∧ !estop`；否则目标清零。
4. **速度环**：`speed_loop_step()` 默认关闭，关闭时显式透传开环目标；使能后若编码器未就绪/测量无效，返回 0 并置 `invalid`，应用层对非零请求报 `FAULT_ENCODER`，**不再静默退回开环**。默认 `PARAM_SPEED_LOOP=0`，闭环未调参。
5. **底盘整形**：`chassis_set_wheels_at()` 限幅（`motor_limit`）、斜坡（`motor_ramp`/5 ms）、换向过零保持（`reversal_ticks`，默认 20 拍=100 ms）；占空预算为 700‰ 阈值、连续 2000 ms、10 s 窗口内 5000 ms 双轮合计，按轮与共享计数，latch 在 STOP/ARM/故障时释放但**保留滚动窗口预算**。
6. **反馈堵转**：`chassis_feedback_step()` 在输出 ≥200‰、经过 200 ms 启动/换向宽限后，零速或无效反馈持续 2000 ms 触发；无效反馈报 `FAULT_ENCODER`，有有效 RPM 但零速报 `FAULT_STALL`；低占空也监控；开环但编码器可用时仍启用。阈值是默认/工程值，未台架标定。
7. **最终仲裁**：反馈检查在最终输出仲裁之前，故本拍触发堵转/编码器故障时本拍即禁止输出；`board_motor_set()` 写方向/CCR，`board_motor_enable(true)` 最后拉高 STBY；失败时先 `board_motor_enable(false)` 再清零并报 `FAULT_DEVICE`。
8. **诊断**：`MOTOR_DIAG` 发布指令、斜坡后输出、CCR 编程值、方向、STBY、K1/K2 命令意图、编码器 delta/total、RPM 有效位、堵转/预算/编码器无效标志、闭环状态与 `last_deny`。CCR 是定时器比较值，不是示波器波形；`K1/K2` 不是触点反馈。
9. **边界**：以上全部只经代码/主机测试；PWM 波形、方向、开环多档、编码器计数/RPM、闭环、堵转、温升、30 min 均**未执行**（见 `HARDWARE_TODO.md` §6）。

## 6. 参数与持久化

- 22 项参数，分运行（runtime）/安全（safety）/标定（cal）三类。安全与标定类在 `params_set()` 要求 `stopped` 且 `svc->maintenance`；PC 对非 runtime 一律 `DENIED`。**当前 V1.5.4 没有把 `maintenance` 置真的入口**（PC/BLE/本地均未设置），因此安全/标定参数实际上只能使用默认值/编译常量；只有 runtime 类（`telemetry_ms`、`motor_ramp`、`servo_slew_us`）可通过协议调整。该缺口已登记，不能声称“本地维护可改全部参数”。
- 参数记录版本 2；V1.5.0 的版本 1 记录（含 K1/K2 标定项）会被拒绝并回落默认值。
- 参数修订触发控制任务应用：`apply_runtime_params()` 重配斜坡/限幅/换向与舵机斜率；停机时 `apply_stopped_params()` 重配 ADC 标定、堵转、速度环/PID 等。`servo_center_us/min_us/max_us` 当前不热应用：`servo_init()` 只在 `app_init()` 调用，未见 ARM 路径重载（代码注释所称“下次 ARM/重启”与实现不完全一致）；`motion_timeout_ms`、`link_timeout_ms`、`vbat_min/max`、`arm_require_local` 在运行时按当前值读取。
- 保存：`PARAM_SAVE` 只在非活动态接受；若已停机但仍有动力请求则先经 `safety_stop` 断电再校验；活动态 NAK `ACK_STATE`。`param_store_save()` 只向扇区 7 的首个空槽追加 128 B（最多 1024 条），**不运行时擦除**；满时拒绝，待下次启动压缩。
- 启动：`param_store_load()` 扫描最后有效记录并**写回活动参数**；`next_slot` 取首个空槽，不覆盖脏槽；整扇区无有效记录或有效记录占满时，在调度器与 IWDG 启动前擦除并回写最新有效记录。旧版“load 不回写”已修复。
- 标定：PC4 默认 8864 mV/count×1000（11:1、3.3 V 基准）；V3.2 §11.1/M16 虽记“已实测符合”，但仓库无两点标定记录/误差值，`Reading.source` 仍为 uncalibrated，A-4 按未完成处理；有效过压 17400 mV，目标 16800 mV。
- `board_iwdg_hold()` 未被调用；参数保存不再依赖持有期代喂，见 `FREERTOS_TASKS.md` §6。

## 7. 诊断与协议边界

- 协议版本仍 **0x10**；STATUS 仍 **48 B（layout 2）**、兼容 36 B；VERSION **12 B**；ACK/NAK 5 B。没有为 V1.5.4 新协议改变旧字段含义。
- 新增只读命令：`MOTOR_DIAG 0x0F→0x8F`（64 B layout 1，见 §5.8）、`BUILD_INFO 0x12→0x92`（16 B layout 1，版本字符串 `"1.5.4"`）；两者由 comm inline 应答，请求载荷必须为空。0x10/0x11 留空以避免与 ACK/NAK 冲突。
- 功能位新增 bit13/bit14；RUN 预期 `0x007F37`；bit3/6/7=0。`STATUS` 偏移 40/42 在无继电器通道时发送 `0xFFFF`，HMI 显示 N/A；`MOTOR_DIAG` 的 `k1_cmd/k2_cmd` 只是命令意图。
- PC/Android 均按 36 B/48 B 兼容读取；旧固件不发送新查询。主机/PC/Android 测试通过不等于实物通过。

## 8. 关键设计决策

| 决策 | 取舍与 V1.5.4 状态 |
|---|---|
| 不用 DMA 收串口 | 115200 下一字节一中断足够，避免 D-Cache 一致性进入安全路径 |
| HAL 时基用 TIM6（优先级 15） | TIM1 被舵机占用、TIM2 保留；HAL tick 与 RTOS SysTick 分离 |
| 参数追加写而非擦除写 | 运行时只追加 128 B；满扇区仅在启动、IWDG 前压缩；IWDG hold 未使用 |
| 状态载荷扩展而非改帧格式 | STATUS 48 B/VERSION 12 B/协议 0x10 不变；诊断用独立只读命令 |
| 软/硬故障分离 | 超时/堵转/编码器/overrun 为软故障，可重新 ARM；急停/断链/电压/设备/看门狗等为硬故障，需 PE3 |
| 速度环默认关闭 | 每圈计数、方向、轮径与最高转速未标定；使能后失效即停机，不静默退开环 |
| PE2/PE3 恢复 V3.2 语义 | V1.5.3 台架放宽被替换；V1.5.4 未上电验证，不能当作已通过 |
| 保留 PC 有线遥控 | 与 V3.2 §6.2 单远程 owner 不同；保护已现场验证的 PC 路径，差异登记 |
| 本地 STOP 走 out-of-band | 任意 owner、任意端口可停机，不排队、不依赖请求环 |
| SIM 编译隔离 | SIM 不初始化真实 PWM/ADC/编码器/IMU/LCD，不 ARM/输出；无上板示波器确认 |

## 9. V1.5.3 → V1.5.4 关键变化

| 项 | V1.5.3 冻结 | V1.5.4 |
|---|---|---|
| PE2 | 仅显示 | RUN/BENCH 联锁；断开锁存 ESTOP、断电请求、拒绝 ARM |
| PE3 | 仅清硬故障 | 上电/复位、硬故障、长断链/恢复、急停释放后必须；STOP/软故障无需；活动态拒绝 |
| 电压 | 用上一拍快照；无效 fail-open；BENCH 无窗口 | 本拍采样；无效/越界 `FAULT_POWER`；ARM 也要求；BENCH 同样 |
| 请求/STOP | 入环、无 epoch/session | 入队带 session/epoch/rx_ms；STOP/故障清队+epoch；每拍≤8；本地 STOP out-of-band |
| 电机保护 | 单一占空限时 | 按轮反馈堵转 + 共享占空预算；换向/斜坡门控；先断 STBY 再清零 |
| 闭环 | 反馈无效时静默退开环 | 默认关闭；使能后失效返回 0 并报 `FAULT_ENCODER` |
| 编码器 | 读后清零/滤波 4 | 自由运行差值；CKD=DIV4+滤波 15（约 4.27 µs，待台架） |
| 参数 | load 不回写；安全参数不可达 | load 回写/脏槽/满扇区启动压缩；`motion_timeout` 接入；维护入口仍缺 |
| 诊断 | 无 | `MOTOR_DIAG`/`BUILD_INFO`、feature bit13/14；STATUS/VERSION 不变 |
| 硬件事项 | 未系统登记 | PB5/PB4/PB6/PB7、PC13–15、编码器电平登记为未关闭阻断 |

## 10. 已知边界与未验证项（不是“无已知未完成项”）

- **硬件阻断（未关闭）**：PB5=CAN2_RX（U3）与左编码器 E1B；PB4 与 LCD SPI1_MISO/NJTRST（U13 pin5，22R）；PB6=CAN2_TX、PB7=DCMI_VSYNC；PB4–PB7 不在 24Pin 扩展；PC13–15/可控 5V/BLE 供电路径；编码器输出类型/掉电/上拉/串阻；TB6612 BIN1/BIN2 的 H1.3/H1.4 在 V3.2 与模块原理图 V1.0 中相反。**确认前不得电机带载**。
- **V1.5.4 未执行**：烧录/读回、上电、K1/K2/VM/VCC/STBY、20 kHz 波形、方向、开环多档、编码器实际计数/方向/RPM、闭环、STOP/超时/断链/急停/PE3、温升/电流、30 min、手机 BLE/PC 真机。V3.2 §10.4 G1–G5、§12.1 A-01–A-04 均未关闭。
- **软件缺口**：无 fake-BSP/FreeRTOS 的 APP 控制链集成测试，`board.c` 与 `app.c` 仍主要靠编译/代码审查；ADC/IMU 在控制任务内可能阻塞；IWDG/WFI 异常路径未验证；维护参数入口缺失；`arm_require_local` 仅遗留；`servo_center/min/max_us` 不热应用；PE3 的 60 s 窗口未作为 ARM 硬门限；NVM 满扇区/掉电未做故障注入；远端 STOP 为“收到 ACK、下一拍执行”，未做并发压力。
- **标定未做**：PC4 两点标定、编码器每圈/方向、轮径、电机最高转速、舵机机械限位/中位、PID/闭环、堵转阈值与 20 kHz 实测。
- **官方中期提交**：截止 **2026-12-20 23:59**；需视频、技术文档、代码与仓库地址；**AI 不自行评分**。当前证据缺口（无独立真机日志/视频/实测）如实保留，不得以代码/主机测试替代现场结论。
