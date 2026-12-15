# 通信协议 V1.5.4（三端共用；V1.5.3M1 / Android M1a 为冻结历史）

帧格式自 V1.0 起未变；协议版本仍为 `0x10`。V1.5.4 不改帧结构、STATUS 48 B（layout 2）、VERSION 12 B 与 36 B 兼容，
只新增两个只读命令（`MOTOR_DIAG 0x0F`、`BUILD_INFO 0x12`）和 VERSION 功能位 bit13/14，并恢复 PE2/PE3/电压/堵转/编码器
等控制与保护语义。协议版本（帧内 `0x10`）与产品版本（1.5.4）独立管理：产品升级不得无意义地改帧结构。

> **版本与冻结记录（2026-12-15）**
> - **V1.5.4（当前）**：固件 `1.5.4`、PC `V1.5.4`、Android `1.5.4` / versionCode 13；工作分支 `motor/v1.5.4`，未合并 `main`。
> - **冻结舵机基线**：tag `servo-release-20261215` → 源码 `0949ca7`（固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a/code 12）；
>   当前 `main` / `maintenance/v1.5.3m1` 为冻结文档提交 `6511747`。V1.5.4 不移动冻结 tag、不覆盖旧 HEX/APK/旧图。
> - **V1.5.3M1 / Android M1a（历史）**：协议版本仍 `0x10`，帧格式、命令字、载荷布局和控制/保护语义全部不变；
>   固件/HEX、参数表均未修改；原成功 APK 保留，M1a 维护 APK 只改上层会话节奏/UI，不要求重新烧录固件，PC 工具不重装。
> - **本文标注约定**：**已验证**＝本轮主机测试/PC 单元测试/Android JVM 测试或构建实测；**计算值**＝按公式/设计值推算；
>   **待确认**＝硬件、台架、真机或现场尚未执行，不得当作已验证。V1.5.4 未做电机带载、编码器标定、闭环、温升或 30 min 实测。
> - 文中明确标注“V1.5.3 历史”的条目只用于回滚/对照，**不得当作 V1.5.4 现行安全规则**。

## 1. 帧格式

```
偏移  长度  字段
 0     2   帧头 0xA5 0x5A
 2     1   协议版本 0x10
 3     1   命令字
 4     1   载荷长度 n（0..64）
 5     2   序列号 seq，小端 u16
 7     n   载荷
 7+n   2   CRC-16/CCITT-FALSE，小端，覆盖偏移 2 .. 6+n
```

- CRC-16/CCITT-FALSE：poly 0x1021，init 0xFFFF，不反射，无末异或。
- 单帧最大 73 字节。**帧间超时 100 ms**：半帧在 100 ms 内没有后续字节即整帧丢弃并计入 `expired`。
- 序列号用于丢弃重复/回放：`MOTION` 要求严格递增（半区比较，处理回绕）；重复或旧序号被拒。
- **主动遥测与查询应答**：`telemetry_task` 周期性广播 `MSG_STATUS_REPLY`，序列号为 **0**；对只读查询的应答回显请求序号。
  PC 以主动流为主，仅在无主动流时低频查询；命令与查询共享序号源并跳过 0，查询回复只在对应序号在途/最近窗口内识别。
  Android 采用 200 ms STATUS 轮询 + 100 ms 心跳，不依赖主动流。
- 命令 0x01–0x7F 为请求，应答置 bit7（0x82…）。`0x10/0x11` 刻意留空（避免 `request|0x80` 与 `MSG_ACK=0x90`、`MSG_NAK=0x91` 冲突）。
- **V1.5.4 入队纪律**：会改变状态/运动的请求进入 16 槽请求环，携带入队时的 `session`、`epoch`、`rx_ms`；
  控制任务每 5 ms tick 最多处理 **8 条**。`STOP`/`DISARM` 不入环（见 §7.1）。只读查询在通信任务内联应答，不占请求环。

## 2. 命令表

| 命令 | 值 | 请求载荷 | 应答 | PC | BLE | 本地 |
|---|---|---|---|---|---|---|
| PING | 0x01 | — | ACK（detail=now_ms） | ✔ | ✔ | ✔ |
| STATUS | 0x02 | — | 0x82，48 B | ✔ | ✔ | — |
| PARAM_GET | 0x03 | u8 id | 0x83，21 B | ✔ | ✔ | ✔ |
| PARAM_SET | 0x04 | u8 id + i32 值 | ACK / NAK | 仅运行时类 | 仅运行时类 | 维护类（当前无 UI） |
| STOP | 0x05 | — | ACK（收到即回；见 §7.1） | ✔ | ✔ | ✔（中键，带外） |
| ARM | 0x06 | — | ACK（detail=session） | ✔（受 PE2/PE3/电压/链路约束） | ✔（同左） | ✔（中键） |
| DISARM | 0x07 | — | ACK（与 STOP 同义） | ✔ | ✔ | ✔ |
| MOTION | 0x08 | i16 左 + i16 右（‰） | 0x88，4 B | ✔ | ✔ | ✔（±300‰ 点动） |
| SERVO | 0x09 | u16 µs | ACK（detail=µs） | ✔ | ✔ | ✔（±20 µs 步进） |
| HEALTH | 0x0A | — | 0x8A，20 B | ✔ | ✔ | — |
| VERSION | 0x0B | — | 0x8B，12 B | ✔ | ✔ | — |
| FAULTS | 0x0C | — | 0x8C，12 B | ✔ | ✔ | — |
| PARAM_SAVE | 0x0D | — | ACK（detail=revision） | ✔（仅停机；不再预切动力） | ✔（仅停机） | — |
| IMU | 0x0E | — | 0x8E，16 B（原始计数） | ✔ | ✔ | — |
| **MOTOR_DIAG** | **0x0F** | — | **0x8F，64 B layout 1**（§14.1） | ✔（按 bit13 门控） | ✔（按 bit13 门控） | — |
| **BUILD_INFO** | **0x12** | — | **0x92，16 B layout 1**（§14.2） | ✔（按 bit14 门控） | ✔（按 bit14 门控） | — |

**权限（V1.5.4）**

- PC（USART1）与 BLE（UART7）**同为 remote owner**，可 ARM/DISARM/MOTION/SERVO/STOP；同一时刻只有一个 owner。
  这是对 V3.2 §6.2“单一远程 owner”的**有意保留差异**，用于保护 V1.5.3 已验证的 PC 有线遥控路径；差异已在
  [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) §1 登记。PC 会话按 **PC 链路**监督，BLE 会话按 **BLE 链路**监督。
- **ARM 条件（RUN/BENCH）**：状态为 STANDBY；PE2（NC2）闭合（无急停锁存）；母线采样有效且在本周期窗口内；
  该 owner 链路最近有有效应用帧；`reenable_required == false`（即不处于“需 PE3 再使能”状态）；无硬故障锁存。
- **PE3 再使能（V1.5.4）**：上电/复位、硬故障锁存、长断链（10 s）/链路恢复、急停释放后必须按 PE3；普通 STOP 与软故障
  （timeout/stall/encoder）后可直接再次 ARM。活动态 PE3 被拒绝，不能清状态或重放旧目标。详见 §11.3。
- `PARAM_ARM_REQUIRE_LOCAL` 为遗留记录：默认 1，但**不构成远程 ARM 的物理再使能旁路**；远程 ARM 是否放行由
  `safety_arm()` 的 PE2/PE3/电压/链路条件决定。
- **STOP/DISARM 任意来源、不排队、带外受理**：收到即回 ACK，控制任务下一 5 ms 拍执行（精确语义见 §7.1）；本地中键 STOP 为带外操作，可打断 PC/BLE/本地任一 owner。
- **参数**：运行时类（`telemetry_ms`、`motor_ramp`、`servo_slew_us`）PC 与 BLE 均可写（代码路径允许，即使已 ARM；当前发布
  GUI 没有参数编辑界面）；安全/标定类仅接受本地维护权限，而 V1.5.4 固件**尚未实现 LCD 参数菜单、`maintenance` 标志不会置位**，
  因此实际无法从 PC/BLE/本地设置（返回 `NAK 1`）。详见 §10 与 [`DEBUG_GUIDE.md`](DEBUG_GUIDE.md)。
- 新增 `MOTOR_DIAG`/`BUILD_INFO` 为只读查询：**新主机必须先检查 `VERSION.features` bit13/bit14 再发送**；旧固件不认识时会回
  `NAK 3 (unknown)`，新主机应停止该查询并降级显示，不影响 ARM/操控。旧主机不发送这两个查询即可继续工作。

## 3. STATUS 应答（0x82，48 字节，layout 2）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u8 | 载荷布局版本 = 2 |
| 1 | u8 | 状态：0 BOOT / 1 SELF_TEST / 2 STANDBY / 3 LOCAL / 4 REMOTE / 5 FAULT / 6 ESTOP |
| 2 | u8 | 控制权：0 NONE / 1 LOCAL / 2 BLE / 3 PC |
| 3 | u8 | flags（见下） |
| 4 | i16 | 左轮指令 ‰（MOTION 下发的目标/限幅前指令） |
| 6 | i16 | 右轮指令 ‰ |
| 8 | i16 | 左轮输出 ‰（斜坡/保护后的实际输出） |
| 10 | i16 | 右轮输出 ‰ |
| 12 | u16 | 舵机软件输出脉宽 µs（斜坡/保持后的软件计算值，**不是**独立机械位置反馈） |
| 14 | i16 | 舵机指令角度，**单位 0.01°（百分度/centidegree）**；目标/指令值。字段历史/PC 变量名 `servo_decideg` 有误导性，见 §3.1 |
| 16 | u16 | 母线电压 mV（`flags.1`=1 时有效；标定前数据源为 `uncalibrated`，见 §5） |
| 18 | u16 | 电流 mA（`flags.2`=1 时有效；本硬件无电流采样，恒 0） |
| 20 | u32 | 故障字（见 §6） |
| 24 | u32 | 运行秒数 |
| 28 | u16 | 有效帧数（饱和到 65535） |
| 30 | u16 | 错误帧数（饱和到 65535） |
| 32 | u16 | 最坏控制循环 µs |
| 34 | u8 | 母线数据源（见 §5） |
| 35 | u8 | 电流数据源 |
| 36 | i16 | **左轮实测转速 rpm**（layout 2 新增；无效时填 0，有效性见 §3.2） |
| 38 | i16 | **右轮实测转速 rpm**（同上） |
| 40 | u16 | **K1 后电压 mV**；V3.2 C01 起恒 `0xFFFF`（未装配，无通道，**不是触点反馈**） |
| 42 | u16 | **K2 后电压 mV**；同上 |
| 44 | u16 | **单轮高占空计时 ms**（输出 ≥ 阈值时累计、低于阈值时递减；左右取较大值；不是“满占空比累计”，V1.5.4 按轮堵转/共享预算见 §14.1） |
| 46 | u8 | **flags2**（见下） |
| 47 | u8 | **任务健康位图** |

`flags`（偏移 3）：

| 位 | 含义 |
|---:|---|
| 0 | motion_permitted（输出许可：已 ARM 且功率级/电压/PE2 等条件允许；不是“已收到 MOTION”） |
| 1 | 母线电压有效 |
| 2 | 电流有效（本硬件恒 0） |
| 3 | 动力请求/电源序列已启动（stage ≥ 1：K2 或 K1+K2 **命令意图**；无 K1/K2 触点反馈） |
| 4 | BLE 链路有效：最近一个**有效应用帧**在当前链路窗口内（`link_timeout_ms`，默认 500 ms、有效下限 500 ms）；不是按 LINK 引脚判断 |
| 5 | PC 链路有效：同上，按 USART1 有效应用帧 |
| 6 | K1 触点后电压已建立（V1.5.1 起恒 0：无通道） |
| 7 | K2 触点后电压已建立（V1.5.1 起恒 0：无通道） |

`flags2`（偏移 46，layout 2 才有）：

| 位 | 含义 |
|---:|---|
| 0 | 急停输入触发（**V1.5.4：RUN/BENCH 监控 PE2，断开即 ESTOP 联锁**；SIM 不监控恒 0） |
| 1 | PE3 再使能已确认且未使用（`reenable_ok`，60 s 诊断窗口；V1.5.4 的 ARM 门槛是 `reenable_required`，不是该位；60 s 后该位归零但不会重新要求 PE3，除非又发生上电/硬故障/长断链/急停/链路恢复） |
| 2 | 编码器驱动就绪（`board_encoder_ready()`；**不是**单轮 RPM 有效位） |
| 3 | 链路降级（当前 owner 链路超时未刷新，动力保持） |
| 4 | 链路丢失（10 s，已断电锁存） |
| 5 | 本次启动来自看门狗复位 |
| 6 | 速度闭环启用（参数 `speed_loop`；默认关闭） |
| 7 | 参数存储可用 |

兼容：解码器必须同时接受 36 字节（layout 1，无偏移 36–47）与 48 字节。固件 V1.5.4 始终发送 48 字节；PC 只接受 36/48，
Android 对 36–47 B 按 layout 1（layout2=false）、≥48 B 按 layout 2 取前 48 B 字段处理；更短拒绝。36 B 帧的 36–47 字段按
“不存在”处理（PC 置空/0，Android 按 0 且 layout2=false）。

### 3.1 舵机角度单位勘误（审计修正，必须按此理解）

- 固件 `snapshot.c` 写入：`servo_mdeg / 10`。`servo_mdeg` 是**毫度**（mdeg），因此线上字段实际单位是 **0.01°（百分度/centidegree）**，
  不是旧文档写的 0.1°（decideg）。`0.01°` 与 PC 变量名 `servo_decideg` 不一致，属于历史命名遗留。
- PC 解码：`servo_mdeg = wire × 10`（毫度）；GUI 显示度：`+23.4°` 对应线上值 **2340**、`servo_mdeg=23400`。
  旧文档示例“23400 → +23.4°”实际是 `servo_mdeg`，不是 wire 值；按旧文“wire=23400 → 234°”是错的。
- `servo_mdeg` 与 `monitor.py --csv` 原列仍保持毫度，不改名/不覆盖；缺失显示 `--`，`0 → 0.0°`。
- 舵机输出脉宽（偏移 12）是斜坡/保持后的软件输出 µs；与目标角度短时不同属正常控制过程。LD-220MG 无位置反馈，
  不能据此宣称实际机械角度精度。300 ms 舵机超时保持冻结成功语义（不改为严格冻结当前脉宽）。

### 3.2 转速/RPM 有效性与编码器边界

- `real_speed()` 以编码器计数在 ≥20 ms 窗口内换算 RPM（`4680 counts/rev` 为**设计值**，未做实物标定）；窗口首次满足后
  `valid=true`。**零转速也是有效值**（计数为 0、`valid=true`）；因此 `valid` 不能区分“停转”与“指令为零”，也不能完全区分
  “编码器断线/无计数”与“真零速”。编码器未就绪或尚未攒满 20 ms 时 `valid=false`，STATUS 偏移 36/38 填 0。
- 每轮 RPM 有效位在 `MOTOR_DIAG` flags bit6/7（`left/right_rpm_valid`）；`STATUS.flags2.2` 只是编码器驱动就绪。定位/测速时请结合
  `MOTOR_DIAG` 的 flags bit6/7、`enc_delta`、`enc_total`、`encoder_invalid` 与 `guard_tripped` 判读。
- 编码器方向符号、每圈计数、低速阈值均**未标定**；`4680 = 13 × 90 × 4` 是设计/手册值。低速/堵转判据与滤波参数需台架确认（§14.1、DEBUG_GUIDE §4.4）。

## 4. HEALTH 应答（0x8A，20 字节）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u32 | 有效帧总数 |
| 4 | u32 | 错误帧 + CRC 错误 |
| 8 | u32 | 超时（半帧）次数 |
| 12 | u16 | 最坏控制循环 µs |
| 14 | u8 | 状态枚举 |
| 15 | u8 | BLE 模块原始引脚（bit0 LINK，bit1 STA）；**仅诊断**，链路监督按有效应用帧 |
| 16 | u8 | 任务健康位图（bit0 control / 1 comm / 2 hmi / 3 telemetry / 4 diag） |
| 17 | u8 | 复位原因（见 §8） |
| 18 | u16 | 启动计数 |

- 链路监督使用“最近有效应用帧”而非 LINK/STA 引脚；LINK（PD14）与 STA（PD15）仅上报原始电平（极性/可用性待硬件确认）。
- 遥测任务健康窗口随 `telemetry_ms` 动态变化：`max(telemetry_ms + 100, 300) ms`（默认 50 ms → 300 ms）。
  仅当 5 个任务健康位齐全时喂独立看门狗（500 ms）。

## 5. 版本与数据源

VERSION 应答（0x8B，12 字节，V1.5.4 未变）：`major, minor, patch, profile, protocol, params_revision(u32 LE), features(u24 LE)`。

- V1.5.4 固件应答 `major=1, minor=5, patch=4`、`protocol=0x10`；`profile`：1 SIM / 2 BENCH / 3 RUN。
- **完整版本串**由 `BUILD_INFO(0x12)` 返回（如 `"1.5.4"`，后续迭代 `"1.5.4.1"`）；VERSION 的 3 字节只表达 major/minor/patch。
- **feature bits**（与 `features.h` 的 `CHEN_FEATURE_BITS` 一一对应；V1.5.4 新增 bit13/14）：

| 位 | 功能 | V1.5.3 | V1.5.4 |
|---:|---|---:|---:|
| 0 | 动力输出（ACTUATION） | 1 | 1 |
| 1 | 编码器测速 | 1 | 1 |
| 2 | 急停输入（V1.5.4：RUN/BENCH 联锁；V1.5.3 仅显示） | 1 | 1 |
| 3 | 继电器反馈（PA4/PA6） | **0**（V3.2 C01：通道不存在） | **0** |
| 4 | 参数持久化 | 1 | 1 |
| 5 | 独立看门狗 | 1 | 1 |
| 6 | 电流采样 | 0（无硬件） | 0 |
| 7 | 舵机位置反馈 | 0（无硬件） | 0 |
| 8 | BLE | 1 | 1 |
| 9 | PC UART | 1 | 1 |
| 10 | LCD | 1 | 1 |
| 11 | 五向键 | 1 | 1 |
| 12 | IMU（BMI088） | 1 | 1 |
| **13** | **MOTOR_DIAG（0x0F/0x8F）** | 0 | **1** |
| **14** | **BUILD_INFO（0x12/0x92）** | 0 | **1** |

- V1.5.4 RUN 预期 `features=0x007F37`（bit 0,1,2,4,5,8,9,10,11,12,13,14）；V1.5.3 为 `0x001F37`。
  主机必须按 bit13/bit14 门控新查询；旧固件不置位时不得发送 `0x0F`/`0x12`，并自动降级。V1.5.4 是否真正在板上运行该位图属**待确认**（无烧录/实机验证）。
- 数据源枚举（STATUS 偏移 34/35）：0 invalid / 1 measured / 2 command / 3 estimated / 4 simulated / 5 absent /
  6 uncalibrated / 7 stale。**未标定的 ADC 读数报 6**，不会冒充实测值；K1/K2 无通道，上报 `0xFFFF` 哨兵而非猜测值。

## 6. 故障字（32 位，可组合）

| 位 | 名称 | 类别 | 含义（V1.5.4） |
|---:|---|---|---|
| 0 | self-test | 硬 | 自检失败 |
| 1 | interlock | 硬 | 互锁链未闭合（保留判据）；V1.5.4 RUN/BENCH 下 PE2（NC2）断开由 bit5 `estop` 锁存（`interlocks_valid` 随 PE2 失效） |
| 2 | link | 硬 | 断链 10 s，已断电锁存，需 PE3 |
| 3 | timeout | 软 | 非零运动指令在 `motion_timeout_ms`（默认 200 ms）内未刷新；`(0,0)` 清除；空闲已 ARM 不计时 |
| 4 | device | 硬 | 执行器调用失败（含电机输出/使能返回失败） |
| 5 | estop | 硬 | 急停触发；**V1.5.4 RUN/BENCH PE2 断开即锁存 ESTOP**，释放后需 PE3；SIM 不监控 |
| 6 | power | 硬 | 母线采样缺失/无效/超出窗口（fail-closed）；有效过压上限见下 |
| 7 | param | 硬 | 参数块无效 |
| 8 | comm | 硬 | 通信异常 |
| 9 | watchdog | 硬 | 看门狗复位 |
| 10 | overrun | 软 | 控制循环超过 20 ms |
| 11 | stall | 软 | 堵转/高占空保护：按轮反馈堵转（输出 ≥200‰、200 ms 启动/换向宽限、默认 2000 ms 零速/无效反馈；200–700‰ 低占空也监控反馈堵转）或高占空守卫（≥`stall_pwm` 默认 700‰ 的高占空计时/10 s 窗口预算）触发；**不是“满占空比 2 s”单一判据** |
| 12 | encoder | 软 | 编码器反馈失效：闭环使能后无效反馈（停止输出，不再静默退开环），或反馈堵转期间编码器无效 |
| 13 | relay | — | 保留；无回读通道，不产生 |
| 14 | nvm | 硬 | 参数写入失败 |

**硬/软故障语义（V1.5.4）**

- **硬故障**（self-test/interlock/link/device/estop/power/param/comm/watchdog/nvm）：断开动力、清运动权限、锁存；必须按 PE3 清除后再 ARM。
- **软故障**（timeout/overrun/stall/encoder）：清运动权限、回到 STANDBY；远程会话由 `link_watch` 保持动力请求，本地 owner 无
  `link_watch` 时下一安全步会清动力请求；下一次成功 ARM 清除软故障位，**不需要**再按 PE3。STOP 本身不清软故障位
  （故障位保留到下一次 ARM），但允许直接重新 ARM。
- **上电/复位后**：`reenable_required=true`，必须先按 PE3 才能首次 ARM（即使没有故障）。PE3 活动态被拒绝；PE2 仍打开时
  PE3 不能清除 ESTOP/联锁。
- **过压有效门槛**：`min(BOARD_VBAT_OVERVOLT_MV=17500, PARAM_VBAT_MAX_MV 默认 17400)` = **17400 mV**（当前有效值）；
  欠压 `vbat_min_mv` 默认 12000 mV。V3.2 目标是在母线两点标定后把过压收紧到 **16800 mV**；**当前未标定，不声称 16800 已生效**。
- 电压 fail-closed：RUN/BENCH 以及共用控制路径中，本周期采样缺失/无效/越界即 `FAULT_POWER`；ARM 同样要求有效采样。

## 7. 时序与纪律

| 项 | 值 | 超时/拒绝行为 |
|---|---|---|
| MOTION 有效期 | `motion_timeout_ms`（50–1000，默认 200 ms）；**仅非零运动指令期间**；`(0,0)` 清除 | 软故障 `timeout`，PWM 归零，需重新 ARM；ARM 后空闲/零运动不超时 |
| SERVO 有效期 | 300 ms | 保持最后脉宽，`servo_valid=false`，不影响底盘 |
| 断链降级 | 当前 owner 链路连续无有效应用帧达到 `link_timeout_ms`（默认 500 ms；**有效下限 500 ms**，上限 5000 ms） | PWM 归零，K1/K2 保持；重连后 V1.5.4 仍需 PE3 才能重新 ARM |
| 断链丢失 | 10 s（固定） | 硬故障 `link`，K1 断 → 100 ms → K2 断，需 PE3 |
| PC 链路 | 同上两段；按 USART1 有效应用帧 | 与 BLE 相同 |
| PE3 再使能 | 去抖 40 ms；活动态拒绝；否则清除 `reenable_required` | 直到下次上电/复位、硬故障、长断链/链路恢复、急停释放才再次要求 PE3；`reenable_ok` 仅 60 s 诊断位，过期不重新锁 ARM；PE2 打开时不能清除 |
| 心跳/查询 | — | 任何 CRC 有效应用帧都刷新对应链路监督；但 **STATUS/PING/查询不延长 MOTION 死手**（仅 MOTION 刷新） |
| 请求环 | 16 槽；每 5 ms tick 最多 8 条 | 旧 `epoch`/旧 `session`/超时的 MOTION/SERVO 请求 -> `NAK 6`；STOP/失权/故障清空队列并递增 epoch |
| PARAM_SAVE | 仅停机 | 活动态 `NAK 6` 且无输出副作用；停机时先经安全路径清动力请求再保存 |

`session` 每次 ARM 递增；重连、复位、故障恢复后都是新会话，历史指令不会被重放。`epoch` 在 STOP/失权/故障时递增，
清空队列中旧命令；入队时记录 `session`/`epoch`/`rx_ms`，控制任务逐条校验。每 tick 最多 8 条保证 STOP/控制周期不被突发请求拖死。

### 7.1 STOP / DISARM 精确语义（V1.5.4）

- **收到即回**：通信任务收到 `STOP` 或 `DISARM`（任意来源、任意 owner、即使请求环满）立即置 `stop_latch`，并向来源立即回
  `ACK 0`（detail=0）；**不入请求环**。该 ACK 表示“停止请求已被接受/锁存”，**不表示**产生 ACK 的瞬间输出已经为零。
- **下一拍执行**：控制任务在下一个 5 ms tick 优先消费 `stop_latch`：`safety_stop()`（撤权、清运动/舵机指令、清动力请求；
  若当时处于活动态则回到 STANDBY 且 `reenable_required=false`；若处于 FAULT/ESTOP 则保持锁存）、清空请求队列并递增 epoch、
  清斜坡/PID/堵转 latch；最终输出仲裁先断 STBY 再清零。实际断电/归零时刻受控制任务调度影响，**未做真实并发压力测试**。
- **STOP 与 DISARM 在 V1.5.4 固件中等义**：二者都调用 `safety_stop()`，都会撤权并清动力请求；DISARM 不是“仅释放 owner”。
- **本地中键 STOP**：motor 页且已有 owner（PC/BLE/本地）时置同一 `stop_latch`，带外生效；无 owner 时中键改为发起本地 ARM。
  本地按键动作（ARM/MOTION/SERVO/STOP）不产生 BLE/PC 应答，不会把本地序号/ACK/NAK 泄漏到 BLE 流。
- 普通操作员 STOP 后可直接重新 ARM（无需 PE3）；上电/复位、硬故障、急停释放、长断链/链路恢复后不行（见 §11.3）。
- 关闭 PC 窗口/断开串口时 PC 先发 STOP；固件另有链路监督兜底（500 ms 降级 / 10 s 丢失）。

## 8. 复位原因（HEALTH 偏移 17）

| 位 | 含义 |
|---:|---|
| 0 | 上电复位 |
| 1 | 复位引脚 |
| 2 | IWDG |
| 3 | WWDG |
| 4 | 软件复位 |
| 5 | 欠压复位 |
| 6 | 固件异常（HardFault 等） |
| 7 | 低功耗复位 |

## 9. ACK / NAK 原因码

应答载荷：`u8 code + u32 detail`（5 字节）。`MSG_ACK=0x90`、`MSG_NAK=0x91`。

| code | 名称 | 含义 / V1.5.4 典型触发 |
|---:|---|---|
| 0 | OK | 成功，detail 随命令而异（ARM=session、PING=now_ms、SERVO=µs、PARAM_SET/SAVE=revision） |
| 1 | DENIED | 权限不足：PC 写非运行时类参数；BLE 无维护权限写安全/标定类；非控制端发控制命令；ARM 的链路/条件不满足且非 reenable 情形 |
| 2 | RANGE | 参数越界/耦合非法/参数类别不允许在当前状态修改（`params_set` 拒绝） |
| 3 | UNKNOWN | 未知命令/未知参数；旧固件对 `0x0F`/`0x12` 回此码 |
| 4 | LENGTH | 载荷长度错误（MOTION 非 4 B、SERVO 非 2 B、PARAM_SET 非 5 B、MOTOR_DIAG/BUILD_INFO 非 0 B 等） |
| 5 | NOT_ARMED | 没有有效 ARM 会话，或控制权不在该来源（如另一 owner 占用） |
| 6 | STATE | 当前状态不允许：旧 session/epoch/超时请求；MOTION 序号/范围/状态被拒；SERVO 非 armed/越界；PARAM_SAVE 活动态或写失败；ARM 在非 STANDBY 状态 |
| 7 | REENABLE | 需要 PE3 再使能：处于 FAULT/ESTOP、`reenable_required=true`（上电/复位、硬故障、长断链/链路恢复、急停释放）或 PE2 仍打开 |

说明：
- V1.5.4 的 ARM 失败优先按“是否 reenable 情形”归类：`FAULT`/`ESTOP`/`reenable_required`/PE2 打开 → `NAK 7`；
  非 STANDBY（如另一 owner 正在控制）→ `NAK 6`；其余条件（例如链路未刷新）→ `NAK 1`。
- 旧固件（V1.5.3 及更早）对未知命令/未知应答的处理：旧主机若收到不认识的 `0x8F`/`0x92` 应忽略并记录；新主机不得向不置位
  bit13/bit14 的旧固件发送 `0x0F`/`0x12`。
- 远端 MOTION 在超时/会话失效后返回 `NAK 5` 或 `NAK 6`，客户端应如实显示并重新 ARM；不要过滤历史 NAK。

## 9.1 IMU 应答（0x8E，16 字节）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u8 | flags：bit0 = BMI088 自检通过 |
| 1 | u8 | 保留 |
| 2 | i16 | 温度，0.01 ℃（芯片 0.125 ℃/LSB 换算后） |
| 4–9 | i16×3 | 加速度原始计数，±6 g 量程（0.00183 g/count） |
| 10–15 | i16×3 | 角速度原始计数，±1000 dps 量程（0.0305 dps/count） |

只发原始计数：固件不做姿态解算，也不发“角度”。客户端可自行换算，但不通过则必须显示“未安装”。V1.5.4 未改该布局。

## 10. PARAM 应答（0x83，21 字节）

`u8 id, i32 当前值, i32 下限, i32 上限, u32 参数修订号, u32 类别(0 运行/1 安全/2 标定)`。
参数表清单、范围、默认值、生效时机与“当前没有可达维护界面”的说明见
[`DEBUG_GUIDE.md`](DEBUG_GUIDE.md) §3。V1.5.4 未新增/删除参数（22 项，记录版本 2）。

- `PARAM_SET` 仅运行时类可在运动态写入；安全/标定类要求停机且具备本地维护权限。V1.5.4 固件没有 LCD 参数菜单，
  `maintenance` 标志从未置位 → 安全/标定类参数**实际不可写**；发布版 PC/Android GUI 也没有参数编辑界面。
  因此当前实际生效的是固件默认值或既有 Flash 记录；修改参数需后续维护界面/测试客户端（V1.5.4.1 待办）。
- 生效时机（V1.5.4）：运行时类 `telemetry_ms`/`motor_ramp`/`servo_slew_us` 实时生效；`vbat_min/max`、`motion_timeout_ms`、
  `link_timeout_ms` 在控制/安全步中实时读取；限幅/换向/堵转/闭环/PID/母线标定等在停机时应用（或下次启动）；
  舵机中位/限位（4–6）当前**不参与** `ServoCal` 构造，仅存储/校验，不改变输出（待 V1.5.4.1 接入）。
- `PARAM_SAVE` 仅停机时接受；停机时先经安全路径清动力请求，再校验并追加写入 Flash（不预切动力、运行时不擦除）；
  满扇区压缩在下次启动、IWDG 启动前进行。`param_store_load()` 现在会把最新有效记录真正写回运行参数。
- 参数范围变化：`reversal_ticks` 1–200（禁止用 0 关闭换向保持）；`stall_ms` 200–2000（不得延长到 2 s 以上）。

## 11. BLE 通道（ATK-BLE02 / ATK-MW579）

| 角色 | UUID |
|---|---|
| 服务 | `9ECADC24-0EE5-A9E0-93F3-A3B50100406E` |
| TX（模块 → App 通知） | `9ECADC24-0EE5-A9E0-93F3-A3B50300406E` |
| RX（App → 模块写入） | `9ECADC24-0EE5-A9E0-93F3-A3B50200406E` |
| CCCD | `00002902-0000-1000-8000-00805f9b34fb` |

- 串口 115200 8N1，模块默认从机模式（S），20 字节分包。
- 配对码 `000000`；链路匹配默认关闭；数据加密默认关闭。
- **判联用“当前 owner 链路最近有效应用帧”**（`link_timeout_ms`，默认/有效下限 500 ms）；不是只看 LINK 引脚。
  LINK（PD14，低=已连接）与 STA（PD15，极性未逐字确认）仅作 HEALTH 诊断上报（`ble_pins`）。
- 配置模式会阻断连接：串口发 `+++a` 进入 AT，`AT+ENTM` 返回透传。
- App 侧节奏（V1.5.3M1a 起保留）：200 ms STATUS 轮询 + ARM 后 100 ms 心跳；V1.5.4 新增 1 Hz 只读 `MOTOR_DIAG`（按 bit13 门控），
  不改变既有心跳/轮询节奏与 owner 逻辑。

### 11.1 有线遥控（PC，USART1）

- PC 与 BLE 拥有相同的遥控命令集，且**同为 remote owner**（见 §2）；同一时刻只有一个 owner。
- 换端前先发 STOP/DISARM；否则另一端的 ARM 可能返回 `NAK 5/6`。PC 会话按 PC 链路监督，不受 BLE 链路状态影响。
- PC 上位机 ARM 后每 100 ms 发送 `MOTION(0,0)` 保持会话；按住方向键时发方向，松开后继续发 `(0,0)`；STOP/DISARM 或关闭窗口时
  立即停止并在断开前发 STOP。链路监督仍由固件 500 ms/10 s 两段兜底（`link_timeout_ms` 最低 500 ms）。
- V1.5.4 的 PC 新行为：指标区显示左右轮指令（STATUS 4/6）；按 `VERSION.features` bit13/bit14 查询 `MOTOR_DIAG`（连接后自动一次 +
  手动“查询电机诊断”按钮）与 `BUILD_INFO`（页脚/日志显示完整版本）；旧固件不发送新查询并降级。
- **PE2/PE3 提示（已与固件对齐）**：PC V1.5.4 的 `_fw_relaxed()` 仅对固件 1.5.2/1.5.3 生效；V1.5.4 显示“急停触发（联锁）”，
  STANDBY 提示为“普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3”。Android V1.5.4 同样只在 1.5.2/1.5.3
  使用放宽策略，V1.5.4 显示“急停 触发（联锁）”。该提示已由 PC 新增回归测试覆盖（`test_gui_rx.py`，共 72 项）。

### 11.2 V1.5.3 控制策略（历史，已被 V1.5.4 取代）

以下仅用于回滚/对照，**不是 V1.5.4 现行规则**：

- PE2 急停输入：仅采样显示（STATUS flags2.0、LCD、上位机），不锁存 `FAULT_ESTOP`、不阻止 ARM；硬件 NC1（若保留接线）仍物理切线圈。
- PE3 再使能：不再是 ARM 前提；仅可清硬故障锁存。
- 待机 ARM：200 ms 死手只在非零运动期间运行，`(0,0)` 清除；仅点击 ARM 或空闲不发生 timeout（V1.5.4 保留此行为）。
- ARM 失败：只有 FAULT/ESTOP 且需 PE3 时返回 `NAK 7`；链路/电压/权限不误报 `reenable`。
- 帧结构、STATUS/VERSION 布局与引脚不变。V1.5.3M1/M1a 只改 PC/Android 上层，不改固件。

### 11.3 V1.5.4 控制与保护变化（现行）

1. **PE2（NC2）恢复联锁**：RUN/BENCH 下断开即 `FAULT_ESTOP`，撤权、清运动/舵机、清动力请求；释放后必须 PE3；PE3 在 PE2 未闭合时无效。
2. **PE3 再使能**：上电/复位、硬故障锁存、长断链（10 s）、链路降级后恢复、急停释放后必须 PE3；普通 STOP 与软故障
   （timeout/overrun/stall/encoder）后可直接再次 ARM。活动态 PE3 拒绝。PE3 清除 `reenable_required` 后，直到下一次上述事件
   才会再次要求 PE3；`reenable_ok`（flags2.1）只是 60 s 诊断窗口，60 s 后不再显示“已确认”，但不会因此重新锁定 ARM。
3. **电压 fail-closed**：本周期采样；缺失/无效/越界即 `FAULT_POWER`；ARM 也要求有效且在窗口内；`BENCH` 与 `RUN` 同策略；
   SIM 使用模拟设备且禁止真实输出。
4. **PC/BLE 双远程 owner**：保留 PC 有线遥控成功路径，不按 V3.2 §6.2 取消；`PARAM_ARM_REQUIRE_LOCAL` 为遗留项，不构成远程 ARM 旁路；
   PC 会话只看 PC 链路，BLE 会话只看 BLE 链路；STOP 任意来源、本地中键带外生效。
5. **STOP/DISARM**：收到即 ACK、控制任务下一拍执行；STOP 与 DISARM 同义；停止时先断 STBY 再清零；正常 STOP 不需 PE3。
6. **请求纪律与输出顺序**：入队抓 session/epoch/rx_ms；STOP/失权/故障清队列并递增 epoch；旧请求 NAK；每 tick 最多 8 条；
   斜坡/闭环仅在 armed + power ready + bus ok + 非急停时推进；故障/失权同周期禁止新斜坡；正常先写命令再使能 STBY，
   STOP/故障先断 STBY 再清零 CCR/方向，最终输出按最新安全状态仲裁。
7. **堵转/高占空**：按轮反馈堵转（输出 ≥200‰、200 ms 启动/换向宽限、默认 2000 ms 零速/无效反馈；RPM 有效零速也可触发；
   无效反馈触发 `FAULT_ENCODER`）＋高占空守卫（≥`stall_pwm` 默认 700‰；连续 `stall_ms` 默认 2000 ms；10 s 窗口内单轮/双轮合计
   5000 ms；阈值不高于电机限幅）。ARM 释放 latch 但保留滚动预算，重新 ARM 不能绕过预算。
8. **闭环**：默认关闭；使能后反馈无效停止输出并 `FAULT_ENCODER`（不再静默回开环）；只有显式 `speed_loop=0` 才开环直通。
9. **编码器**：自由运行 16 位差值（首拍 seed，回绕由有符号差值处理）；TIM3/TIM4 `CKD=DIV4` + 输入滤波 15（**计算值**约 4.27 µs，
   待台架/示波器确认；冻结版为 DIV1 + 滤波 4 ≈50 ns）；raw delta/total 进 `MOTOR_DIAG`；4680 counts/rev 与方向未标定。
10. **参数/NVM**：运行时/停机参数重配；`motion_timeout_ms` 接入；遥测健康窗口随 `telemetry_ms`；`PARAM_SAVE` 仅停机、
    不再预切动力；`param_store_load` 回写 best、脏槽追加、满扇区启动压缩。
11. **300 ms 舵机超时**保持冻结成功语义；PE9/TIM1/限位/速率/中心未改；无新硬件实测。
12. **不做/未验**：电机带载、编码器标定、闭环调参、温升/电流、30 min、K1/K2 触点反馈（无通道）、APP 控制链 fake-BSP 集成测试；
    硬件引脚阻断（PB4/PB5/PC13–15 等）未关闭，详见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) §5。

## 12. 协议测试向量

`pc_host/vectors.txt` 为共享字节级向量（`pc_host/test_vectors.py` 校验；Android `ProtocolVectorTest` 读取同一文件）：
**7 条**——前 5 条（STATUS/MOTION/SERVO/PARAM_SAVE/ACK）与 V1.5.3 字节一致，V1.5.4 追加 `0x0F`（`0f 1234 -`）与 `0x12`（`12 5678 -`）
两条空载荷只读请求。PC 解码器、Android 解码器与固件编码互相对照；C 侧 `chen_bot_v_1_0/Tests/test_core.c` 覆盖编解码、拒绝路径与
`MOTOR_DIAG`/`BUILD_INFO` 布局（主机 BENCH+RUN 通过）。三端实现必须同时对同一向量通过；后续追加向量时测试按任意行数读取。

## 13. 单位与接收澄清（V1.5.3M1 历史说明 + V1.5.4 修正）

- **舵机指令角度（重要勘误）**：STATUS 偏移 14 是 i16，单位 **0.01°（centidegree）**，表示固件接受的**目标/指令角度**。
  PC 变量名 `servo_decideg` 是历史误名；`servo_mdeg = wire × 10`（毫度），GUI 以度显示：
  `2340 → 23400 mdeg → +23.4°`、`-1710 → -17100 mdeg → -17.1°`、`0 → 0.0°`；缺失显示 `--`。
  `servo_mdeg` 与 `monitor.py --csv` 原列保持毫度兼容，不改名/不覆盖。
- **舵机输出脉宽**：STATUS 偏移 12 是斜坡/保持后的软件输出 µs；与目标角度短时不同属正常控制过程，不是独立机械位置反馈。
- **主动遥测（V1.5.3M1 起）**：`telemetry_task` 广播 STATUS 的序列号为 0，周期 `telemetry_ms`（20–1000，默认 50）；
  查询应答回显查询序号。PC 在主动流正常时不发 STATUS 查询；无主动流 200 ms 后回退查询，主动流静默 1.5 s 切回退，恢复后停止查询；
  命令/查询共享序号源并跳过 0，避免把查询应答与命令 ACK/NAK 混淆。Android 采用 200 ms 轮询 + 100 ms 心跳。
- **目标滑块与遥测的区别**：滑块是本地目标、松开发送 SERVO；遥测来自最近 STATUS。两者不同不表示协议丢帧。
  目标脉宽/指令角度/输出脉宽已分列显示；历史 NAK 原样显示，不过滤。
- 上述说明不改变帧格式、字段、协议版本 `0x10` 与控制/保护；V1.5.4 仅新增 §14 的只读命令与 §11.3 的行为变化。

## 14. V1.5.4 新增只读命令布局

两条命令均为**空请求载荷**（非 0 长度返回 `NAK 4`），由通信任务内联应答；不占请求环、不改控制权/ARM/MOTION 状态。
旧固件对它们回 `NAK 3 (unknown)`；新主机必须按 `VERSION.features` bit13/bit14 门控。客户端解码器对长度/layout 严格校验，
对保留/未知枚举按可读值降级，不应崩溃。

### 14.1 MOTOR_DIAG（0x0F → 0x8F，64 字节，layout 1）

所有多字节字段小端。偏移 42/44 的 setpoint RPM 是**有符号 i16**（合同勘误；倒车目标为负）；偏移 28/32/50/54 是 i32。
`CCR` 是写入 TIM5 的比较值（0..1000），不是示波器实测占空比；K1/K2、方向、STBY 均为**命令意图**，不是触点/位置反馈。

| 偏移 | 类型 | 字段 | 含义 |
|---:|---|---|---|
| 0 | u8 | layout | 1 |
| 1 | u8 | flags | bit0 motion_permitted；bit1 motor_enabled（STBY 命令）；bit2 k1_cmd；bit3 k2_cmd；bit4 speed_loop_enabled；bit5 speed_loop_engaged；bit6 left_rpm_valid；bit7 right_rpm_valid |
| 2 | u8 | owner | 0 none / 1 local / 2 ble / 3 pc |
| 3 | u8 | last_deny | 最近一次拒绝码；`0xFF`=无；否则为 ACK/NAK code（1 拒绝/2 范围/3 未知/4 长度/5 未 ARM/6 状态/7 再使能） |
| 4 | i16 | left_cmd | 左轮指令 ‰ |
| 6 | i16 | right_cmd | 右轮指令 ‰ |
| 8 | i16 | left_out | 左轮斜坡/保护后输出 ‰ |
| 10 | i16 | right_out | 右轮输出 ‰ |
| 12 | u16 | left_pwm_ccr | 左 TIM5 CCR 命令值（0..1000，非实测波形） |
| 14 | u16 | right_pwm_ccr | 右 TIM5 CCR 命令值 |
| 16 | i8 | left_dir | 左轮命令方向（-1/0/+1） |
| 17 | i8 | right_dir | 右轮命令方向 |
| 18 | u8 | flags3 | bit0 guard_tripped；bit1 left_stall；bit2 right_stall；bit3 left_budget；bit4 right_budget；bit5 encoder_ready；bit6 left_encoder_invalid；bit7 right_encoder_invalid |
| 19 | u8 | link_stage | 0 OK / 1 degraded / 2 lost（保留最近阶段，新 ARM 复位 OK） |
| 20 | i16 | left_rpm | 左轮实测 rpm（无效时 0） |
| 22 | i16 | right_rpm | 右轮实测 rpm |
| 24 | i16 | left_enc_delta | 左编码器自上一控制 tick 的原始计数差 |
| 26 | i16 | right_enc_delta | 右编码器原始计数差 |
| 28 | i32 | left_enc_total | 左编码器累计原始计数 |
| 32 | i32 | right_enc_total | 右编码器累计原始计数 |
| 36 | u16 | left_stall_ms | 左轮高占空计时 ms（≥ 阈值累计、低占空递减；不是反馈静默时长） |
| 38 | u16 | right_stall_ms | 右轮高占空计时 ms（同上） |
| 40 | u16 | shared_budget_ms | 当前 10 s 窗口内双轮高占空累计 ms（守卫预算） |
| 42 | i16 | left_setpoint_rpm | 速度环目标 rpm（有符号；开环为 0） |
| 44 | i16 | right_setpoint_rpm | 速度环目标 rpm（有符号；开环为 0） |
| 46 | i16 | left_loop_out | 左 PID 输出 ‰（开环为 0） |
| 48 | i16 | right_loop_out | 右 PID 输出 ‰ |
| 50 | i32 | left_loop_integral | 左 PID 积分项 |
| 54 | i32 | right_loop_integral | 右 PID 积分项 |
| 58 | u16 | loop_max_rpm | 速度环 `max_rpm` 配置 |
| 60 | u16 | reserved | 0 |
| 62 | u8 | guard_mode | 当前固件固定 2 = 按轮反馈堵转 + 共享高占空预算；0 = 保留禁用值 |
| 63 | u8 | reserved | 0 |

读法提示：
- `motion_permitted`/`motor_enabled`/`k1_cmd`/`k2_cmd` 分别对应“输出许可/STBY 命令/继电器命令意图”，不证明触点吸合或轮子转动。
- `left/right_stall` 是**反馈堵转** latch；`left/right_budget` 是高占空（连续/窗口/共享预算）latch；`guard_tripped` 为任一守卫触发。
- `left/right_encoder_invalid` 表示驱动中采到无效反馈；`encoder_ready` 是驱动就绪；每轮 RPM 是否有效看 flags bit6/7。
- `left/right_stall_ms` 是高占空计时（≥阈值累计、低占空递减），反馈堵转的“零速持续时间”未单独上报；判读时结合 flags3/stall 位与 `shared_budget_ms`。
- 编码器 raw 计数与方向仅作诊断/标定原始量；在标定前不得把 RPM 当作准确车速或每圈计数真值。

### 14.2 BUILD_INFO（0x12 → 0x92，16 字节，layout 1）

| 偏移 | 类型 | 字段 | 含义 |
|---:|---|---|---|
| 0 | u8 | layout | 1 |
| 1 | u8 | length | 版本串长度（0..12） |
| 2..13 | u8[12] | version | ASCII 完整版本串，NUL 填充（如 `1.5.4`，未来 `1.5.4.1`；最大 12 字符） |
| 14 | u16 | reserved | 0 |

- V1.5.4 预期：`length=5`、`version="1.5.4"`（主机 BENCH+RUN 测试已验证）。
- 主机应以 `BUILD_INFO` 的完整串作为固件精确构建版本（日志/页脚/版本区），`VERSION` 的 3 字节仍用于旧主机兼容。
- 旧固件不支持时回 `NAK 3`；新主机应停止查询并显示“固件未提供”，不影响其余功能。

## 15. 兼容矩阵

| 固件 \ 主机 | PC V1.5.4 | Android 1.5.4（code 13） | 旧 PC V1.5.3M1 / Android 1.5.3M1a |
|---|---|---|---|
| **V1.5.4** | 完整：48 B STATUS、12 B VERSION、MOTOR_DIAG/BUILD_INFO、PE2/PE3/电压/堵转语义 | 完整：同上 + 1 Hz MOTOR_DIAG、BUILD_INFO、新遥测行 | 协议监测/控制兼容（帧/命令/布局未变）；旧主机不查询新命令；**PE2/PE3 等安全语义按固件执行**，旧界面“仅显示/无需 PE3”提示不成立 |
| **V1.5.3** | 基本监测/控制兼容；VERSION 无 bit13/14 → 不发送新查询并降级（诊断不可用）；PE2/PE3 按 V1.5.3 旧行为 | 同左；旧固件为 V1.5.3 台架放宽策略 | 冻结成功组合（固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a）；协议 0x10 不变 |
| **≤V1.5.2 / 36 B layout 1** | 解码器兼容 36 B STATUS；旧状态字段缺失按不存在处理；新查询不发送；控制语义按旧固件 | 兼容 36 B（layout2 字段为 0/不存在） | 旧主机按旧行为；不要假定有新保护 |

兼容纪律：
- **新主机**必须按 `VERSION.features` bit13/bit14 门控；收到 `NAK 3` 或异常长度时停止该查询并降级，不崩溃、不影响 ARM/操控。
- **旧主机**不发送 `0x0F`/`0x12` 即可；若收到未知 `0x8F`/`0x92` 应忽略并记录，不得当作 ACK/NAK 或破坏已解析状态。
- **旧固件**对 `0x0F`/`0x12` 回 `NAK 3`；对 36 B/48 B STATUS 与 12 B VERSION 保持不变。
- V1.5.4 合并 `main` 前仍需负责人确认：硬件阻断、PE2/PE3 现场、舵机回归、PC/Android 真机与台架门禁。

## 16. 本轮验证与未验边界

- **已验证（软件/构建）**：主机 BENCH + RUN 测试与 SIM 契约通过；Keil RUN 重建 0 Error / 0 Warning
  （Code=68220 RO=10928 RW=180 ZI=25540，HEX 已生成）；PC 72 项单元测试通过（原 40 + 新增 32，含 V1.5.4 PE3 提示回归）；
  Android 7 条共享向量 + `ProtocolV154Test` + `BleSessionPolicyTest` 通过，APK `chen_bot_v1.5.4.apk`
  （37,267 B，SHA-256 `5E7C7591…F4F7DC`）已构建；
  `MOTOR_DIAG`/`BUILD_INFO` 布局与 36 B/48 B、12 B 兼容由三端测试覆盖。详见 [`TEST_REPORT.md`](TEST_REPORT.md) §10 与
  [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) §6。
- **计算/设计值**：TIM3/TIM4 滤波 ≈4.27 µs；4680 counts/rev；过压有效值 17400 mV；`features=0x007F37`。
- **待确认（未做）**：实物上电/烧录、电机带载、堵转/电流/温升、编码器计数/方向/滤波/回绕、闭环调参、30 min 连续运行、
  PC/Android 真机 BLE 与界面、PE2/PE3 现场、PB4/PB5/PC13–15 硬件阻断。**不得把本轮结论外推为电机专项通过或整车验收。**
- 官方中期提交：截止 **2026-12-20 23:59**；需视频、技术文档、代码与仓库地址；AI 不自行评分、不伪造现场证据。
