> **当前进度（2026-11-28）**：工程状态以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为准。
> 本文若与它冲突（引脚、构建统计、链路状态），以 CURRENT_STATE 为准。

# 开发状态

日期：2026-11-27　基线：`chen_bot_v_1_0`（新建，独立于 `Firmware/` 旧版本）

## 已完成

| 范围 | 状态 | 证据 |
|---|---|---|
| 分层目录 | 完成 | `Firmware/{Config,BSP,Device/Real,Device/Mock,Control,Service,Debug,APP,HMI,Test}` |
| 统一设备抽象 | 完成 | `Device/devices.h`，10 类设备回调 + `Transport` |
| 安全状态机与控制权 | 完成 | `Control/safety.c`，主机用例覆盖使能/超时/锁存/清除 |
| 参数集中管理 | 完成 | `Config/params.c`，13 个参数、三分类、CRC、耦合校验 |
| 通信协议 v1.0 | 完成 | 帧格式与既有向量兼容，命令集扩展到 12 条 |
| 统一状态快照 | 完成 | `Service/snapshot.c`，36 字节线上编码 |
| 调试服务与权限矩阵 | 完成 | `Debug/debug_service.c` |
| FreeRTOS 任务 | 完成 | 5 个任务，静态分配，周期见 `FREERTOS_TASKS.md` |
| LCD + 五向键 HMI | 完成（软件） | 六页界面、局部刷新、最近档位判键 |
| SIM/BENCH/RUN | 完成 | 三配置均链接成功 |
| 主机自动化测试 | 完成 | 9 组用例全部通过 |
| Keil 工程 | 完成 | `MDK-ARM/chen_bot_v_1_0.uvprojx`，0 错误 0 警告 |

## 进行中 / 下一步

1. **实物点亮**：烧录 RUN/SIM 镜像，确认 LCD 六页、按键方向与档位。
2. **按键实测**：记录五档实际 mV，写入 `docs/DEBUG_GUIDE.md` 标定表
   （当前按模块原理图归类，已留 ±15% 容差）。
3. **BLE 链路**：取得 ATK-BLE02 手册后在 `BSP/uart_link.c` 上对接，
   并用 `MSG_STATUS` 验证端到端时延。
4. **动力启用**：电气验收后置 `CHEN_FEATURE_ACTUATION=1`，先空载单轮，
   再按 `ACCEPTANCE.md` 逐项测试。
5. **参数持久化**：`CHEN_FEATURE_PARAM_NVM` 目前为 0，接口已在
   `Config/params.c` 留出 CRC 与版本字段。

## 阻塞项

| 阻塞 | 影响模块 | 需要 |
|---|---|---|
| 电池/触点分压未标定 | `BSP/board.c` 电压换算 | 万用表实测两点 |
| 编码器未安装 | `Control/pid.c` 闭环 | 硬件到位 |
| 电流检测未安装 | 快照/故障 | 硬件到位 |
| 继电器触点反馈未接线 | 故障页 | 硬件到位 |
| IWDG 未启用 | 复位保护 | 需先确认停机调试策略 |

## 与旧版本的关系

- `Firmware/`（LCD_SMOKE 台架）保持不变，仍可独立构建与烧录。
- 新框架按 V1.2 分层与命名重写，复用其已验证的协议 CRC、HMI 渲染与按键判据。
- 两套工程互不引用，避免重构影响在用的台架固件。

## 2026-11-28 更新

| 范围 | 状态 | 证据 / 位置 |
|---|---|---|
| 五向键 | 完成并实物确认 | 官方 RAW 窗口（0–200 中 / 700–1000 右 / 1500–1800 左 / 2200–2500 上 / 2800–3500 下），40 ms 稳定窗 + 40 ms 屏蔽窗 |
| ADC | 修复 | 通道改用编码字 `__LL_ADC_DECIMAL_NB_TO_CHANNEL`；三 rank 固定扫描 + 缓存 |
| USART 链路 | 已删除 | `uart_link.c` 仅保留 UART7（BLE）；`CHEN_FEATURE_PC_DEBUG` 移除 |
| FDCAN | 修复并增强 | 消息 RAM（Rx8/Tx8）、`FDCAN_IT_BUS_OFF` 自动重启、内部回环自检 `board_can_self_test_ok()` |
| 链路故障可见 | 完成 | CAN 初始化失败 → `FAULT_COMM`，屏幕故障码显示 |
| 主机测试 | 迁移 | 移到仓库 `Tests/test_core.c`，固件目录内不含任何测试代码 |
| PC 上位机 | 完成 | `gui.py`（tkinter，单实例）、`monitor.py`、`usb2can_link.py`、`can_link.py` |
| 接线图 | 重做 | `diag_photo/wiring_v1.4.0.pdf`，绿/黄/红三级，全部使用 MCU 引脚名 |

### 阻塞

1. 实机联调时 ST-Link 与 USB2CAN 适配器均已断开，当前无法烧录/抓包。
2. CAN 总线无 ACK：适配器需用官方上位机配置为 CAN2.0 + 1 Mbps 并「更新配置」。
3. TB6612 供电超压（红框项）必须先补 12 V 降压。

### 下一步

1. 接回 ST-Link 烧录当前镜像，确认故障码为 0、回环自检通过。
2. 适配器按官方说明书配置后复测总线。
3. 硬件补齐 12 V 降压与 5 V 供电后，再按 `ACCEPTANCE.md` 逐项带载。

## 2026-11-28 硬件基线升级到 V2.0

| 项 | 状态 |
|---|---|
| 电机 | 换 1:90 霍尔编码器 TT（4680 计数/圈），参数入 `board_config.h` |
| 引脚 | 按 V2.0 表全部迁移（TIM5 PWM、PC10 STBY、PC11/PC12 BIN、PE0/PE1 继电器、PE2 急停、PE3 再使能） |
| 继电器时序 | 新增 `board_power_set()` 非阻塞时序：K2 →100ms→ K1 |
| 急停/再使能 | 新增 `board_estop_healthy()` / `board_reenable_pressed()`，PE2/PE3 上拉输入 |
| 编码器 | 计数常量已定义；**引脚待分配**，未确认前不接线（红线项） |
| 文档 | 新增 `docs/HARDWARE_V2.md`，接线图更新为 V2.0（`diag_photo/wiring_v1.4.0.pdf`） |
| 编译 | Keil 0 错误 0 警告（Code 55376） |

### 仍阻塞

1. 编码器 A/B 引脚分配与 4.5–5V→3.3V 电平兼容（硬件事项，未确认前禁止接线）。
2. 堵转 1.3A 超 TB6612 连续 1.0A，无电流传感器，只能限时。
3. 急停/再使能硬件尚未接线，`CHEN_FEATURE_ESTOP_INPUT` 仍为 0，避免误触发。

## 2026-11-28 Android 遥控端

| 项 | 状态 |
|---|---|
| App | `android/`（Java，BLE + V1.0 帧），UI 含方向键/STOP/ARM/舵机/遥测/日志 |
| 协议一致性 | Java 与 Python 参考实现逐字节一致（STATUS/MOTION/SERVO） |
| 构建 | 无 Gradle，aapt2 + javac + d8 + zipalign + apksigner 全流程脚本化 |
| 产物 | `android/chen_bot_v1_0.apk`（20.9 KB，minSdk 23 / target 33，debug 签名） |
| 限制 | BLE UUID 运行时发现；模块型号未锁；固件未使能动力，ARM 会被拒绝 |

> 接线图版本说明：`diag_photo/wiring_v1.4.0.pdf` 为 **V2.0 现行版**；
> 仓库中若存在标注 TIM2/PA1/PD8/PD9 的旧图，一律视为**历史版本**，不得用于接线。
