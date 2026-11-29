# 当前进度（唯一权威状态）

更新：2026-11-29　架构：**V3.0 · UART 上位机（CAN 已彻底移除）**

> 本文件是工程状态的唯一权威入口；其它文档若冲突以此为准。

## 1. 架构变更（V3.0）

| 项 | V2.0 | V3.0 |
|---|---|---|
| PC 链路 | USB2CAN + FDCAN | **UART：USART1 PA9/PA10，115200 8N1** |
| USB-UART 桥 | — | 达妙 USB2CAN 适配器的 **UART 透传口**（官方工具「串口窗口」模式）或任意 3.3 V USB-TTL |
| CAN | 活动功能 | **已删除**：驱动、分段重组、中断、bus-off、故障位、构建依赖、PC 后端 |
| 释放资源 | — | **PD0/PD1** 回归普通 GPIO 预留；HAL FDCAN 模块不再编译 |

蓝牙（UART7）与 LCD 保持不变；PC 串口与 BLE 串口相互独立。

## 2. 引脚（V3.0）

| 功能 | 引脚 |
|---|---|
| 上位机串口 | **PA9 (TX) / PA10 (RX)**，115200 8N1，3.3 V TTL |
| 蓝牙 | TX **PE8** / RX **PE7**；LINK **PD14** / STA **PD15** |
| 电机 PWM | **PA0 / PA2**（TIM5_CH1/CH3，20 kHz） |
| AIN1/AIN2 | **PE13 / PE14** |
| BIN1/BIN2 | **PC12 / PC11** |
| STBY | **PC10** |
| K1 / K2 | **PE1 / PE0** |
| 急停健康 / 再使能 | **PE2 / PE3** |
| 舵机 | **PE9**（TIM1_CH1） |
| 电压 | PC4 母线（11 倍）/ PA4 K1 后 / PA6 K2 后 |
| LCD | PE15 / PB3 / PD7 / PD10 / PB10 / PB11 / PA5 |
| 已释放 | **PD0 / PD1**（原 CAN1） |
| 禁止占用 | **PA1 / PB0 / PA3**（W25Q64） |
| 编码器 A/B | **待分配**（5 V→3.3 V 兼容未确认） |

## 3. 固件状态

| 项 | 状态 |
|---|---|
| 编译 | Keil 0 错误 0 警告，**Code 50560 / RO 10484 / RW 100 / ZI 22564** |
| 串口驱动 | 中断收发 + 256 B 环形缓冲；溢出置丢包标志；错误回调恢复 |
| 任务 | control 5 ms、comm 5 ms、telemetry 50 ms、hmi 20 ms、diag 1000 ms |
| 安全 | K2→100 ms→K1→STBY；`board_fatal()` 直接写 BSRR 关断 |
| 审查整改 | P0-02/P0-04/P1-09 已修；其余见 `只读审查报告_2026-11-28.MD` 批注 |

## 4. 上位机与安卓

| 端 | 位置 | 说明 |
|---|---|---|
| PC 图形 | `soft1/development/PC_Debug/gui.py` | 串口 + 波特率、单实例、断开清值、曲线/日志 |
| PC 命令行 | `soft1/development/PC_Debug/monitor.py` | `--serial COMx [--baud]`、`--list-ports`、`--sim`、`--replay`、`--csv`、`--record` |
| 串口传输 | `serial_link.py` | PySerial 封装 |
| 协议测试 | `test_protocol.py` | 7 项：帧向量、CRC、解析、单位 |
| Android | `android/chen_bot_v1_0.apk` | BLE 遥控，协议与固件逐字节一致 |

## 5. 接线图

- **现行**：`docs/wiring_v3.pdf`（同名 `.png`，UART 版）
- 历史：`wiring_v2.pdf`（CAN 版）、`wiring_chen_bot_v1_0.pdf`（V1.x）

## 6. 文档索引

| 文档 | 用途 |
|---|---|
| `docs/HARDWARE_V2.md` | 硬件接口（V3.0 补 UART 段） |
| `docs/PROTOCOL.md` | 协议（UART 承载） |
| `docs/HISTORY_CAN_LINK.md` | 历史 CAN 方案（不再作为依据） |
| `docs/ANDROID.md` | 安卓端 |
| `docs/DEVELOPMENT_STATUS.md` | 分期状态 |
| `docs/TEST_REPORT.md` | 构建与测试证据 |

## 7. 未闭合项（软件不可代偿）

编码器电平与引脚、轮径、TB6612 堵转保护、急停/再使能实物接线、
触点粘连、BLE 型号与 GATT、PC4/PA4/PA6 两点标定。

## 8. 实机验证记录

### 2026-11-29 18:22 · UART 链路首次通联

| 项 | 观测值 |
|---|---|
| 端口/波特率 | COM10 @ 115200（USB2CAN 适配器 UART 透传口） |
| 有效帧 / 错误帧 | **19 / 0** |
| 系统状态 / 控制权 | standby / none（CHEN_FEATURE_ACTUATION=0 的预期值） |
| 运行时间 | 556 s（与板子上电时长一致，可排除回环伪造） |
| 舵机 | 1500 µs / 0 m°（未使能时的中位保持） |
| 电池电压 | 2.80 V（PC4 ≈ 0.25 V，**未接电池**，非链路问题） |

结论：请求—应答双向成立，CRC 校验通过，遥测字段与固件快照一致。

### 2026-11-29 21:55 · UART 驱动 V3.1 修复（实机）

台架现象：遥测持续输出，但所有请求（PING/VERSION/STOP）都无应答。

根因：link_rx_complete() 在检测到 UART 错误时直接 
eturn，没有重新挂接
HAL_UART_Receive_IT()，一次线路毛刺即让 RX 永久停摆；另外回复帧在遥测发送
占用 UART 时被直接丢弃。

修复：
1. 错误路径统一重新挂接收（
x_arm()），并清 ErrorCode；
2. TX 改为 192 字节环形队列 + 64 字节分块，HAL_UART_TxCpltCallback 续发，
   遥测与应答不再互相挤掉；
3. 队列满时返回 DEV_IO（不阻塞控制任务）。

验证：烧录后 1.0 s 稳定收到 21 帧 STATUS_REPLY、945 字节、无杂散字节。
