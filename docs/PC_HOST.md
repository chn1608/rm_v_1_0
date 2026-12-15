# PC 上位机 V1.5.4（电机诊断适配）

位置：`pc_host/`（Python 3 + pyserial，无需其他依赖）
链路：PC ↔ USB-UART 桥（3.3 V TTL，桥的 VCC 不接）↔ MCU USART1（PA9/PA10，115200 8N1）
配合固件：**V1.5.4**（V1.5.3 固件按功能位自动降级，见 §6）；Android 端为 `chen_bot_v1.5.4.apk`（1.5.4/code 13），
详见 [`ANDROID.md`](ANDROID.md)。协议版本仍 `0x10`，STATUS 48 B（兼容 36 B）、VERSION 12 B 不变。

> **冻结记录（2026-12-15）**：舵机控制正式冻结，tag `servo-release-20261215` → 源码 `0949ca7`（冻结文档提交 `6511747`）；
> 冻结组合为固件 1.5.3 + PC 1.5.3M1 + Android 1.5.3M1a（code 12）。V1.5.4 未合并 `main`，不覆盖旧 PC/APK/HEX/图。
> 独立真机日志未提供；冻结只针对舵机功能，不外推为整车/电机验收。V1.5.4 的电机/编码器/台架/真机验证**未执行**。

**身份（V1.5.4）**：窗口标题/页脚 `V1.5.4`；`PC_VERSION="V1.5.4"`、`WINDOW_TITLE="chen_bot V1.5.4 上位机"`。
单实例互斥仍只允许一个 GUI，但会尝试聚焦仍在运行的旧窗口（`V1.5.3M1` / `V1.5.3`）。连接后顶部“固件”行来自板载 `VERSION`
（1.5.4），`BUILD_INFO` 的完整版本（如 `1.5.4`，未来 `1.5.4.1`）显示在页脚与日志。PC 工具不伪造固件版本。

## 1. 启动与操作

```powershell
cd pc_host
python gui.py            # 真实串口；标题应为 “chen_bot V1.5.4 上位机”
python gui.py --demo     # 本地生数，不需要硬件
```

1. **先关闭所有旧 GUI 窗口**，再启动 V1.5.4。若误启动旧版，单实例逻辑会把旧窗口提到前台。
2. 选 COM 口、115200 8N1，连接。顶部应显示 `固件 1.5.4 · RUN · 协议 0x10 · 功能 …`；若为 1.5.3，则新诊断自动禁用/降级。
3. **PE3 流程（V1.5.4 固件）**：上电/复位后首次 ARM 之前先在车上按 PE3；硬故障、急停释放、长断链/链路恢复后也需 PE3；
   普通 STOP 或软故障（timeout/stall/encoder）后可直接重新 ARM。状态为 `故障/急停` 时先排除并确认 PE2 闭合，再按 PE3。
   GUI 在 V1.5.4 下显示“急停触发（联锁）”，STANDBY 提示“普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3”；
   `STATUS.flags2.1`（`reenable_ok`，60 s 诊断位）为真时显示“再使能已确认（60 s 内有效），可以 ARM”；60 s 后提示消失但固件
   不会因此重新要求 PE3（除非又发生上电/复位、硬故障、长断链/链路恢复、急停释放）。**不要用旧版“可直接 ARM（无需 PE3）”提示指导 V1.5.4。**
4. **新诊断**：VERSION 的 bit13（`0x2000`）置位时，连接后自动查询一次 `MOTOR_DIAG`，也可点“查询电机诊断”手动刷新；
   bit14（`0x4000`）置位时查询一次 `BUILD_INFO`。旧固件（如 1.5.3，features `0x001F37`）不发送新查询，诊断区提示“当前固件不支持”，
   按钮禁用；若固件回 `NAK` 也会降级并记录。
5. 舵机滑块显示**目标脉宽**（本地值）；**松开鼠标才发送 SERVO**，拖动中不连续发送；“中位”回 1500 µs。
6. 方向键按住每 100 ms 重发；松开回 `(0,0)`。ARM 后 GUI 每 100 ms 发 `MOTION(0,0)` 保持会话；`(0,0)` 不启动死手，空闲不 timeout。
7. **STOP/DISARM**：点 STOP/DISARM、断线、关闭窗口均发 STOP；固件收到即回 ACK，控制任务下一 5 ms 拍执行停止并撤销动力请求
   （ACK 只表示已接受，不等于瞬时归零）。**V1.5.4 固件中 STOP 与 DISARM 同义**；本地中键 STOP 也生效（带外）。
   PC 侧 STOP 后 0.3 s 内忽略旧 STATUS 重启 keepalive，避免旧帧误恢复会话。
8. 出现 NAK 时日志如实带 `NAK ...` 前缀与命令名；`code 5` 表示当前没有有效 ARM 会话，重新 ARM 后再操作。历史 NAK 不过滤。

| 区域 | 内容 |
|---|---|
| 顶部 | 串口、波特率、连接/断开、链路状态、**固件版本 + 配置 + 协议 + 功能位图**；右上 `数值刷新 30 ms · 曲线 100 ms` |
| 大字区 | 电池电压、系统状态、控制权；状态行含动力/急停（V1.5.4 为“联锁”）、链路降级/丢失、再使能确认 |
| 指标区 | 运行时间、**舵机指令角度 (°)**、**舵机输出脉宽 (µs，软件计算)**、**左/右轮指令**、左右输出、左右转速、K1/K2 后电压（未装配）、满占空计时、最坏循环、帧计数、电流 |
| 电机诊断区 | 只读 `MOTOR_DIAG` 摘要（左右指令/输出/PWM/转速/堵转、共用预算、守卫、闭环、链路）；按钮受 bit13 门控 |
| 遥控区 | ARM / DISARM / STOP / PING、方向键、速度滑条、**目标脉宽滑条**（松开发送）+ 中位 |
| 左下 | 电池电压趋势（最近 120 点，100 ms 重绘） |
| 右下 | 事件日志（状态/控制权变化、故障名、链路、急停、BLE、ACK/NAK、诊断/构建版本、警告；周期警告限频） |
| 页脚 | `链路：USART1 PA9/PA10 · 115200 8N1 · 协议 0x10 [· 固件完整版本 X] · 上位机 V1.5.4 · 有线遥控` |

## 2. 显示与单位

| 项 | 来源（STATUS/诊断字段） | GUI 显示 | 原始/CSV |
|---|---|---|---|
| 舵机指令角度 | 偏移 14，i16，**单位 0.01°（百分度）**，目标值 | `+23.4°` / `-17.1°` / `0.0°` / `--` | `servo_mdeg` = 线上值 ×10，仍为毫度 |
| 舵机输出脉宽 | 偏移 12，u16，µs（斜坡/保持后的软件输出） | `1760 µs`；标注“软件计算” | `servo_us`，µs |
| 左/右轮指令 | 偏移 4/6，i16，‰ | `300‰` / `-300‰` | `left_cmd`/`right_cmd` |
| 左/右轮输出 | 偏移 8/10，i16，‰（斜坡/保护后） | `280‰` / `-280‰` | `left_out`/`right_out` |
| 目标脉宽滑块 | 本地输入，尚未发送 | `目标脉宽 N µs（松开发送）` | 不进 CSV/协议 |
| 固件完整版本 | `BUILD_INFO`（bit14） | 页脚“固件完整版本 1.5.4”+日志 | 不写入 STATUS/CSV |
| 电机诊断 | `MOTOR_DIAG`（bit13） | 摘要行 + 事件详情 | GUI 事件日志；不进 CSV |

- **舵机单位勘误**：旧文档写 wire 单位 0.1°（decideg）是错的；审计确认 wire 为 **0.01°**。`0.1°` 这一步发生在 PC 内部
  `servo_mdeg = wire × 10` 之后；`servo_mdeg` 是毫度。PC 变量名 `servo_decideg` 仅为历史命名，不代表 0.1°。
  示例：线上 `2340` → `23400 mdeg` → `+23.4°`；`-1710` → `-17100 mdeg` → `-17.1°`。CSV/`monitor.py` 仍输出毫度、不改列。
- **目标角度 vs 输出脉宽**：短时不同是正常的（斜坡/保持），不是协议错误；LD-220MG 无位置反馈，回传“角度”是固件指令/软件计算值。
- **滑块值 vs 遥测值**：滑块数字是本地目标，只在释放时发 SERVO；遥测是最近一帧 STATUS。已拆成“目标脉宽”“指令角度”“输出脉宽”三个标签；
  现场仍应保存事件日志确认是否有历史 NAK。
- **指令 vs 输出**：`left/right_cmd` 是 MOTION 下发/限幅前指令；`left/right_out` 是斜坡/保护后的实际输出；二者不同可能是斜坡、换向保持或守卫限幅。
- **“满占空计时”标签**：GUI 指标区沿用旧标签，实际对应 STATUS 偏移 44 的“单轮连续高占空计时”（阈值 `stall_pwm`，默认 700‰），
  不是“满 1000‰ 的累计”；按轮堵转/共享预算请以 `MOTOR_DIAG` 的 stall/budget/shared 字段为准。
- **电机诊断判读**：PWM CCR 是写入 TIM5 的命令值（0..1000），不是示波器实测；K1/K2/STBY/方向是命令意图（无触点/位置反馈）；
  `left/right_stall` 是反馈堵转 latch，`left/right_budget` 是高占空/共享预算；`left/right_stall_ms` 是连续高占空计时；
  RPM 有效位（flags bit6/7）在 ≥20 ms 窗口后为真，零速也有效。字段详见 [`PROTOCOL.md`](PROTOCOL.md) §14.1。
- **健康/故障**：软故障（timeout/overrun/stall/encoder）保留远程会话（PC/BLE）动力请求，下一次 ARM 清除；硬故障/急停需 PE3。
  电压 fail-closed；有效过压 17400 mV（`min(17500, vbat_max 默认 17400)`），欠压默认 12000 mV；**未标定，16800 只是标定后的目标**。
- 未连接时数值显示 `--`；断线/重连会清空快照、事件、旧标签、旧诊断与旧会话状态，不把旧数据当实时值，也不会自动恢复旧会话动作。

## 3. 接收与刷新策略（V1.5.4）

- 后台 `DataWorker` 连续读取，每次读到的字节全部交给唯一 `Decoder`；同批次多个 STATUS 与 ACK/NAK/VERSION/HEALTH/`MOTOR_DIAG`/
  `BUILD_INFO` **全部解析**，不再处理首条 STATUS 后丢弃后续帧。分片/半帧跨读自动重组。
- **主动流优先**：1.5.x 固件以 `telemetry_ms`（默认 50 ms）主动广播 STATUS（序列号 0）。有主动流时不发 STATUS 查询；
  无主动流 200 ms 后用 200 ms 间隔回退查询，主动流静默 1.5 s 切回退，恢复后自动停止查询。
- **新查询门控**：VERSION 事件到达后按 `features` bit13/bit14 设置能力；仅 bit13 置位时自动 `MOTOR_DIAG`（每连接一次，后续手动按钮），
  仅 bit14 时 `BUILD_INFO`（每连接一次）。旧固件不发送；`NAK`/异常长度只记日志并降级，不杀 worker。重连/断开清空能力与标志，
  新会话重新查询。
- **最新快照 + 事件分离**：遥测只保留最新 STATUS 给 UI；故障变化、状态/控制权、急停、链路、BLE、ACK/NAK、`MOTOR_DIAG`、
  `BUILD_INFO`、VERSION/HEALTH 针脚、警告等独立入队，不因快照合并而丢失。事件队列上限 2048；每 30 ms tick 最多处理 256 条/8 ms，
  超限留到下一 tick，防止长队列卡死界面。
- **序号**：命令与查询共享线程安全 `SequenceSource`，跳过 0（0 保留给主动遥测）；查询回复只在对应序号在途/最近 5 s 窗口内
  被识别为查询回复，避免把主动帧误判为查询应答或把查询/控制 ACK 混淆。
- 数值刷新 **30 ms**、曲线 **100 ms**；数值与图表重绘分离。30 ms 是 V1.5.3M1 实测对比后的选择（历史）；V1.5.4 未重新做延迟基准。
- 错误处理：坏 STATUS/诊断帧只记限频警告，不杀后台线程；串口读/写致命异常产生一次 `错误` 事件并断开；不会无限重试或忙等。
- 100 ms `MOTION(0,0)` keepalive、零运动不启动死手、非零运动 `motion_timeout_ms`（默认 200 ms）保护、STOP/DISARM、控制权互斥均保留。

## 4. 测试与延迟

- **测试（实际执行，2026-12-15）**：

```powershell
cd pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v
```

  **72 项通过**：`test_protocol` 33、`test_vectors` 2、`test_gui_rx` 22、`test_m1_receive` 15。
  结构为**原 40 项保留 + 新增 32 项**（原 40 = 原 15 项协议/向量 + 25 项 M1 显示/接收）；新增覆盖 V1.5.4 版本/新命令解码、
  signed i16 setpoint、features 门控、BUILD_INFO 页脚/日志、MOTOR_DIAG 显示、旧 36 B/48 B STATUS、旧固件不发送新查询、NAK 降级、
  重连清理，以及 **V1.5.4 PE2 联锁/PE3 提示回归**（`test_v154_policy_hint_uses_interlock_not_relaxed`：V1.5.4 不再盲目标注 PE3/急停不拦截，
  1.5.3 仍走旧放宽提示）。历史 V1.5.3M1 为 **40 项**。
- **模拟延迟基准（历史，V1.5.3M1）**：`python bench_latency.py --pc-host . --out m1.json`（虚拟 MCU，不开串口/不驱动硬件）。
  旧 40 样本结果：界面刷新 9.95 → 20.0 Hz；目标角度释放→UI 显示 P95 11.5 s → 68.7 ms；UI 接收→显示 P95 102.9 → 35.8 ms；
  ACK 14/40 → 40/40；后台 STATUS 查询 350 → 0；keepalive 最大间隔 114.3 → 115.4 ms（均无 >200 ms）。
  **这是 V1.5.3M1 的虚拟串口/软件路径结果，不是 V1.5.4 实测，也不是现场 USB 桥/机械延迟。** V1.5.4 未重跑该基准。
- **硬件/真机未测**：本机无串口硬件与现场设备；V1.5.4 PC 的 `MOTOR_DIAG`/`BUILD_INFO` 显示、PE3 流程与 17400 电压判读
  需负责人接 V1.5.4 板实测并保存日志。不得把模拟值或主机测试当作现场验收。

## 5. 命令行 `monitor.py`（未改）

```powershell
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
python monitor.py --serial COM7 --record run.bin      # 录制原始字节
python monitor.py --replay run.bin --csv run.csv      # 离线分析
```

每行一个 JSON；`--csv` 导出表格。`servo_mdeg` 等字段仍为原协议单位（毫度），未新增/改名/覆盖列；不解析新的
`MOTOR_DIAG`/`BUILD_INFO`。需要新诊断请使用 GUI 或自行按 PROTOCOL §14 解码原始帧。

## 6. 权限与兼容性

V1.5.4 PC 是**有线 remote owner**（与 BLE 同级），同时保留监测与受限调试：

| 能力 | 允许 |
|---|---|
| STATUS / HEALTH / VERSION / FAULTS / PARAM_GET / `MOTOR_DIAG`(bit13) / `BUILD_INFO`(bit14) | ✔ |
| PARAM_SET（运行时类：telemetry_ms/motor_ramp/servo_slew_us） | ✔（协议层允许；**发布 GUI 无参数编辑界面**） |
| PARAM_SET（安全/标定类） | ✘（需本地维护权限；V1.5.4 无维护 UI，实际不可写） |
| PARAM_SAVE | ✔（仅停机；活动态 `NAK 6` 且无输出副作用；不再预切动力） |
| ARM / DISARM / MOTION / SERVO / STOP / PING | ✔（受 PE2/PE3/电压/链路约束；V1.5.4 不再“无需 PE3”） |

- 固件侧 `may_control()` 接受 BLE、本地与 PC；PC 与 BLE 同为 remote owner（保留 PC 有线成功路径，**与 V3.2 §6.2 单一远程 owner 的差异已登记**）。
  PC 会话按 **PC 链路**监督；同一时刻只有一个 owner，切换前先 STOP/DISARM（V1.5.4 中二者同义）。拔 USB-UART 后 500 ms 降级、
  10 s 断电锁存；降级恢复后需 PE3 才能再 ARM。
- `PARAM_ARM_REQUIRE_LOCAL` 为遗留记录，不构成远程 ARM 的旁路；远程 ARM 是否放行由 `safety_arm()` 的 PE2/PE3/电压/链路条件决定。
- **V1.5.3 固件兼容**：帧/命令/布局不变；VERSION features 无 bit13/14；V1.5.4 PC 不发送新查询并降级，基本监测/控制可用。
  但 V1.5.3 的 PE2/PE3 为台架放宽行为（仅显示/不要求 PE3），不要与 V1.5.4 安全语义混用。
- **旧 PC V1.5.3M1 配 V1.5.4 固件**：协议监测/控制兼容，但旧 PC 仍按 1.5.2+ 放宽策略显示提示，且不认新诊断；其“无需 PE3/急停仅显示”
  提示对 V1.5.4 固件不成立。回滚/混用前先确认固件版本。

## 7. 回滚与恢复

- **回滚到冻结舵机组合（固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a）**：关闭 V1.5.4 → 用冻结 tag
  `servo-release-20261215`（`0949ca7`）的 `pc_host`（标题 `chen_bot V1.5.3M1 上位机`，`gui.py` SHA-256
  `388E54B95E372A2D960293D27BE9159DA38ED53385D88E98D0A97104B3340B1A`）；Android 装 `chen_bot_v1.5.3m1a.apk`（code 12）；
  固件重新烧冻结 HEX `chen_bot_v1.5.3.hex`。
- **回滚到前序成功基线（固件 1.5.3 + PC V1.5.3 + Android 1.5.3）**：PC 用 tag `v1.5.3-servo-pass-20261214` 或本机备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host`（标题 `chen_bot V1.5.3 上位机`，`gui.py` SHA-256
  `E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18`）；Android 装 `chen_bot_v1.5.3.apk`（code 10）。
- **固件回滚**：V1.5.4 新 PE2/PE3 行为与旧主机提示不同，回滚到 1.5.3 须重新烧 `chen_bot_v1.5.3.hex`；仅回滚 PC/Android
  而保留 V1.5.4 固件时，旧工具/旧 APK 的放宽提示对 V1.5.4 不成立（见 §6）。
- 冻结 tag、旧 HEX/APK/图不移动、不覆盖；V1.5.4 未合并 `main`；合并前需完成硬件阻断、PE2/PE3 现场、舵机回归、真机与台架门禁。
  完整恢复步骤见备份 `RESTORE_STEPS.txt` / `BACKUP_MANIFEST.txt`，勿用未备份的 reset/clean/checkout 覆盖工作区。

## 8. 常见问题

| 现象 | 处理 |
|---|---|
| 窗口标题还是 `chen_bot V1.5.3M1 上位机` / 数据不刷新 | 旧进程未关闭；从 `motor/v1.5.4` 工作区运行 V1.5.4 `pc_host\gui.py`。单实例会优先聚焦旧窗口 |
| 标题 V1.5.4，固件行显示 `1.5.3` | 板上仍是 1.5.3：协议基本兼容，但新诊断不可用、PE2/PE3 为旧台架策略；要 V1.5.4 需烧新 HEX |
| 首启 ARM 报 `NAK 7` | 上电/复位后先按 PE3；或 PE2 未闭合/硬故障/断链恢复。按提示排除后 PE3 再 ARM（V1.5.4 正常流程） |
| 急停行显示“急停触发（联锁）” | V1.5.4 正常联锁：PE2 断开即 ESTOP、动力断开；旋出急停 → PE3 → ARM，勿短接绕过 |
| STANDBY 时不确定要不要按 PE3 | 看提示：普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3；若此前发生过这些事件，先按 PE3 再 ARM；实际以固件状态/NAK 为准 |
| 电机诊断按钮灰/“当前固件不支持” | 固件无 bit13（如 1.5.3）或未连接；确认 `VERSION.features` 预期 `0x007F37`；旧固件自动降级 |
| 日志出现 `NAK ... (code 5)` | 当前无有效 ARM 会话（曾被 STOP/断链/硬故障结束）；重新 ARM；GUI 不隐藏 NAK |
| 日志出现 `NAK ... (code 7)` | 需 PE3 再使能（首启/硬故障/急停/长断链/链路恢复）；按 §1 步骤 3 处理 |
| 滑块 1610 µs，遥测 1760 µs | 滑块是本地未发送目标；松开才发送。看“目标脉宽/指令角度/输出脉宽”三个标签 |
| 左/右轮指令与输出差很多 | 正常可能来自斜坡、换向保持（`reversal_ticks`）或守卫限幅；看 `MOTOR_DIAG` 的 stall/budget/guard |
| 电压读数与万用表差几 % / 过压 17400 | 当前未做两点标定，读数 `uncalibrated`；有效过压 `min(17500, vbat_max)` 默认 17400；16800 是标定后目标 |
| 出现 `错误: 'H' format...` | 旧 PC 负角度解码 bug；确认运行 V1.5.4（或 ≥V1.5.3）并重启 |
| 找不到串口 / 收不到状态 | 装 CH340/CP210x 驱动；确认 TX/RX 交叉、共地、115200；`monitor.py --list-ports` |
| ARM 后仍报 timeout | 确认固件 1.5.4 且 `motion_timeout_ms` 未被改小；检查非零运动期间是否连续发 MOTION |
| 主动流缺失/回退警告 | 无主动流 200 ms 后会低频查询并提示；检查遥测任务/串口；主动流恢复自动停止查询 |
| 安卓 BLE 不能 ARM/操控，而 PC 正控制 | 同一时刻只能一个 owner；PC 占用时 BLE 被 NAK 6。安卓可“释放并接管”，或任一端先 STOP/DISARM |
| 回滚旧上位机 | 见 §7；V1.5.4 固件回滚需重烧 1.5.3 HEX；旧 Android APK 保留 |

详细协议/单位见 [`PROTOCOL.md`](PROTOCOL.md)；构建、烧录、PE3/STOP 与参数/标定见 [`DEBUG_GUIDE.md`](DEBUG_GUIDE.md)；
V1.5.4 审计/未验项见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md)。
