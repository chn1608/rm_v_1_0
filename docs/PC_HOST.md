# PC 上位机 V1.5.3M1（维护版）

> **V1.5.4.4 增补（2026-12-16）**：冻结的 `pc_host`（M1）**未改**；新增独立 `pc_motor_debug/`（复用 `pc_host/protocol.py` + `serial_link.py`），用于首轮 PC 有线单轮开环调试。  
> 支持：显式 `arm`、`status`、`diag`、`left/right <duty> <ms>`、`both`、`hold left|right`、`release`、`stop`、`quit`；默认占空 ≤300‰、hold ≤2 s、100 ms 续发、350 ms 状态超时；状态过期/写失败/失焦/EOF/Ctrl+C/退出清意图并 STOP；不自动 ARM/重连/重试。详见 [`../pc_motor_debug/README.md`](../pc_motor_debug/README.md)。  
> 电机控制纪律（R20）：首轮以新 CLI 为 PC 电机控制端；旧 PC M1 保留成功舵机/接收功能，**不作为电机异常工况已验证控制端**；旧 M1 不显示 `MOTOR_DIAG`。40 项冻结 PC 测试本轮通过。

> **V1.5.4.3 增补（2026-12-15）**：PC 代码未改；旧 PC M1 与 V1.5.4.3 固件仍可连接/控制舵机和发送 MOTION；顶部仍显示三段 1.5.4，
> 完整 1.5.4.3 见 LCD/HEX/构建清单。未新增 PC 版本/未重装；40 项冻结 PC 测试本轮通过。无需 BUILD_INFO 字段。

位置：`pc_host/`（Python 3 + pyserial，无需其他依赖）
链路：PC ↔ USB-UART 桥（3.3 V TTL，桥的 VCC 不接）↔ MCU USART1（PA9/PA10，115200 8N1）
配合固件：**V1.5.3（未改）**；PC 工具不重装、固件不重烧。Android 端另有 M1a 维护 APK
`chen_bot_v1.5.3m1a.apk`（1.5.3M1a/12，原 APK 保留），详见 [`ANDROID.md`](ANDROID.md)。

**身份**：窗口标题/页脚为 `V1.5.3M1`；连接后顶部“固件”行只显示板载 `VERSION` 应答，仍为 `1.5.3 · RUN`。
维护版不伪造 M1 固件版本。`protocol.py`、`serial_link.py`、`monitor.py` 和 CSV 字段（含 `servo_mdeg` 毫度）保持兼容，未改协议。

## 1. 启动与操作

```powershell
cd pc_host
python gui.py            # 真实串口；标题应为 “chen_bot V1.5.3M1 上位机”
python gui.py --demo     # 本地生数，不需要硬件
```

1. **先关闭所有旧 V1.5.3 上位机窗口**，再启动 M1。若误启动旧版，单实例逻辑会把旧窗口提到前台。
2. 选 COM10（或实际端口）、115200 8N1，连接。顶部固件行应为 `固件 1.5.3 · RUN`；若显示其他版本/配置，先核对板载镜像。
3. 直接点 ARM（V1.5.3 不要求 PE3/急停闭合）；状态 `远程`、控制权 `PC`、动力接通后才可发 MOTION/SERVO。
4. 舵机滑块显示**目标脉宽**（本地值）；**松开鼠标才发送 SERVO**，拖动过程中不连续发送。中位键回 1500 µs。
5. 方向键按住每 100 ms 重发；松开回 `(0,0)`。ARM 后 GUI 每 100 ms 发 `MOTION(0,0)` 保持会话。
6. STOP/DISARM、断线、关闭窗口均会发 STOP；断链仍按 500 ms/10 s 两段处理。
7. 出现 NAK 时日志如实带 `NAK ...` 前缀与命令名；`code 5` 表示当前没有有效 ARM 会话，重新 ARM 后再操作。

| 区域 | 内容 |
|---|---|
| 顶部 | 串口、波特率、连接/断开、链路状态、**固件版本 + 配置 + 功能位图**；右上显示 `数值刷新 30 ms · 曲线 100 ms` |
| 大字区 | 电池电压、系统状态、控制权 |
| 指标区 | 运行时间、**舵机指令角度 (°)**、**舵机输出脉宽 (µs，软件计算)**、左右输出、左右转速、K1/K2 后电压（无通道显示“未装配”）、满占空计时、最坏循环、帧计数、电流 |
| 遥控区 | ARM / DISARM / STOP / PING、方向键、速度滑条、**目标脉宽滑条**（`目标脉宽 N µs（松开发送）`）+ 中位 |
| 左下 | 电池电压趋势（最近 120 点，100 ms 重绘） |
| 右下 | 事件日志（状态/控制权变化、故障名、链路、急停、BLE、ACK/NAK、警告；周期警告限频） |
| 页脚 | `链路：USART1 PA9/PA10 · 115200 8N1 · 协议 0x10 · 上位机 V1.5.3M1 · 有线遥控` |

## 2. 显示与单位

| 项 | 来源（STATUS 字段） | GUI 显示 | 原始/CSV |
|---|---|---|---|
| 舵机指令角度 | 偏移 14，i16，分度 0.1°（decideg，目标值） | `+23.4°` / `-17.1°` / `0.0°` / `--` | `servo_mdeg` = decideg×10，仍为毫度 |
| 舵机输出脉宽 | 偏移 12，u16，µs（斜坡后的软件输出） | `1760 µs`；明确标注“软件计算” | `servo_us`，µs |
| 目标脉宽滑块 | 本地输入，尚未发送 | `目标脉宽 N µs（松开发送）` | 不进 CSV/协议 |

- **目标角度 vs 输出脉宽**：短时不同是正常的（斜坡/保持），不是协议错误；LD-220MG 无位置反馈，回传的“角度”是固件指令/软件计算值，不是独立机械测量。
- **滑块值 vs 遥测值**：滑块数字是本地目标，只在释放时发 SERVO；遥测是最近一帧 STATUS。截图中的 1610 µs 与 1760 µs 可能只是“尚未发送的本地目标”与“最近已发送/回读值”的差异。
  M1 已明确拆成“目标脉宽”“指令角度”“输出脉宽”三个标签，不再暗示它们是同一时刻值；但现场仍应保存事件日志确认是否有历史 NAK。
- 未连接时数值显示 `--`；断线/重连会清空快照、事件、旧标签和旧会话状态，不会把旧数据当作实时值，也不会自动恢复旧会话动作。

## 3. 接收与刷新策略（V1.5.3M1）

- 后台 `DataWorker` 连续读取，每次读到的字节全部交给唯一 `Decoder`；同批次多个 STATUS 与 ACK/NAK/VERSION/HEALTH
  **全部解析**，不再处理首条 STATUS 后丢弃后续帧。分片/半帧跨读自动重组。
- **主动流优先**：1.5.3 固件以 `telemetry_ms`（默认 50 ms）主动广播 STATUS（序列号 0）。有主动流时不发 STATUS 查询；
  无主动流 200 ms 后用 200 ms 间隔回退查询，主动流静默 1.5 s 切回退，恢复后自动停止查询。
- **最新快照 + 事件分离**：遥测只保留最新 STATUS 给 UI；故障变化、状态/控制权、急停、链路、BLE、ACK/NAK、
  VERSION/HEALTH 针脚、警告等独立入队，不因快照合并而丢失。事件队列上限 2048；每 30 ms tick 最多处理 256 条/8 ms，
  超限留到下一 tick，防止长队列卡死界面。
- **序号**：命令与查询共享线程安全 `SequenceSource`，跳过 0（0 保留给主动遥测）；查询回复只在对应序号在途/最近 5 s 窗口内
  被识别为查询回复，避免把主动帧误判为查询应答或把查询/控制 ACK 混淆。
- 数值刷新 **30 ms**、曲线 **100 ms**；数值与图表重绘分离。M1 采用 30 ms 是实测对比 30/40 ms 后的选择（见 `TEST_REPORT.md` §7.3）。
- 错误处理：坏 STATUS 只记限频警告，不杀后台线程；串口读/写致命异常产生一次 `错误` 事件并断开；不会无限重试或忙等。
- 原 100 ms `MOTION(0,0)` keepalive、零运动不启动死手、非零运动 200 ms 保护、STOP/DISARM、控制权互斥均由固件与 PC 原逻辑保留。

## 4. 延迟与测试

- **测试**（实际执行）：

```powershell
cd pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v
```

  40 项通过：原 15 项协议/向量 + 新增 25 项显示/接收/UI（`test_gui_rx.py` 14 项、`test_m1_receive.py` 11 项）。
  覆盖同批混合帧、分片、主动流不轮询、无主动流回退、主动流中断/恢复、关键事件不丢、坏帧不杀线程、读异常上报、
  队列满不阻塞最新快照、ACK/NAK、滑块释放/回中、ARM/keepalive/方向、STOP/DISARM、关闭 STOP、旧会话清理、有界 tick 等。

- **模拟延迟基准**（不开串口、不驱动硬件；结果见 `TEST_REPORT.md` §7）：

```powershell
python bench_latency.py --pc-host . --out m1.json
# 基线（成功基线标签的 PC 工具）用独立 worktree：
git worktree add ..\rm_v_1_0_servo_base v1.5.3-servo-pass-20261214
python bench_latency.py --pc-host ..\rm_v_1_0_servo_base\pc_host --out base.json
```

  40 样本/版本，虚拟 MCU 主动 STATUS 50 ms、默认 8 µs/5 ms 斜坡、安全目标 1240–1760 µs。
  基线与 M1 同一场景：界面刷新 9.95 → **20.0 Hz**；目标角度释放→UI 显示 P95 11.5 s → **68.7 ms**；
  UI 接收→显示 P95 102.9 → **35.8 ms**；ACK 14/40 → **40/40**；活动帧解码 233/703 → **701/701**；
  后台 STATUS 查询 350 → **0**；keepalive 最大间隔 114.3 → 115.4 ms（均无 >200 ms）。
  **这是虚拟串口/软件路径结果，不是现场 USB 桥、机械或整车延迟。** 现场 M1 A/B 未做。

## 5. 命令行 `monitor.py`（未改）

```powershell
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
python monitor.py --serial COM7 --record run.bin      # 录制原始字节
python monitor.py --replay run.bin --csv run.csv      # 离线分析
```

每行一个 JSON；`--csv` 导出表格。`servo_mdeg` 等字段仍为原协议单位（毫度），未新增/改名/覆盖列。
命令行工具不参与 M1 显示改动；需要度显示请使用 GUI 或自行用 `mdeg/1000` 转换。

## 6. 权限

V1.5.1 起 PC 是**有线遥控**端（与 BLE 同级），同时保留监测与受限调试：

| 能力 | 允许 |
|---|---|
| STATUS / HEALTH / VERSION / FAULTS / PARAM_GET | ✔ |
| PARAM_SET（运行时类，如遥测周期） | ✔（仅停机时） |
| PARAM_SET（安全/标定类） | ✘（需本地维护权限） |
| PARAM_SAVE | ✔（仅停机时，固件会先切断输出） |
| ARM / DISARM / MOTION / SERVO / STOP / PING | ✔（V1.5.3 不要求 PE3；走与 BLE 相同的超时/链路监督） |

固件侧 `may_control()` 接受 BLE、本地与 PC。PC 会话按 **PC 链路**监督；同一时刻只有一个 owner，切换前先 STOP/DISARM。
拔 USB-UART 后 500 ms 停运动、10 s 断电锁存由固件落实（PC 端 M1 不改该保护）。

## 7. 回滚与恢复

- **只回滚 PC 工具**：关闭 M1 → 从成功基线标签 `v1.5.3-servo-pass-20261214` 或本机备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3 上位机。
  固件不需要改/重烧。Android M1a 修复另需安装新 APK；Android 回滚可回装原 `chen_bot_v1.5.3.apk`。
  原 `gui.py` SHA-256：`E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18`。
- **完整恢复**：按备份 `RESTORE_STEPS.txt` / `BACKUP_MANIFEST.txt` 操作；不要用未备份的 reset/clean/checkout 覆盖工作区。
- M1 未合并主线、未建立正式 `v1.5.3m1` 标签；成功基线标签不移动。

## 8. 常见问题

| 现象 | 处理 |
|---|---|
| 窗口标题还是 `chen_bot V1.5.3 上位机` / 数据不刷新 | 旧进程未关闭；从 M1 维护分支运行 `pc_host\gui.py`。单实例会优先聚焦旧窗口 |
| 标题 M1，但顶部显示固件 1.5.3 | **正常**：PC 是 M1，固件仍是已验证的 V1.5.3；不要为了“版本一致”去改固件 |
| 滑块 1610 µs，遥测显示 1760 µs | 滑块是本地未发送目标；松开才发送。看“目标脉宽”“指令角度”“输出脉宽”三个标签，勿混为一谈 |
| 日志出现 `NAK ... (code 5)` | 当前无有效 ARM 会话（曾被 STOP/断链/硬故障结束）；重新 ARM，M1 不会隐藏 NAK |
| 出现 `错误: 'H' format...` | 旧 PC 负角度解码 bug；确认运行 M1/V1.5.3 上位机并重启 |
| 找不到串口 / 收不到状态 | 装 CH340/CP210x 驱动；确认 TX/RX 交叉、共地、115200；`monitor.py --list-ports` |
| ARM 后仍报 timeout | 确认固件是 V1.5.3（非 ≤1.5.2）；检查是否在非零运动中断后 200 ms 无新帧 |
| 主动流缺失/回退警告 | M1 无主动流 200 ms 后会低频查询并提示；检查遥测任务/串口。主动流恢复自动停止查询 |
| 安卓 BLE 不能 ARM/操控，而 PC 正在控制 | 同一时刻只能一个 owner；PC 占用时 BLE 会被 NAK code 6。安卓 M1a 可弹“释放并接管”，或任一端先 DISARM 再由安卓 ARM |
| PC 事件日志蓝牙反复“已连接/未连接” | 旧安卓 App 的 500 ms 轮询+无心跳落在 500 ms `ble_link` 监督边界；安装 `chen_bot_v1.5.3m1a.apk`（安卓 M1a）。App 切后台后断开是预期；真机仍待复测 |
| 回滚旧上位机 | 见 §7；固件不重烧、PC 工具无需重装；Android M1a 修复需安装新 M1a APK，回滚可回装原 APK |

详细协议/单位见 [`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)；构建、烧录与故障判读见 [`../docs/DEBUG_GUIDE.md`](../docs/DEBUG_GUIDE.md)。
