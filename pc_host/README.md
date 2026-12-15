# PC 上位机 V1.5.3M1（维护版）

Python 3 + pyserial；图形界面与命令行两种用法。链路为 USART1（PA9/PA10，115200 8N1）。
**V1.5.4.3 电机专项沿用本 PC 工具未改**：协议/命令/STATUS 布局不变；连接 V1.5.4.3 固件时顶部 VERSION 仍显示三段
`1.5.4 · RUN`，完整 `V1.5.4.3` 见 LCD/HEX 名/构建清单。PC 40 项回归在本轮通过；没有新 PC 版本、无需重装。
**配合已验证的 V1.5.3 固件使用；PC 工具为 V1.5.3M1，固件不重烧、PC 工具不重装；Android M1a APK 见下。**

> 固件/HEX 未改，**不需要重烧**；PC 工具已是 M1（不重装）；Android 端另有 M1a 维护 APK
> `android\chen_bot_v1.5.3m1a.apk`（1.5.3M1a / code 12），详见 [`../docs/ANDROID.md`](../docs/ANDROID.md)。

> 窗口标题/页脚：`V1.5.3M1`。连接后顶部的固件版本来自板载 `VERSION`，仍为 `1.5.3 · RUN`。
> 成功基线标签 `v1.5.3-servo-pass-20261214` 与成功版 PC 工具（`gui.py` SHA-256 `E4059B...422D18`）保持可恢复。

## 快速开始

```powershell
pip install pyserial
python gui.py            # 图形界面，标题应为 “chen_bot V1.5.3M1 上位机”
python gui.py --demo     # 无硬件，本地造数
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
```

先关闭所有旧 V1.5.3 图形界面，再启动 M1；连接后确认顶部固件显示 `1.5.3 · RUN`。
舵机滑块是“目标脉宽（松开发送）”；“舵机指令角度 (°)”与“舵机输出脉宽 (µs，软件计算)”是两个字段，
短时不同可能来自本地未发送目标、斜坡或保持。

## 文件

| 文件 | 说明 |
|---|---|
| `gui.py` | tkinter 图形界面 V1.5.3M1：主动遥测接收、最新快照/事件队列、30 ms 数值刷新、100 ms 曲线；度显示；有线遥控；单实例 |
| `monitor.py` | 命令行采集：JSON 输出、`--csv` 导出、`--record` 录制、`--replay` 回放（**未改**，`servo_mdeg` 仍为毫度） |
| `protocol.py` | 帧编解码、48/36 字节状态、版本/健康/ACK 解码（**未改**，与固件/安卓共用） |
| `serial_link.py` | pyserial 薄封装与串口枚举（**未改**） |
| `test_protocol.py` / `test_vectors.py` | 原 15 项协议/向量用例（**未删改**） |
| `test_gui_rx.py` | 显示/UI 回归 14 项（角度、标签、滑块、ARM/keepalive/STOP、事件、断线/关闭） |
| `test_m1_receive.py` | 接收/调度回归 11 项（同批帧、分片、主动流优先/回退、事件、坏帧、序号、队列） |
| `bench_latency.py` | 可复现的模拟延迟基准（虚拟 MCU；**不开串口、不驱动硬件**） |
| `vectors.txt` | 三端共享字节级测试向量 |
| `启动上位机.cmd` | Windows 双击启动 |

## V1.5.3M1 说明

- 后台连续读并完整解析每次读入；同批次 STATUS + ACK/NAK/VERSION/HEALTH 不再丢弃后续帧。
- 有主动 STATUS 流时不发 STATUS 查询；无主动流 200 ms 后才低频回退，主动流静默 1.5 s 切回退，恢复自动停止。
- 遥测只显示最新快照；故障、状态/控制权、链路、急停、BLE、ACK/NAK 等事件单独入有界队列，不被覆盖。
- 命令与查询共享线程安全序号源并跳过 0；查询回复按在途/最近序号识别，避免与命令 ACK 混淆。
- 无 `H format` 旧 bug；NAK 前缀与命令名保留；M1 不隐藏 NAK，包括历史 code 5。
- 100 ms `MOTION(0,0)` keepalive、零运动不 timeout、非零运动 200 ms 保护、STOP/DISARM、断线清理与关闭 STOP 保持。

## 测试与基准

```powershell
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v   # 40 项：原 15 + 新增 25
python bench_latency.py --pc-host . --out m1.json                              # 模拟延迟；40 样本默认
```

同一场景 40 样本（**虚拟串口/软件路径，不是现场实物**）：界面刷新 9.95 → 20.0 Hz；
释放→目标角度 UI 显示 P95 11.5 s → 68.7 ms；UI 接收→显示 P95 102.9 → 35.8 ms；
ACK 14/40 → 40/40；活动 STATUS 233/703 → 701/701；后台 STATUS 查询 350 → 0。
完整方法、样本数和限制见 [`../docs/TEST_REPORT.md`](../docs/TEST_REPORT.md) §7。

## 权限（未改）

PC 是**有线遥控**端：ARM/DISARM/STOP/MOTION/SERVO/PING；V1.5.3 不要求 PE3/PE2 作为 ARM 前置。
ARM 后每 100 ms 发 `MOTION(0,0)` 保持会话；断链 500 ms/10 s 与电压、运动、舵机保护仍由固件执行。
安全/标定类参数写入仍需本地维护权限。`monitor.py` 与 CSV 单位未改（`servo_mdeg` 毫度）。

## 回滚

关闭 M1，从成功基线标签 `v1.5.3-servo-pass-20261214` 或本机备份
`rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3 上位机即可；
**固件/HEX 无需重烧**；Android M1a 修复需安装新 M1a APK（原 APK 保留）。详见 [`../docs/PC_HOST.md`](../docs/PC_HOST.md) §7。

文档：[`../docs/PC_HOST.md`](../docs/PC_HOST.md)　协议：[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)　测试：[`../docs/TEST_REPORT.md`](../docs/TEST_REPORT.md)
