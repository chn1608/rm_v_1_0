# V1.5.4.4 有线单轮电机调试入口（PC）

独立的 CLI，不改动成功冻结的 PC M1 GUI/接收逻辑；复用 `pc_host/protocol.py`、`pc_host/serial_link.py`。只通过有线 USART1 控制，**不替代 Android/BLE，不自动 ARM、不自动重连、不自动重试、不自动升占空**。

## 运行

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean\pc_motor_debug
python -m unittest -v test_motor_pilot       # 无串口、纯软件测试
python motor_debug.py --list-ports
python motor_debug.py --port COM10
```

首轮默认占空上限 300‰。只有负责人明确批准更高占空时才使用 `--allow-high-duty`（该开关把默认上限提高到 1000‰）；`--max-duty` 可下调或显式设值。持续 `hold` 默认上限 2000 ms（`--hold-max-ms` 100..5000），到时不续发。每 100 ms 续发（`--period-ms` 50..150），固件 200 ms 死手。状态回传超过 `--status-timeout-ms`（默认 350 ms）、失去 `remote/pc` 拥有权、`motion_permitted=false`、串口失败、退出或 Ctrl+C 时清意图并 **发 STOP**；正常短时结束/`release` 发 MOTION(0,0) 停止斜坡。

## 命令

| 命令 | 行为 |
|---|---|
| `arm` | 发送 ARM；不会自动开始电机；需等待 ACK 和 STATUS 的 `remote/PC` |
| `status` | 显示最新 STATUS（state/owner/motion/faults/estop/cmd/out/bus/rpm） |
| `diag` | 发送只读 `0x0F`，显示 64 B 电机首因/门控/PE2/供电/CCR 诊断 |
| `left <duty> <ms>` | 左轮单轮限时点动，右轮始终 0 |
| `right <duty> <ms>` | 右轮单轮限时点动，左轮始终 0 |
| `both <left> <right> <ms>` | 双轮限时点动（需另行批准） |
| `hold left|right <duty>` | 持续点动；最长 2 s，`release`/任意 STOP/失联停止 |
| `release` | 发送 MOTION(0,0)，保留会话但清意图 |
| `stop` | 发送 STOP（固件最高优先 latch；撤权/断电，不等待队列） |
| `quit` | STOP 后关闭串口 |

非零命令只有最新 STATUS 证明 `state=remote`、`owner=pc`、`motion_permitted=true` 才会下发；否则拒绝并显示状态/原因。`--allow-high-duty` 只是解除 PC 端上限，**不等于**硬件允许高占空；首轮应保持保守限流、固定车轮、短时和可触达 STOP。F14 手动高占空空转不能证明 300‰ 能起转，也不能证明自动 K1/VM 或双轮带载。

## 测试覆盖

`test_motor_pilot.py` 无串口：显式 ARM/diag、单轮 payload、定时结束、hold 上限、状态过期→STOP、非许可/换 owner 拒绝、写失败→STOP/不复位、无自动 ARM/重启、诊断 64 B 解析。它不测试真实串口/GATT/引脚/VM；PC CLI 的 `diag` 字段布局见 `docs/PROTOCOL.md` §V1.5.4.4。
