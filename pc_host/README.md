# PC 上位机 V1.5.3

Python 3 + pyserial。图形界面与命令行两种用法，链路为 USART1（PA9/PA10，115200 8N1）。

## 快速开始

```powershell
pip install pyserial
python gui.py            # 图形界面
python gui.py --demo     # 无硬件，本地造数
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
```

## 文件

| 文件 | 说明 |
|---|---|
| `gui.py` | tkinter 图形界面：状态栏（固件身份）、遥测、电压趋势、事件日志，以及**有线串口遥控**面板（ARM/DISARM/STOP/方向/舵机/PING）；单实例 |
| `monitor.py` | 命令行采集：JSON 输出、`--csv` 导出、`--record` 录制、`--replay` 回放 |
| `protocol.py` | 帧编解码、48/36 字节状态、版本/健康/ACK 解码（与固件、安卓三端共用定义） |
| `serial_link.py` | pyserial 薄封装与串口枚举 |
| `test_protocol.py` / `test_vectors.py` | 15 项协议用例与共享字节向量 |
| `vectors.txt` | 三端共享的字节级测试向量 |
| `启动上位机.cmd` | Windows 双击启动 |

## V1.5.3 说明

- NAK 日志前缀修正为 `NAK ...`；`NAK MOTION: 尚未 ARM (code 5)` 不再显示成 ACK。
- 配合 V1.5.3 固件：空闲/`(0,0)` 不启动 200 ms 死手；非零运动中断仍有 200 ms 保护。
- 固件与 PC 工具版本需同时更新；旧图形界面不会显示板载版本。

## 测试

```powershell
python -m unittest test_protocol test_vectors -v
```

## 权限

PC 既是监测端，也是与 BLE 同级的**有线遥控**：可 ARM/DISARM/STOP/MOTION/SERVO/PING。
V1.5.3 固件不再要求 PE3/PE2 作为 ARM 前置条件；上位机在 ARM 后每 100 ms 发 `MOTION(0,0)`
保持会话，ACK/NAK 带命令名；仍受 200 ms 运动超时、500 ms/10 s 链路监督和电压窗口约束。
安全/标定类参数写入仍需本地维护权限。

文档：[`../docs/PC_HOST.md`](../docs/PC_HOST.md)　协议：[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)
