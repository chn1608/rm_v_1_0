# 软件架构 V1.5.3

> **V1.5.4.4 增补（2026-12-16）**：任务/通信/驱动分层不变，仍在原 control 任务唯一输出。变化仅在电机与诊断增量：  
> 删除 V1.5.4.3 的供电无效/PE2 电机局部锁存，改为本拍许可 + 真实驱动/反馈故障锁存；RUN 真实输出 profile 的 PE2 首次健康后作为全局急停、未配置时硬件 NC1 兜底；当前拍 ADC+50 ms 年龄；时间换向；开环/闭环反馈分离；PE3 活动拒绝/新 ARM 零目标；STOP 前置/中途；LCD 电机隐式点动移除；SAVE 预切电删除且保存禁用；BLE 非零电机隔离；新增只读 `MOTOR_DIAG`（0x0F/0x8F，完成拍回答）；IWDG 首次真实心跳/遥测上限。  
> BENCH 与 RUN 同母线/PE2 基线，SIM 无执行器；首轮只交付 RUN 候选。现场验证和残余见 `V1.5.4.4_SAFETY_GATES.md`、`V1.5.4.4_FIELD_EVIDENCE.md`。

> **V1.5.4.3 增补（2026-12-15）**：仅电机域变化——`board_motor_set/enable` 可观察失败 + 状态/CCR preload、自由运行编码器差值、
> `speed_loop` 无效反馈返回 0/invalid、`app.c` 局部电机锁存（stall/encoder/driver/供电/PE2）、最终输出仲裁（STBY 先低/再清零）、
> 请求 epoch/session/STOP 清队列、每拍 8 条、LCD 实际电机状态。ADC/NVM/继电器/舵机/通信与 PC/Android 成功路径保持；
> 不引入 V1.5.4 的 PowerMonitor/MOTOR_DIAG/SYS_DIAG/NVM 改造或全局电机故障域。PE2 仍是成功版历史台架显示/硬件 NC1/NC2，
> 加上本轮电机局部门控；不是 V3.2 整车级最终安全方案。实际控制链/风险见 `V1.5.4.3_MOTOR_AUDIT.md`。

## 1. 分层

```
APP         app.c          任务创建、请求环/应答环、控制步、快照发布
Control     safety.c       安全状态机（唯一权威）
            chassis.c      斜坡/换向/堵转守卫
            servo_ctrl.c   角度→脉宽映射、速率限制
            speed_loop.c   轮速闭环（默认关闭，无有效测速则退化为开环）
            pid.c          整数 PID
Service     protocol.c     帧编解码、CRC、解析器
            snapshot.c     状态快照与线编码
            param_store.c  参数记录编解码 + Flash 追加写入
            faults.c       故障位名称
Debug       debug_service.c 只读应答 + 状态变更应用（权限矩阵）
Config      version.h / features.h / profile.h / board_config.h / params.c
Device      devices.h      设备函数表（motor/servo/power/voltage/speed/relay…）
            Real/          真实设备适配（调用 BSP）
            Mock/          SIM 用模拟设备
            keys.c         五向键窗口与消抖（纯逻辑）
BSP         board.c        时钟、PWM、ADC、编码器、继电器时序、IWDG、备份寄存器
            uart_link.c    两路 UART 中断环形缓冲 + 发送队列
            lcd.c/panel    ST7789V2 SPI 面板
            timebase.c     HAL 时基 = TIM6
            layout.sct     代码限于扇区 0–6，扇区 7 留参数
HMI         hmi.c/hmi_font.h 页面、局部刷新、文本目录
```

规则：`APP/Control/Service/Debug/Device` 不出现 HAL 头文件；只有 `BSP` 碰寄存器。
`Service/param_store.c` 的 Flash 部分用 `#if defined(STM32H723xx)` 隔离，主机测试只编解码记录。

## 2. 任务与所有权

| 任务 | 周期 | 优先级 | 栈（字） | 职责 |
|---|---:|---:|---:|---|
| control | 5 ms | 5 | 512 | 采集、安全步、请求应用、输出、快照、喂狗判定 |
| comm | 5 ms | 4 | 512 | 两路 UART 收帧、只读应答、应答发送 |
| telemetry | 50 ms | 2 | 384 | PC 周期状态帧 |
| hmi | 20 ms | 1 | 1024 | 按键事件消费、本地操作、局部刷新 |
| diag | 1000 ms | 1 | 384 | 栈高水位、启动计数归档 |

**唯一所有者**：只有 control 任务写 `Safety`、执行器输出与 `Snapshot`。
comm 与 hmi 只能投递请求（`CHEN_REQUEST_RING`，SPSC + 临界区），control 逐条应用并回填应答环。
例外：STOP/DISARM 不进请求环，comm 直接置 `stop_latch` 并立即应答，control 在周期最早处处理；
任意端口、任意 owner 都可停机。

数据流：

```
BLE/PC 帧 → comm 解析 → 只读? ─是→ debug_inline → 应答环 → 发送
                        └否→ 请求环 → control: debug_apply(真实 SafetyInputs) → 应答环
LCD 按键 → control 消抖 → 事件环 → hmi 任务 → 请求环 → control（同一条权限路径）
```

## 3. 安全状态机

```
BOOT → SELF_TEST → STANDBY ⇄ {LOCAL_ACTIVE, REMOTE_ACTIVE}
                      └→ FAULT（硬故障锁存，由 PE3 清除；V1.5.3 急停不进入锁存）
```

- ARM 前置：状态 STANDBY、硬故障为 0、互锁有效、RUN 配置下母线有效且在窗口内、
  远程（BLE 或 PC）还需各自链路有新鲜帧。V1.5.3 不再检查急停或 PE3。
- 每次 ARM 递增 `session`，软故障位清零；再使能确认仅作诊断（V1.5.3 不再是 ARM 前提）。
- V1.5.3：200 ms 运动死手只在非零运动指令期间运行；`(0,0)` 立即清除，
  ARM 空闲/松开方向不会 timeout；PC 上位机仍以 100 ms 周期保持链路。
- `want_power` = 已 ARM 或仍有受监督的远程会话（`link_watch`）：短断链不掉电，10 s 才断。
- 互锁、电压越界、设备失败、看门狗复位都是硬故障 → 断电 + 需 PE3 清除；
  V1.5.3 急停输入仅显示，不锁存故障。

## 4. 动力与执行时序

```
ARM → want_power → board_power_set(true)
      K2 吸合 → 100 ms → K1 吸合 → power_ready
      舵机在动力就绪前保持 1500 µs，之后按指令斜坡到目标
      STBY 仅在 (已 ARM ∧ power_ready) 时拉高
断电：K1 断 → 100 ms → K2 断（board_power_set(false) 逐 tick 推进）
```

## 5. 参数与持久化

- 22 个参数，分运行/安全/标定三类；安全与标定类必须停机且具备维护权限才能改。
- 参数记录版本 2；V1.5.0 的版本 1 记录（含 K1/K2 标定项）会被拒绝并回落默认值。
- ADC 采用"毫伏/计数 ×1000"的整数增益 + 偏移，两点标定后 `Reading.source` 从
  `uncalibrated` 变为 `measured`。
- Flash 扇区 7（`0x080E0000`）按 128 字节记录追加，最多 1024 条；启动时扫描最后一条有效记录，
  扇区满或全无效时在启动阶段（调度器与看门狗启动之前）擦除整理。

## 6. 关键设计决策

| 决策 | 取舍 |
|---|---|
| 不用 DMA 收串口 | 115200 下一字节一中断足够，且避免 D-Cache 一致性进入安全路径 |
| HAL 时基用 TIM6 | TIM1 被舵机占用、TIM2 保留给未来 CAN 节拍 |
| 参数追加写而非擦除写 | 128 KB 扇区擦除会阻塞 1–2 s，远超 500 ms 看门狗 |
| 状态载荷扩展而非改帧格式 | 三端解码成本低，回滚兼容 |
| 软/硬故障分离 | 200 ms 抖动不该强迫现场按按钮；断链必须；V1.5.3 急停仅显示 |
| 速度环默认关闭 | 轮径与最高转速未实测，猜出来的闭环比开环更糟 |
