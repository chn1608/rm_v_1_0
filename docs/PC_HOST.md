# PC 上位机 V1.5.0

位置：`pc_host/`（Python 3 + pyserial，无需其他依赖）
链路：PC ↔ USB-UART 桥（3.3 V TTL，桥的 VCC 不接）↔ MCU USART1（PA9/PA10，115200 8N1）

## 1. 图形界面 `gui.py`

```powershell
cd pc_host
python gui.py            # 真实串口
python gui.py --demo     # 本地生成数据，不需要硬件
```

| 区域 | 内容 |
|---|---|
| 顶部 | 串口选择、波特率、连接/断开、链路状态、**固件版本 + 配置 + 功能位图** |
| 大字区 | 电池电压、系统状态、控制权 |
| 指标区 | 运行时间、舵机脉冲/角度、左右输出、**左右转速**、**K1/K2 后电压**、满占空计时、最坏循环、帧计数、电流 |
| 左下 | 电池电压趋势（最近 120 点） |
| 右下 | 事件日志（状态变化、故障名、蓝牙在线状态） |
| 页脚 | `链路：USART1 PA9/PA10 · 115200 8N1 · 协议 0x10 · 上位机 V1.5.0` |

- 通信在后台线程，UI 只从队列取数据，线程与界面解耦。
- 单实例：重复启动会把已有窗口提到前台。
- 未连接时所有读数显示 `--`，不会把上一次的数值伪装成实时值。
- 数据源标 `uncalibrated` 时只照实显示数值，不会当作标定完成。

## 2. 命令行 `monitor.py`

```powershell
python monitor.py --list-ports
python monitor.py --serial COM7 --samples 20 --period-ms 50
python monitor.py --serial COM7 --record run.bin      # 录制原始字节
python monitor.py --replay run.bin --csv run.csv      # 离线分析
```

每行输出一个 JSON（含 `state/owner/bus_mv/faults/fault_names/rpm_left/...`），
`--csv` 直接导出表格。回放模式不需要硬件，用于事后核对。

## 3. 权限

PC 默认**只监测 + 受限调试**：

| 能力 | 允许 |
|---|---|
| STATUS / HEALTH / VERSION / FAULTS / PARAM_GET | ✔ |
| PARAM_SET（运行时类，如遥测周期） | ✔（仅停机时） |
| PARAM_SET（安全/标定类） | ✘（需本地维护权限） |
| PARAM_SAVE | ✔（仅停机时，固件会先切断输出） |
| ARM / DISARM / MOTION / SERVO | ✘（协议层直接 `NAK 1`） |

固件侧写死：`may_control()` 只接受 BLE 与本地，PC 永远不是运动控制源。

## 4. 测试

```powershell
cd pc_host
python -m unittest test_protocol test_vectors -v
```

13 项用例：帧向量（STATUS/MOTION/SERVO/PARAM_SAVE）、CRC 参考值、解码环回、
损坏 CRC 拒绝、48 字节 layout 2 各字段单位、36 字节 layout 1 兼容、故障名、版本应答、NAK 原因码。

## 5. 常见问题

| 现象 | 处理 |
|---|---|
| 找不到串口 | 装 CH340/CP210x 驱动；`python monitor.py --list-ports` 确认 |
| 连上但一直"没有收到状态帧" | 检查 TX/RX 是否交叉、是否共地、固件是否在同一波特率 |
| 版本显示 `0.0.0` | 固件过旧或不是本工程镜像；查 `VERSION` 应答 |
| 速率不稳 | 提高 `--period-ms`；USB-UART 桥本身有缓冲，115200 下单帧 57 字节足够 |
