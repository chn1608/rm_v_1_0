# 通信协议 V1.5.3（三端共用；V1.5.3M1 不改协议）

> **V1.5.4.2 现行补充（2026-12-15）**：帧版本仍 `0x10`，STATUS 48/36 B、VERSION 12 B、MOTOR_DIAG 64 B、BUILD_INFO 16 B 全部不变。
> 新增 **SYS_DIAG 0x13 → 0x93，64 B layout 1**，由 `VERSION` feature bit15 (`0x8000`) 门控；旧主机不得盲发。
> `VERSION` 仍只回 1/5/4；完整串 `1.5.4.2` 由 `BUILD_INFO` 返回。V1.5.4.2 RUN 的 features 目标为 `0xFF37`（V1.5.4 为 `0x7F37`）。
> 安全语义：PE2/电源是实时条件；PE3 只清硬故障；上电/STOP/PE2 释放/电压恢复不要求 PE3；故障域新增电机局部 `FAULT_MOTOR` bit15。
> 完整字段与判读见本文件 §15（若旧 §14 后无此节，以 `pc_host/protocol.py` 的 `SYS_DIAG_LAYOUT` 和 `snapshot_encode_sys_diag()` 为准）。

帧格式自 V1.0 起未变；V1.5.0 扩展过载荷，V1.5.1/V1.5.3 不改帧结构。协议版本（帧内 `0x10`）与产品版本（1.5.3）
独立管理：产品升级不得无意义地改帧结构。V1.5.3 只改变控制策略（急停仅显示、ARM 不再要求 PE3、
200 ms 运动死手仅在非零运动指令期间生效、`(0,0)` 清除、空闲不超时），STATUS/VERSION 的字节布局不变。

**V1.5.3M1 / Android M1a 是 PC + Android 维护版**：协议版本仍为 `0x10`，帧格式、命令字、载荷布局和控制/保护语义全部不变；
固件/HEX、参数表均未修改；原成功 APK 保留，Android M1a 维护 APK 只改上层会话节奏/UI，不要求重新烧录固件，
PC 工具不重装。M1 不改变协议语义。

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
- 序列号用于丢弃重复/回放：`MOTION` 要求严格递增（半区比较，处理回绕）。
- **主动遥测与查询应答**：1.5.3 固件的 `telemetry_task` 周期性广播 `MSG_STATUS_REPLY`，序列号为 **0**；
  对 `MSG_STATUS` 查询的应答回显请求序号。PC（M1）以主动流为主，仅在无主动流时低频查询；命令与查询共享序号源并跳过 0，
  查询回复只在对应序号在途/最近窗口内识别。
- 命令 0x01–0x7F 为请求，应答置 bit7（0x82…）。

## 2. 命令表

| 命令 | 值 | 请求载荷 | 应答 | PC | BLE | 本地 |
|---|---|---|---|---|---|---|
| PING | 0x01 | — | ACK（detail=now_ms） | ✔ | ✔ | ✔ |
| STATUS | 0x02 | — | 0x82，48 B | ✔ | ✔ | — |
| PARAM_GET | 0x03 | u8 id | 0x83，21 B | ✔ | ✔ | ✔ |
| PARAM_SET | 0x04 | u8 id + i32 值 | ACK / NAK | 运行时类 | 维护类 | 维护类 |
| STOP | 0x05 | — | ACK | ✔ | ✔ | ✔ |
| ARM | 0x06 | — | ACK（detail=session） | ✔（V1.5.3 无需 PE3） | ✔（无需 PE3） | ✔（中心键） |
| DISARM | 0x07 | — | ACK | ✔ | ✔ | ✔ |
| MOTION | 0x08 | i16 左 + i16 右（‰） | 0x88，4 B | ✔ | ✔ | ✔（±300‰ 点动） |
| SERVO | 0x09 | u16 µs | ACK（detail=µs） | ✔ | ✔ | ✔（±20 µs 步进） |
| HEALTH | 0x0A | — | 0x8A，20 B | ✔ | ✔ | — |
| VERSION | 0x0B | — | 0x8B，12 B | ✔ | ✔ | — |
| FAULTS | 0x0C | — | 0x8C，12 B | ✔ | ✔ | — |
| PARAM_SAVE | 0x0D | — | ACK（detail=revision） | ✔（停机时） | ✔（停机时） | — |
| IMU | 0x0E | — | 0x8E，16 B（原始计数） | ✔ | ✔ | — |

**权限（V1.5.3）**：PC 与 BLE 同为 remote owner，可 ARM/DISARM/MOTION/SERVO/STOP；
远程 ARM 不再要求物理再使能确认（PE3），也不再要求 PE2 急停闭合；PC 会话受 PC 链路监督。
PC 对 `PARAM_RUNTIME` 之外的参数仍只能读。**STOP/DISARM 任意来源、不排队、立即生效。**

## 3. STATUS 应答（0x82，48 字节，layout 2）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u8 | 载荷布局版本 = 2 |
| 1 | u8 | 状态：0 BOOT / 1 SELF_TEST / 2 STANDBY / 3 LOCAL / 4 REMOTE / 5 FAULT / 6 ESTOP |
| 2 | u8 | 控制权：0 NONE / 1 LOCAL / 2 BLE / 3 PC |
| 3 | u8 | flags（见下） |
| 4 | i16 | 左轮指令 ‰ |
| 6 | i16 | 右轮指令 ‰ |
| 8 | i16 | 左轮输出 ‰（斜坡后） |
| 10 | i16 | 右轮输出 ‰ |
| 12 | u16 | 舵机软件输出脉宽 µs（斜坡后的软件计算值，不是独立位置反馈） |
| 14 | i16 | 舵机指令角度，分度 0.1°（decideg，目标值；PC 内部 `servo_mdeg = 值 × 10`，GUI 以度显示） |
| 16 | u16 | 母线电压 mV（`flags.1`=1 时有效） |
| 18 | u16 | 电流 mA（`flags.2`=1 时有效；本硬件恒为 0） |
| 20 | u32 | 故障字（见 §6） |
| 24 | u32 | 运行秒数 |
| 28 | u16 | 有效帧数（饱和到 65535） |
| 30 | u16 | 错误帧数 |
| 32 | u16 | 最坏控制循环 µs |
| 34 | u8 | 母线数据源（见 §5） |
| 35 | u8 | 电流数据源 |
| 36 | i16 | **左轮实测转速 rpm**（layout 2 新增） |
| 38 | i16 | **右轮实测转速 rpm** |
| 40 | u16 | **K1 后电压 mV**；V3.2 C01 起恒 `0xFFFF`（未装配） |
| 42 | u16 | **K2 后电压 mV**；V3.2 C01 起恒 `0xFFFF`（未装配） |
| 44 | u16 | **满占空比累计 ms**（堵转守卫） |
| 46 | u8 | **flags2**（见下） |
| 47 | u8 | **任务健康位图** |

`flags`（偏移 3）：

| 位 | 含义 |
|---:|---|
| 0 | motion_permitted（已 ARM 且动力就绪） |
| 1 | 母线电压有效 |
| 2 | 电流有效 |
| 3 | 动力（K1/K2）已闭合 |
| 4 | BLE 链路有效（500 ms 内有有效帧） |
| 5 | PC 链路有效 |
| 6 | K1 触点后电压已建立（V1.5.1 起恒 0：无通道） |
| 7 | K2 触点后电压已建立（V1.5.1 起恒 0：无通道） |

`flags2`（偏移 46，layout 2 才有）：

| 位 | 含义 |
|---:|---|
| 0 | 急停输入触发（V1.5.3 仅显示；不再锁存 ESTOP 或阻止 ARM） |
| 1 | 再使能确认有效（V1.5.3 仅诊断；不再是 ARM 条件） |
| 2 | 编码器就绪 |
| 3 | 链路降级（500 ms 无帧，动力保持） |
| 4 | 链路丢失（10 s，已断电锁存） |
| 5 | 本次启动来自看门狗复位 |
| 6 | 速度闭环启用 |
| 7 | 参数存储可用 |

兼容：解码器必须同时接受 36 字节（layout 1，无偏移 36–47）与 48 字节。长度为其他值时丢弃该帧。

## 4. HEALTH 应答（0x8A，20 字节）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u32 | 有效帧总数 |
| 4 | u32 | 错误帧 + CRC 错误 |
| 8 | u32 | 超时（半帧）次数 |
| 12 | u16 | 最坏控制循环 µs |
| 14 | u8 | 状态枚举 |
| 15 | u8 | BLE 模块原始引脚（bit0 LINK，bit1 STA） |
| 16 | u8 | 任务健康位图（bit0 control / 1 comm / 2 hmi / 3 telemetry / 4 diag） |
| 17 | u8 | 复位原因（见 §8） |
| 18 | u16 | 启动计数 |

## 5. 版本与数据源

VERSION 应答（0x8B，12 字节）：`major, minor, patch, profile, protocol, params_revision(u32), features(u24 LE)`。

`profile`：1 SIM / 2 BENCH / 3 RUN。

`features` 位定义（与 `features.h` 的 `CHEN_FEATURE_BITS` 一一对应）：

| 位 | 功能 | V1.5.3 |
|---:|---|---|
| 0 | 动力输出（ACTUATION） | 1 |
| 1 | 编码器测速 | 1 |
| 2 | 急停输入（V1.5.3：仅显示，非联锁） | 1 |
| 3 | 继电器反馈（PA4/PA6） | **0**（V3.2 C01：通道不存在） |
| 4 | 参数持久化 | 1 |
| 5 | 独立看门狗 | 1 |
| 6 | 电流采样 | 0（无硬件） |
| 7 | 舵机位置反馈 | 0（无硬件） |
| 8 | BLE | 1 |
| 9 | PC UART | 1 |
| 10 | LCD | 1 |
| 11 | 五向键 | 1 |
| 12 | IMU（BMI088） | 1 |

数据源枚举（STATUS 偏移 34/35）：0 invalid / 1 measured / 2 command / 3 estimated /
4 simulated / 5 absent / 6 uncalibrated / 7 stale。**未标定的 ADC 读数报 6**，不会冒充实测值。

## 6. 故障字（32 位，可组合）

| 位 | 名称 | 类别 | 含义 |
|---:|---|---|---|
| 0 | self-test | 硬 | 自检失败 |
| 1 | interlock | 硬 | 互锁链未闭合 |
| 2 | link | 硬 | 断链 10 s，已断电锁存 |
| 3 | timeout | 软 | 非零运动指令 200 ms 未刷新（V1.5.3；`(0,0)` 清除） |
| 4 | device | 硬 | 执行器调用失败 |
| 5 | estop | 硬 | 急停触发（V1.5.3 软件不产生；保留位以兼容旧镜像） |
| 6 | power | 硬 | 母线越界（欠压/过压） |
| 7 | param | 硬 | 参数块无效 |
| 8 | comm | 硬 | 通信异常 |
| 9 | watchdog | 硬 | 看门狗复位 |
| 10 | overrun | 软 | 控制循环超过 20 ms |
| 11 | stall | 软 | 满占空比持续 2 s |
| 12 | encoder | 软 | 已驱动但 1 s 无计数 |
| 13 | relay | — | 保留位；V1.5.1 无回读通道，不产生 |
| 14 | nvm | 硬 | 参数写入失败 |

**硬故障**：断电、清权限、需要按 PE3 清除（V1.5.3 仍保留）。**软故障**：清运动权限、保留动力，重新 ARM 即清除。
**V1.5.3 的急停输入不产生硬故障**；它只显示在 STATUS flags2.0 / LCD。

## 7. 时序与纪律

| 项 | 值 | 超时行为 |
|---|---|---|
| MOTION 有效期 | 200 ms，**仅非零运动指令期间**；`(0,0)` 清除计时 | 软故障 `timeout`，PWM 归零，需重新 ARM；ARM 空闲/零运动不超时 |
| SERVO 有效期 | 300 ms | 保持最后脉宽，`servo_valid=false`，不影响底盘 |
| 断链降级 | 500 ms 无有效帧（按当前 owner 的链路） | PWM 归零，K1/K2 **保持**，允许重连 |
| 断链丢失 | 10 s | 硬故障 `link`，K1 断 → 100 ms → K2 断 |
| PC 链路 | 同上两段 | V1.5.1+：PC 会话看 USART1 帧；拔线即按 500 ms/10 s 降级 |
| 再使能窗口 | 60 s | V1.5.3 仅诊断用；不再限制 ARM，过期也不影响已 ARM 的会话 |
| 心跳/STATUS 请求 | — | **不延长**运动有效期 |

`session` 每次 ARM 递增；重连、复位、故障恢复后都是新会话，历史指令不会被重放。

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

应答载荷：`u8 code + u32 detail`（5 字节）。

| code | 名称 | 含义 |
|---:|---|---|
| 0 | OK | 成功，detail 随命令而异 |
| 1 | DENIED | 权限不足 |
| 2 | RANGE | 参数越界或耦合非法 |
| 3 | UNKNOWN | 未知命令/未知参数 |
| 4 | LENGTH | 载荷长度错误 |
| 5 | NOT_ARMED | 尚未 ARM |
| 6 | STATE | 当前状态不允许（如运动中保存参数） |
| 7 | REENABLE | 硬故障锁存：按车上 PE3 清除后再 ARM（V1.5.3 普通 ARM 不再返回） |

## 9.1 IMU 应答（0x8E，16 字节）

| 偏移 | 类型 | 含义 |
|---:|---|---|
| 0 | u8 | flags：bit0 = BMI088 自检通过 |
| 1 | u8 | 保留 |
| 2 | i16 | 温度，0.01 ℃（芯片 0.125 ℃/LSB 换算后） |
| 4–9 | i16×3 | 加速度原始计数，±6 g 量程（0.00183 g/count） |
| 10–15 | i16×3 | 角速度原始计数，±1000 dps 量程（0.0305 dps/count） |

只发原始计数：固件不做姿态解算，也不发"角度"。客户端可自行换算，但不通过则必须显示"未安装"。

## 10. PARAM 应答（0x83，21 字节）

`u8 id, i32 当前值, i32 下限, i32 上限, u32 参数修订号, u32 类别(0 运行/1 安全/2 标定)`。
参数表清单见 [`DEBUG_GUIDE.md`](DEBUG_GUIDE.md#参数表)。

## 11. BLE 通道（ATK-BLE02 / ATK-MW579）

| 角色 | UUID |
|---|---|
| 服务 | `9ECADC24-0EE5-A9E0-93F3-A3B50100406E` |
| TX（模块 → App 通知） | `9ECADC24-0EE5-A9E0-93F3-A3B50300406E` |
| RX（App → 模块写入） | `9ECADC24-0EE5-A9E0-93F3-A3B50200406E` |
| CCCD | `00002902-0000-1000-8000-00805f9b34fb` |

- 串口 115200 8N1，模块默认从机模式（S），20 字节分包。
- 配对码 `000000`；链路匹配默认关闭；数据加密默认关闭。
- 判联只用 **LINK（PD14，低=已连接）**；STA（PD15）极性未逐字确认，仅作诊断上报。
- 配置模式会阻断连接：串口发 `+++a` 进入 AT，`AT+ENTM` 返回透传。

## 11.1 有线遥控（V1.5.1 起；V1.5.3 行为见下）

- PC（USART1）与 BLE（UART7）拥有相同的遥控命令集；同一时刻只有一个 owner。
- 换端前先发 STOP/DISARM；否则另一端的 ARM/MOTION 会返回 `NAK 1/5`。
- V1.5.3 上位机 ARM 后每 100 ms 发送 `MOTION(0,0)` 保持会话；按住方向键时发方向，
  松开后继续发 `(0,0)`；点 STOP/DISARM 或关闭窗口时立即停止并在断开前发 STOP。
- 断开串口或关闭上位机窗口时，上位机先发 STOP；固件另有 500 ms/10 s 链路监督兜底。
- STOP/DISARM 不进请求环：comm 任务置 `stop_latch` 并立即回 ACK，control 在下一个 5 ms 周期优先处理。

## 11.2 V1.5.3 控制策略变化

- PE2 急停输入：仍采样并显示（STATUS flags2.0、LCD、上位机），但不再锁存 `FAULT_ESTOP`、
  不再阻止 ARM；硬件 NC1（若保留接线）仍会物理切断 13 V 线圈。
- PE3 再使能：不再是 ARM 的前提；仍可清除硬故障锁存（链路/电源/互锁等）。
- 待机 ARM：V1.5.3 起 200 ms MOTION 死手只在非零运动指令期间运行；`(0,0)` 清除，仅点击 ARM 或保持空闲不发生 `timeout`。
- ARM 失败原因：只有状态为 FAULT/ESTOP 且需要 PE3 清除时返回 `NAK 7`；链路/电压/权限等
  不再被误报为 `reenable`。
- 以上变化不改变帧结构、STATUS/VERSION 字节布局与现有引脚。

## 12. 协议测试向量

`pc_host/vectors.txt` 为共享字节级向量（`pc_host/test_vectors.py` 校验）；C 侧
`chen_bot_v_1_0/Tests/test_core.c` 覆盖编解码与拒绝路径。三端实现必须同时对同一向量通过。

## 13. V1.5.3M1 单位与接收澄清（不改协议）

- **舵机指令角度**：STATUS 偏移 14 是 i16，单位 0.1°（decideg），表示固件接受的**目标/指令角度**。
  PC 内部 `servo_mdeg = decideg × 10`（毫度），GUI 显示为度：`23400 → +23.4°`、`-17100 → -17.1°`、`0 → 0.0°`；
  缺失显示 `--`。`servo_mdeg` 与 `monitor.py --csv` 原列保持毫度兼容，不改名/不覆盖。
- **舵机输出脉宽**：STATUS 偏移 12 是斜坡/保持后的软件输出 µs；它与目标角度短时不同属正常控制过程，
  不是独立机械位置反馈。LD-220MG 无位置反馈，不能据此宣称实际机械角度精度。
- **主动遥测**：1.5.3 固件 `telemetry_task` 广播 STATUS 的序列号为 0，周期 `telemetry_ms`（20–1000，默认 50）；
  查询应答回显查询序号。M1 PC 在主动流正常时不发 STATUS 查询；无主动流 200 ms 后回退查询；主动流静默 1.5 s 切回退，
  恢复后停止查询。命令/查询共享序号源并跳过 0，避免把查询应答与命令 ACK/NAK 混淆。
- **目标滑块与遥测的区别**：滑块是本地目标、松开发送 SERVO；遥测来自最近 STATUS。两者不同不表示协议丢帧；
  M1 已用“目标脉宽”“指令角度”“输出脉宽”分开显示。历史 NAK/code 5 仍会原样显示，不被过滤。
- 以上仅为 PC 显示/接收与文档澄清；帧格式、字段、协议版本 `0x10`、控制与保护均未改变。

## 14. V1.5.4 / V1.5.4.2 只读诊断

- `0x0F MOTOR_DIAG → 0x8F`（64 B layout 1）、`0x12 BUILD_INFO → 0x92`（16 B layout 1）为 V1.5.4 增加；
  V1.5.4.2 保留，VERSION 功能位 bit13/bit14 门控。
- `0x13 SYS_DIAG → 0x93`（64 B layout 1）为 V1.5.4.2 增加，VERSION 功能位 **bit15 = 0x8000** 门控。
  命令无载荷；应答只读，不改变 ARM/参数/NVM/输出。布局与 `Firmware/Service/snapshot.c:snapshot_encode_sys_diag()` 一致：

| 偏移 | 类型 | 内容 |
|---:|---|---|
| 0 | u8 | layout=1 |
| 1 | u8 | flags：bit0 adc_ready, bit1 refresh_ok, bit2 voltage_valid, bit3 power_ok, bit4 power_wait, bit5 power_stable, bit6 power_bad, bit7 outputs_ready |
| 2 | u8 | flags2：bit0 overvoltage, bit1 undervoltage, bit2 adc_calibrated, bit3 nvm_calibration_ignored, bit4 pwm_ready, bit5 analog_ready, bit6 nvm_ok, bit7 filtered_valid |
| 3 | u8 | battery source（`SOURCES` 枚举） |
| 4 | u8 | safety state（`STATES` 枚举） |
| 5 | u8 | NVM load status：0 blank,1 ok,2 legacy,3 invalid,4 full,5 legacy-full,6 no-flash |
| 6–7 | u8 | consecutive valid / consecutive invalid |
| 8–9 | u16 | raw_bus |
| 10–11 | u16 | raw_key |
| 12–19 | u16×4 | ADC timeout / overrun / start_error / rank_error 计数 |
| 20–27 | i32×2 | applied gain_milli / offset_mv |
| 28–35 | i32×2 | computed (unfiltered) mv / filtered mv（显示/诊断） |
| 36–39 | u32 | battery age ms（无有效样本为 0xFFFFFFFF） |
| 40–43 | u32 | first_fault（bit 定义同 FAULTS；bit15=motor） |
| 44–47 | u32 | current faults |
| 48–49 | u16 | trip_count（有界） |
| 50–53 | u32 | params revision |
| 54–59 | u16×3 | vbat_min / effective_max / param max |
| 60–61 | u16 | current faults low 16 bit |
| 62–63 | u16 | reserved（0） |

**V1.5.4.2 安全/故障位**：`FAULT_MOTOR=0x8000` 是电机局部故障；`FAULT_POWER/ESTOP` 是实时条件；
`FAULT_LINK/WATCHDOG/DEVICE/SELF_TEST/...` 为硬故障。`first_fault` 只记录首次，`trip_count` 饱和。
旧 V1.5.3/V1.5.4 不会回 SYS_DIAG；主机必须按 bit15 门控，不可对旧固件盲发。

## 15. V1.5.4.2 控制策略更正（覆盖 §11.2 的 V1.5.3 历史说明）

- PE2 是实时联锁：分断立即 ESTOP、断电、撤权；释放自动回 STANDBY（不自动 ARM、无需 PE3）。
- PE3 只清硬故障（IWDG/boot、10 s 断链、设备/自检）；普通 STOP、上电、PE2 释放、电压恢复不需要 PE3。
- 电压无效/越界立即撤销输出；20 ms 无效宽限、100 ms 稳定恢复；启动 500 ms 有界等待；恢复不自动 ARM。
- 200 ms 非零 MOTION 死手、300 ms 舵机保持、500 ms/10 s 断链语义保持；10 s 断链仍为 PE3 硬故障。
- 电机 stall/encoder/驱动局部故障只停电机/底盘，不撤健康舵机；STOP/ARM 清局部锁存。
