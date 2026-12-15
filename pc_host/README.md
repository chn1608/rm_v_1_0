# PC 上位机 V1.5.4.2（回归整改；SYS_DIAG/MOTOR_DIAG/BUILD_INFO 只读）

Python 3 + pyserial；图形界面与命令行两种用法。链路为 USART1（PA9/PA10，115200 8N1）。
**配合固件 V1.5.4.2 使用**；对 V1.5.3/V1.5.4 固件按 `VERSION` 功能位自动降级（新查询不发送）。Android 端见
[`../docs/ANDROID.md`](../docs/ANDROID.md)（V1.5.4.2 APK，code 15）。协议版本仍 `0x10`，STATUS 48 B/36 B、VERSION 12 B 不变。

> 窗口标题/页脚：`V1.5.4.2`。连接后顶部固件行来自板载 `VERSION`（1.5.4）；`BUILD_INFO` 完整版本显示在页脚/日志；feature bit15 时 SYS_DIAG 显示 raw/年龄/错误计数/NVM/首因。
> 冻结基线 tag `servo-release-20261215` → `0949ca7`（PC V1.5.3M1 + 固件 1.5.3 + Android 1.5.3M1a）保持可恢复；
> V1.5.4.2 未合并 `main`，旧 PC/APK/HEX/图不覆盖。V1.5.4.2 未做 PC 真机/现场验证，不得把主机测试当硬件结论。

## 快速开始

```powershell
pip install pyserial
python gui.py            # 图形界面，标题应为 “chen_bot V1.5.4.2 上位机”
python gui.py --demo     # 无硬件，本地造数
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
# 只读排障：先关闭 GUI，再查 VERSION/STATUS/FAULTS/关键参数（不写、不 ARM）
python read_params.py --port COM10 --params key
```

1. 先关闭所有旧 GUI，再启动 V1.5.4；连接后确认顶部 `固件 1.5.4 · RUN`。
2. **PE2/PE3**：V1.5.4.2 为实时联锁：PE2 分断立即 ESTOP，释放自动回 STANDBY（不自动 ARM、无需 PE3）；电压故障/恢复同样无需 PE3；
   PE3 仅用于 IWDG/boot、10 s 断链、设备/自检等硬故障，且不自动 ARM。普通 STOP/软故障后可直接 ARM。
   旧固件 1.5.2/1.5.3 显示旧的“仅显示/无需 PE3”提示；V1.5.4 仍按历史硬故障/上电 PE3 提示。
3. 新诊断：`features` bit13（`0x2000`）时自动查询一次 `MOTOR_DIAG`，可点“查询电机诊断”刷新；bit14（`0x4000`）时查询 `BUILD_INFO`；
   bit15（`0x8000`）时查询只读 SYS_DIAG（ADC raw/年龄/错误计数/NVM/首因/电源状态）。
   旧固件自动禁用/降级。判读说明见 [`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)。
4. 舵机滑块是“目标脉宽（松开发送）”；“舵机指令角度 (°)”与“舵机输出脉宽 (µs，软件计算)”是两个字段，短时不同可能来自
   本地未发送目标、斜坡或保持。**线上角度单位是 0.01°（百分度）**，PC 变量名 `servo_decideg` 为历史误名；`servo_mdeg = 线上值 × 10`。
5. 左/右轮指令（STATUS 4/6）与左/右轮输出（8/10）分列显示；电机诊断摘要给出 CCR/方向/STBY/堵转/预算/编码器/RPM 有效/闭环等只读信息。
6. STOP/DISARM 收到即回 ACK、控制任务下一拍执行；V1.5.4 固件中二者同义；关闭窗口/断开前发 STOP，本地中键 STOP 亦可打断。

## 文件

| 文件 | 说明 |
|---|---|
| `gui.py` | tkinter 图形界面 V1.5.4：主动遥测接收、最新快照/事件队列、30 ms 数值/100 ms 曲线、度显示、左/右指令、电机诊断按钮/摘要、完整版本页脚；PE2 联锁/PE3 提示；有线遥控；单实例 |
| `monitor.py` | 命令行采集：JSON、`--csv`、`--record`、`--replay`（**未改**；`servo_mdeg` 仍为毫度；不解析新诊断） |
| `protocol.py` | 帧编解码；48/36 B STATUS、12 B VERSION、HEALTH/ACK；**V1.5.4 新增** `0x0F/0x12` 常量、`decode_motor_diag`（64 B）、`decode_build_info`（16 B）、`capabilities()` 与 feature 名 |
| `serial_link.py` | pyserial 薄封装与串口枚举（**未改**） |
| `read_params.py` | 只读排障工具：`VERSION/STATUS/FAULTS/PARAM_GET`；不发送 ARM/MOTION/SERVO/PARAM_SET/PARAM_SAVE。用于核对 `vbus_gain_milli`/`vbus_offset_mv`/`params_revision` 与电压异常；尚未做真机测试 |
| `test_protocol.py` | 协议/向量/解码 33 项（含 0x0F/0x12、signed i16 setpoint、features 门控、BUILD_INFO/旧 36 B 兼容） |
| `test_vectors.py` | 7 条共享向量校验（旧 5 条字节不变 + 追加 2 条） |
| `test_gui_rx.py` | 显示/UI 22 项（角度、左右指令、诊断/构建版本、feature 门控、PE3/联锁提示回归、ARM/keepalive/STOP、断线/关闭） |
| `test_m1_receive.py` | 接收/调度 15 项（同批帧、分片、主动流优先/回退、新帧解码/坏帧、事件、序号、队列、旧 36 B） |
| `bench_latency.py` | 模拟延迟基准（虚拟 MCU；V1.5.3M1 历史结果，V1.5.4 未重跑） |
| `vectors.txt` | 三端共享字节级测试向量（7 条；Android `ProtocolVectorTest` 读取同一文件） |
| `启动上位机.cmd` | Windows 双击启动 |

## V1.5.4 说明

- 同批次 STATUS + ACK/NAK/VERSION/HEALTH/`MOTOR_DIAG`/`BUILD_INFO` 全部解析；分片跨读重组；最新快照与事件分离。
- 有主动 STATUS 流时不发查询；无主动流 200 ms 后低频回退，静默 1.5 s 切回退，恢复自动停止。
- 命令与查询共享线程安全序号源并跳过 0；查询回复按在途/最近序号识别，避免与命令 ACK 混淆。
- 新查询严格按 `VERSION` bit13/bit14 门控；旧固件（如 1.5.3，`0x001F37`）自动关闭，`NAK`/坏载荷只记日志并降级。
- `_fw_relaxed()` 仅对固件 1.5.2/1.5.3 返回真；V1.5.4 显示“急停触发（联锁）”，STANDBY 不盲目标注 PE3；该策略已加回归测试。
- 100 ms `MOTION(0,0)` keepalive、零运动不 timeout、非零运动 `motion_timeout_ms` 保护、STOP/DISARM、断线清理与关闭 STOP 保持。
- 有效过压 17400 mV（`min(17500, vbat_max 默认 17400)`）；欠压 12000 mV；未标定，16800 是标定后目标。

## 测试与基准

```powershell
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v   # 72 项：原 40 + 新增 32
python bench_latency.py --pc-host . --out m1.json                              # 历史 V1.5.3M1 模拟延迟；V1.5.4 未重跑
```

- **本轮实际结果**：72 tests OK（33 + 2 + 22 + 15）；`vectors.txt` 旧 5 行不变，追加 `0f 1234 -` 与 `12 5678 -`。
- 旧 40 项 = 原 15 项协议/向量 + 25 项 M1 显示/接收，保留；新增 32 项含 V1.5.4 诊断/构建版本/门控/兼容与 PE3 提示回归。
- 延迟历史（V1.5.3M1 的 40 样本，虚拟串口/软件路径）：界面刷新 9.95 → 20.0 Hz；目标角度释放→显示 P95 11.5 s → 68.7 ms；
  UI 接收→显示 102.9 → 35.8 ms；ACK 14/40 → 40/40；后台 STATUS 查询 350 → 0。**不是 V1.5.4 实测，也不是现场延迟**。
  完整数据见 [`../docs/TEST_REPORT.md`](../docs/TEST_REPORT.md) §7/§10。

## 权限（V1.5.4）

PC 是**有线 remote owner**：ARM/DISARM/STOP/MOTION/SERVO/PING，受 PE2 联锁/PE3 再使能/电压/链路约束；PC 与 BLE 同一时刻只有一个 owner，
换端先 STOP/DISARM（V1.5.4 二者同义）。PC 会话按 PC 链路监督；500 ms 降级、10 s 断电锁存；降级恢复后需 PE3。
`PARAM_SET` 仅运行时类可由 PC 写（发布 GUI 无参数编辑界面；协议能力）；安全/标定类被拒（需本地维护权限，V1.5.4 无维护 UI）。
`PARAM_SAVE` 仅停机时接受，不再预切动力。`monitor.py` 与 CSV 单位未改（`servo_mdeg` 毫度）。

## 回滚

关闭 V1.5.4 后：
- **冻结舵机组合**：用 tag `servo-release-20261215`（`0949ca7`）的 `pc_host`（V1.5.3M1，`gui.py` SHA-256
  `388E54B95E372A2D960293D27BE9159DA38ED53385D88E98D0A97104B3340B1A`）；Android 装 `chen_bot_v1.5.3m1a.apk`（code 12）。
- **前序成功基线**：用 tag `v1.5.3-servo-pass-20261214` 或本机备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host`（V1.5.3，`gui.py` SHA-256 `E4059BAA…422D18`）；
  Android 装 `chen_bot_v1.5.3.apk`（code 10）。
- 两种回滚都需把固件重新烧回 `chen_bot_v1.5.3.hex`（V1.5.4 的 PE2/PE3 与旧提示不匹配）；仅回滚 PC 而保留 V1.5.4 固件时
  旧 PC 的放宽提示不可信。冻结 tag/旧产物/旧图不移动、不覆盖。详见 [`../docs/PC_HOST.md`](../docs/PC_HOST.md) §7。

文档：[`../docs/PC_HOST.md`](../docs/PC_HOST.md)　协议：[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)　
测试：[`../docs/TEST_REPORT.md`](../docs/TEST_REPORT.md)　审计：[`../docs/V1.5.4_MOTOR_AUDIT.md`](../docs/V1.5.4_MOTOR_AUDIT.md)
