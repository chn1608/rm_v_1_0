# 现行工程状态 · V1.5.0

更新：2026-12-06　｜　唯一现行状态文档：本文与其他文档冲突时，以本文为准。
配套：[`HARDWARE_INTERFACE.md`](HARDWARE_INTERFACE.md)（模块接口与假定）、[`DEVELOPMENT_STATUS.md`](DEVELOPMENT_STATUS.md)（阶段与决策记录）。

## 1. 一句话状态

软件侧 V1.5.0 已完成：固件（RUN/BENCH/SIM 三配置）0 错 0 警告编译通过，主机 15 组单元测试与
PC 端 13 项协议用例通过，安卓 APK 构建通过；V3.0 已定版的硬件功能锁全部解除并落到实际驱动。
**尚未完成的都是必须上实物才能做的验证**（见第 8 节），软件不会替它们下结论。

| 项目 | 版本 | 产物 |
|---|---|---|
| 固件 | 1.5.0（`CHEN_FW_VERSION_*`） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.0.hex` |
| Keil 工程 | Define `CHEN_FW_VERSION_STR="1.5.0"`，`CHEN_PROFILE=3`（RUN） | `MDK-ARM/chen_bot_v_1_0.uvprojx` |
| LCD | `V1.5.0` | `HMI_VERSION = CHEN_FW_VERSION_CODE` |
| 安卓 | versionName `1.5.0` / versionCode `7` / targetSdk 35 | `android/chen_bot_v1.5.0.apk` |
| PC 上位机 | `1.5.0` | `pc_host/gui.py`、`pc_host/monitor.py` |
| 接线图 | `V1.5.0` | `diag_photo/wiring_v1.5.0.pdf/.png` |
| 配电图 | `V1.5.0` | `diag_photo/power_distribution_v1.5.0.pdf/.png` |

## 2. 本轮（V1.5.0）实际改动

### 2.1 解除硬件功能锁（V1.5.0 §5）

| 开关 | V1.4.2 | V1.5.0 | 依据与落地方式 |
|---|---|---|---|
| `CHEN_FEATURE_ACTUATION` | 0 | **1** | TB6612 + LD-220MG 已在 V3.0 定版；输出仍受 ARM/再使能/互锁/电压约束 |
| `CHEN_FEATURE_ENCODER` | 0 | **1** | TIM3(PB4/PB5)、TIM4(PB6/PB7) 编码器模式，4680 计数/圈，实测 rpm 入状态帧 |
| `CHEN_FEATURE_ESTOP_INPUT` | 0 | **1** | PE2 的 2NC 干接点，闭合=健康；RUN 配置下为必需条件 |
| `CHEN_FEATURE_RELAY_FEEDBACK` | 0 | **1** | 无辅助触点，用 PA4/PA6 两个采样通道推断 K1/K2 是否闭合（带回差） |
| `CHEN_FEATURE_PARAM_NVM` | 0 | **1** | Flash 扇区 7 追加式记录，CRC + 范围双重校验 |
| `CHEN_FEATURE_IMU` | 未实现 | **1** | BMI088（SPI2 PB13/PC1/PC2_C，CS PC0/PC3），WHO_AM_I 自检通过才报有效 |
| `CHEN_FEATURE_CURRENT_SENSOR` | 0 | 0 | **硬件不存在**：TB6612 载板无分流/INA，保持 0 并如实报"未安装" |
| `CHEN_FEATURE_SERVO_FEEDBACK` | 0 | 0 | **硬件不存在**：LD-220MG 无位置线，只显示指令角度 |
| IWDG | 未启用 | **启用** | 500 ms，仅在 5 个任务全部健康时喂狗 |

"解除功能锁"只改变**编译进什么**，不改变**什么时候允许输出**：SIM 仍禁止真实输出，
BENCH/RUN 仍需自检通过 + 物理再使能 + ARM 会话 + 动力就绪。

### 2.2 修复了一个会让人误判"功能已解锁"的编译期缺陷

V1.4.2 的 `features.h` 在 `profile.h` 之前被包含时，`CHEN_PROFILE` 尚未定义，
`#if CHEN_PROFILE == CHEN_SIM` 恒真，于是 `CHEN_REAL_OUTPUTS` 在**每个**翻译单元里都变成 0——
`safety_arm()` 被编译成"永远返回 false"。也就是说即使把 ACTUATION 改成 1，也无法 ARM。
V1.5.0 让 `features.h` 自己包含 `profile.h`，并在单元测试里断言 feature 位图确实包含
ACTUATION/ENCODER/ESTOP/RELAY/NVM/IWDG。

### 2.3 安全状态机（V3.0 §6.7 分级降级）

- 上电即无动力；**物理再使能（PE3）**是唯一解除硬故障与授权 ARM 的途径，且一次性有效（60 s 内）。
- 命令超时（200 ms）/堵转/编码器无反馈 = **软故障**：清运动权限、保留动力，重新 ARM 即可，无需再按按钮。
- 断链两段：**500 ms** 无有效帧 → PWM 归零、K1/K2 保持；**10 s** 仍未恢复 → 硬故障、断开 K1 再 K2、锁存。
- 急停（PE2 断开）最高优先级，硬件已切断，软件锁存并上报；旋出后必须重新再使能。
- 舵机 300 ms 独立有效期：超时保持最后脉宽，不触发底盘故障，也不刷新底盘心跳。
- 复位后不恢复运动：看门狗/异常复位记录在 RTC 备份寄存器，并在启动时锁存 `FAULT_WATCHDOG`。

### 2.4 单一所有者与任务模型（V1.5.0 §7.2）

- 只有 **control 任务**能改安全状态、执行器输出和共享快照。
- comm 任务只处理**只读**命令（STATUS/HEALTH/VERSION/FAULTS/PARAM_GET），
  需要改状态的命令（ARM/DISARM/STOP/MOTION/SERVO/PARAM_SET/PARAM_SAVE）经请求环交给 control 任务。
- LCD 的本地操作走同一个请求环，因此按键与 BLE 帧遵守同一套权限模型。
- 请求环与应答环都是 SPSC + 临界区，不会重复消费或丢索引。

### 2.5 可靠性与异常处理

- **IWDG 500 ms**，控制任务在 5 个任务心跳全部在窗口内时才喂狗；喂狗点唯一。
- **DWT 周期计数器**测真实执行时间，最坏循环时间写入状态帧与健康帧。
- **HardFault/BusFault/MemManage/UsageFault/NMI/栈溢出** → 立即断开输出 → 记录原因 → 复位；
  连续 3 次异常则停在安全态不再重启（避免输出级反复上电）。
- 全部阻塞点有超时：ADC 每次转换 2 ms 轮询、UART 无阻塞发送、闪存等待有界。
- 参数保存不再擦除扇区：128 字节记录追加写入，约 1 ms，不触发看门狗；扇区满时在**启动阶段**整理。

### 2.6 协议扩展（帧格式不变）

- 帧版本仍为 `0x10`，帧结构未改（V1.5.0 §9.3：协议版本独立管理）。
- **STATUS 载荷 36 → 48 字节（layout 2）**：新增左右 rpm、K1/K2 采样、满占空计时、flags2、健康位图。
  三端解码器都接受 36 与 48 两种长度，回滚到旧固件不会让工具失明。
- **VERSION 应答 9 → 12 字节**：新增 24 位功能位图，主机可验证"镜像里到底有什么"。
- 新增 `PARAM_SAVE (0x0D)`；NAK 新增原因码 `7 = reenable`（需要现场再使能）。
- FAULTS 应答 8 → 12 字节：故障字、ARM 次数、跳闸次数。

## 3. 交付物与哈希

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.0.hex` | 209,588 B | `16F389E0F9CEB647BD4942417D6D60A85941D3D8A14076674C74C3C1FE0BCD4A` |
| `android/chen_bot_v1.5.0.apk` | 29,075 B | `9AD06CCA0E8495E708DDCEE2CE12AB41C2E186D2E6572DDA94DBF7386B07A0A1` |

APK 签名：`CN=chen_bot debug`（本地调试密钥，非发布密钥），证书 SHA-256
`4a22a956c9bd746090ddb2d437730129f3559037d55112f138cd5fc1e9989c3a`。

## 4. 构建与测试结果（本次实际执行）

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx` | **0 Error / 0 Warning**，Code 63116 / RO 11180 / RW 200 / ZI 25168 |
| ARM 三配置 | `python Tools\build.py arm --profile all` | SIM/BENCH/RUN 全部链接通过，无警告 |
| 主机单元测试 | `python Tools\build.py host` | 15 组用例 + **SIM 契约检查**通过 |
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | 13 项通过 |
| 安卓构建 | `powershell -File android\build.ps1` | 通过，`aapt2` 报告 versionCode 7 / versionName 1.5.0 |
| 安卓协议向量 | `javac` + `java com.chenbot.remote.ProtocolVectorTest` | 5 条共享向量通过（与 C/Python 同源） |
| 清理后复现 | 删除历史工程后再跑以上 4 项 | 全部通过（无失效引用） |

主机侧分两个可执行文件：BENCH 行为测试与 **SIM 契约测试**（`-DCHEN_PROFILE=1`，断言无法 ARM、无法输出、运动指令被拒）。固件镜像的单元测试覆盖：帧编解码/CRC/残帧、参数范围与耦合、参数记录编解码与篡改拒绝、
安全状态机（ARM 前置、序列号、超时软故障、两段断链、急停、再使能）、底盘斜坡与换向、
堵转守卫、舵机脉冲映射、PID、速度环退化、按键窗口与消抖、48 字节状态编码、协议权限矩阵。

## 5. 三端一致性

| 项 | 固件 | 安卓 | PC |
|---|---|---|---|
| 帧格式 / CRC | `A5 5A`+`0x10`+…+CRC16-CCITT-FALSE | 同 | 同 |
| 状态载荷 | 48 B（layout 2），兼容 36 B | 兼容两种 | 兼容两种 |
| 版本应答 | 12 B（含功能位图） | 显示版本/配置/功能 | 显示版本/配置/功能 |
| 命令集 | 0x01–0x0D | 使用 0x02/0x05–0x09/0x0B | 0x02/0x03/0x04/0x0A/0x0B/0x0C/0x0D |
| 权限 | PC 只读 + 运行时参数；BLE 可 ARM/运动/舵机；本地可维护参数 | 未就绪时控件禁用 | 仅监测与受限调试 |

## 6. 硬件接口与 V3.0 对齐

引脚、复用、定时器与采样通道见 [`GPIO_MAP.md`](GPIO_MAP.md)；资源占用见 [`RESOURCE_MAP.md`](RESOURCE_MAP.md)；
接线图见 `diag_photo/wiring_v1.5.0.pdf`。本轮**没有改动任何已确认的物理接线**，
只把软件对齐到 V3.0 定版表：编码器 PB4/PB5、PB6/PB7；K1 后 PA4；K2 后 PA6；TIM2 保持不复用。

## 7. 运行配置与操作纪律

| 配置 | 用途 | 真实输出 | 急停输入 |
|---|---|---|---|
| SIM | 主机/台架算法验证 | **禁止**（`CHEN_REAL_OUTPUTS=0`） | 不监控 |
| BENCH | 单模块台架调试 | 允许（需 ARM） | 监控但不强制（台上通常未接线） |
| RUN | 整车（交付 hex） | 允许（需 ARM） | **强制**：PE2 未闭合则自锁 `FAULT_ESTOP` |

上电顺序（固件强制）：舵机先给 1500 µs → 人工再使能 → K2 → 100 ms → K1 → STBY；
断电：K1 → 100 ms → K2。台架上若未接急停，请把 **PE2 短接到 GND** 模拟"急停未按下"，
否则 RUN 固件会正确地停在 `ESTOP` 并拒绝 ARM——这是设计行为，不是故障。

只用 ST-Link 供电（没有电池）时，母线采样为 0 V，RUN 会按欠压锁存 `FAULT_POWER`；台架请接电池
或改用 BENCH 构建（`python Tools\build.py arm --profile BENCH`）。
过压门槛暂为 **17.5 V** 而不是 V3.0 的 16.8 V：分压与基准未做两点标定前误差可达数个百分点，
16.8 V 满电电池可能被读成 17.4 V，按 16.8 V 切断会在满电时误断。标定完成后应在
`board_config.h` 收紧到 16.8 V（见 `HARDWARE_TODO.md`）。

## 8. 尚未完成的实物验证（需要负责人执行）

1. 烧录 `chen_bot_v1.5.0.hex`，确认 LCD 显示 `V1.5.0`，VERSION 应答 1.5.0、配置 RUN、功能位图含 IWDG。
2. 急停：按下后电机与舵机失电、主控仍在、状态帧 `急停=触发`；旋出后必须按 PE3 才能再 ARM。
3. 再使能：未按 PE3 时 ARM 返回 `NAK 7`；按下后 ARM 成功，`动力` 闭合，转速有反馈。
4. 断链：断开 BLE 500 ms 内 PWM 归零且继电器保持；10 s 后 K1/K2 断开并锁存 `FAULT_LINK`。
5. 堵转：满占空比持续 2 s 后输出归零并报 `stall`（`stall_ms` 可观察）。
6. 电压：PA4/PA6 两点标定后误差 <2%；过压 >16.8 V 持续 50 ms 触发断电。
7. 30 min 连续运行：无复位、无热关断；`RST` 行应显示 `正常`（0）。
8. BLE/安卓：扫描、连接、状态栏六态、控件门控、遥控与舵机实际动作。

每项通过后请在 `docs/TEST_REPORT.md` 的"实物验证"表里勾选并记录日期——**AI 不会替这些项打勾**。

## 9. 规则

- **AI 不烧录、不带载、不执行实测**；所有实物结论由负责人给出。
- 不加入探针/测试固件；主机测试与协议向量属于构建资产，与被烧录镜像无关。
- 版本号、文件名、文档版本必须与 `version.h` 一致；改名时同时改交付文件与文档引用。
