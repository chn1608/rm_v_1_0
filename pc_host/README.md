# PC 上位机 V1.5.0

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
| `gui.py` | tkinter 图形界面：状态栏（固件身份）、遥测、电压趋势、事件日志；单实例 |
| `monitor.py` | 命令行采集：JSON 输出、`--csv` 导出、`--record` 录制、`--replay` 回放 |
| `protocol.py` | 帧编解码、48/36 字节状态、版本/健康/ACK 解码（与固件、安卓三端共用定义） |
| `serial_link.py` | pyserial 薄封装与串口枚举 |
| `test_protocol.py` / `test_vectors.py` | 13 项协议用例与共享字节向量 |
| `vectors.txt` | 三端共享的字节级测试向量 |
| `启动上位机.cmd` | Windows 双击启动 |

## 测试

```powershell
python -m unittest test_protocol test_vectors -v
```

## 权限

PC 只能监测与受限调试：状态/健康/版本/故障/参数读、运行时参数写、停机时保存参数；
**不能** ARM、运动或控制舵机（固件返回 `NAK 1`）。

文档：[`../docs/PC_HOST.md`](../docs/PC_HOST.md)　协议：[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)
