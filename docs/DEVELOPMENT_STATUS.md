# 开发状态 V1.5.3M1（含历史）

> ## 最终状态（2026-12-16 15:08）：V1.5.4.4 永久废除；开发暂停；已恢复 V1.5.3
>
> 负责人实测：板卡已恢复，已烧录 **V1.5.3 成功固件**，**全部功能回归**（尤其继电器控制、舵机控制等核心成果）。  
> V1.5.4.4 首次上机启动失败（F18），经 BOOT0 进入系统 Bootloader 擦除并重烧 V1.5.3 恢复（F19）；**芯片未永久损坏，不是接线/复位/电源问题**。  
> **V1.5.4.4 版本号永久废除、永不复用；开发暂停；以下 V1.5.4.4/V1.5.4.3 增补均为历史记录，已废止，不得据此构建/烧录。**  
> 事故路径与教训：[`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md)；恢复卡：[`V1.5.3_RECOVERY_CARD.md`](V1.5.3_RECOVERY_CARD.md)；现行状态：[`CURRENT_STATE.md`](CURRENT_STATE.md)。

> **V1.5.4.4 增补（2026-12-16）**：在 `f877ba7` 的 V1.5.4.3 工作树/原分支原地开发，未新建分支/worktree/平行工程。  
> 实现提交：`53ed9e4`（主体）+ `2b8a1db`（MOTOR_DIAG 按完成拍回答）；版本 V1.5.4.4（VERSION 三段仍 1/5/4）。  
> 已完成：删除电机专属 PE2/供电无效锁存，PE2 配置化急停/未配置 NC1 兜底；当前拍 ADC+50 ms 年龄；真实时间换向；开环/编码器分离；STOP 前置/中途；PE3 活动拒绝；新 ARM 零目标/session；LCD 电机隐式点动移除/本地 STOP 优先；SAVE 预切电删除且保存入口禁用；BLE 非零电机隔离；首因 64 B 只读 `MOTOR_DIAG`；IWDG/首次真实心跳/遥测上限；同拍诊断；独立 `pc_motor_debug`。  
> 验证：host（含 APP fake BSP）、ARM 三 profile、Keil RUN 0/0、PC 40、Android 5 向量+BLE、PC 调试入口 8 项通过。**工程入口统一为 ARM MDK（`MDK-ARM\chen_bot_v_1_0.uvprojx`）；`CreateHexFile=0`，不提供 HEX；旧历史 HEX 仅旧冻结归档审计。**  
> 现场：F12/F15 仍是 V1.5.4.3 遥控使能/舵机成功；F13 电机不动根因仍未知；F14 手动 K1/输入空转；F16 未接编码器；F17 负责人听继电器吸合/释放。**V1.5.4.4 未烧录/未上电/未实物验证**。  
> 新文档：[`V1.5.4.4_RELEASE_MANIFEST.md`](V1.5.4.4_RELEASE_MANIFEST.md)、[`V1.5.4.4_FIELD_EVIDENCE.md`](V1.5.4.4_FIELD_EVIDENCE.md)、[`V1.5.4.4_SAFETY_GATES.md`](V1.5.4.4_SAFETY_GATES.md)、[`V1.5.4.4_OFFICIAL_SOURCE_TABLE.md`](V1.5.4.4_OFFICIAL_SOURCE_TABLE.md)、[`V1.5.4.4_REVIEW_DISPOSITION.md`](V1.5.4.4_REVIEW_DISPOSITION.md)。现行状态以 [`CURRENT_STATE.md`](CURRENT_STATE.md) 为准。

> **V1.5.4.3 增补（2026-12-15）**：从成功冻结源码 `0949ca7` 新建独立工作树/分支做最小电机专项。
> 已完成 BSP/驱动可观察失败、CCR preload、自由运行编码器、速度环失效处理、按轮 encoder watch、局部电机锁存、
> 请求 epoch/session、STOP/失权清队列、SIM 电机/舵机输出隔离、LCD 完整 V1.5.4.3；host（含真实 app.c + fake board）、ARM 三 profile、
> Keil、PC M1/Android M1a 软件回归通过。实物 T17/T18 及电源/电池独立测量、PWM/STBY/继电器/舵机/电机/编码器/温升仍未执行。
> **现行状态以 [`CURRENT_STATE.md`](CURRENT_STATE.md) 为准；本文以下为历史。**

> **2026-12-15 23:13 现场新增**：负责人纠正烧录路径后确认，桌面新路径 V1.5.4.3 候选上遥控使能与舵机角度控制成功（F12），**电机仍完全不动（F13）**。此前旧根目录 V1.5.4.2 工程的失败发言已撤回，不计入本候选。下一步优先回读 STATUS/FAULTS、核对 PE2 motor gate，再查 PWM/STBY/VM/TB6612；电机带载仍未放行。

本文记录 V1.5.0 这一轮按 V1.5.MD §14 的九个阶段各自做了什么、证据在哪、还剩什么。
§9 记录 2026-12-14 V1.5.3 舵机实物里程碑与成功基线冻结，§10 记录 V1.5.3M1 的 PC 维护部分，§11 记录 Android BLE/UI 初版，§12 记录 M1a 启动兼容性热修。
**当前状态以 [`CURRENT_STATE.md`](CURRENT_STATE.md) 为准**，本文只补充"怎么走到这一步"。

## 1. 阶段完成情况

| 阶段 | 任务 | 完成内容 | 证据 |
|---:|---|---|---|
| 0 | Git 同步、V1.4.2 审查、V3.0 分析 | 核对远程/本地状态；通读 V3.0 全文（701 行）；确认构建入口与依赖 | `git log`、V3.0 §0–§12 |
| 1 | 历史工程清理、硬件资源确认 | 删除 soft1/development、tools/usb2can、两套重复 docs；Keil 模板改为工程内 `Tools/template`；编码器/K1/K2 引脚落到 `board_config.h` | 清理后四类构建全部复跑通过；`docs/GPIO_MAP.md` |
| 2 | BSP、驱动、硬件功能适配 | 编码器 TIM3/TIM4、四路 ADC、继电器推断、IWDG、BMI088(SPI2)、SPI/串口保持 | `Firmware/BSP/board.c`、`Firmware/BSP/imu.c`、`Tests/test_core.c` |
| 3 | 功能锁解除、安全状态机、动力控制 | ACTUATION/ENCODER/ESTOP/RELAY/NVM 全开；再使能纪律；两段断链；堵转限时 | `features.h`、`safety.c`、单元测试 `safety_*`/`stall_guard` |
| 4 | FreeRTOS、中断、看门狗、可靠性 | 请求/应答环单一所有者、健康掩码喂狗、DWT 实时测量、异常安全化、参数 Flash 追加写 | `app.c`、`timebase.c`、`param_store.c` |
| 5 | Android、PC、LCD 集成 | APK 1.5.0（状态栏/固件身份/NAK 7）、PC 1.5.0（新字段/13 项用例）、LCD 新增 K1/K2/WDG/RST 行 | `android/`、`pc_host/`、`hmi.c` |
| 6 | 编译、软件测试、回归 | Keil 0 错 0 警；SIM/BENCH/RUN 三配置；主机 16 组；PC 13 项；安卓向量 5 条 | `docs/TEST_REPORT.md` §1–§3 |
| 7 | 接线与配电资料 | `wiring_v1.5.0`、`power_distribution_v1.5.0` 重新生成 | `diag_photo/` |
| 8 | V1.5.0 版本统一与交付 | version.h / Keil Define / LCD / APK / PC / 文件名全部 1.5.0，记录 SHA-256 | `docs/CURRENT_STATE.md` §3 |
| 9 | MD 同步与 GitHub | 文档合并为 `docs/` 一套；四个提交推送 main 与 development/v1.2 | `git log`、远程引用 |

## 2. 本轮发现并修掉的问题

| # | 问题 | 影响 | 处置 |
|---:|---|---|---|
| 1 | `features.h` 在 `profile.h` 之前被包含时 `CHEN_PROFILE` 未定义 → `CHEN_REAL_OUTPUTS` 恒 0 | **即使解锁 ACTUATION 也无法 ARM** | `features.h` 自己包含 `profile.h`；测试断言功能位图 |
| 2 | 参数保存原设计为"擦 128 KB 扇区" | 阻塞 1–2 s，500 ms 看门狗必复位 | 改为扇区 7 追加式记录（约 1 ms），扇区满时启动阶段整理 |
| 3 | 过压门槛按 V3.0 取 16.8 V | 未标定时满电电池可能被读成 17.4 V，满电误断 | 暂定 17.5 V，文档写明标定后收紧 |
| 4 | Flash 编程源缓冲是自动变量 | armcc 无法保证 32 字节对齐 | 改为文件级静态对齐数组 |
| 5 | comm/HMI 任务直接改安全状态 | V1.5 §7.2 禁止 | 请求/应答环，只有 control 任务改状态 |
| 6 | 舵机超时曾会拖累底盘心跳 | V3.0 R4 不允许 | 独立 `last_servo_ms`，超时只置 `servo_valid=false` |

## 3. 本轮明确不做的事（附理由）

| 项 | 理由 | 重新启用的条件 |
|---|---|---|
| ~~BMI088 IMU 驱动~~ | 本轮已实现（spi2 + WHO_AM_I 自检 + `MSG_IMU`），仅缺实物确认 | — |
| 速度闭环默认开启 | 轮径、最高转速、PID 增益无实测数据 | 完成 `DEBUG_GUIDE.md §4.3` 标定 |
| 电流采样 / 舵机位置反馈 | 硬件不存在 | 增加分流或 INA、换带位置反馈的舵机 |
| 重新引入 CAN | V3.0 明确删除；TIM2 仍保留不复用 | 需求变更 |

## 4. 剩余工作

全部剩余项都依赖实物，已列在 [`TEST_REPORT.md`](TEST_REPORT.md) §5（H1–H15）与
[`HARDWARE_TODO.md`](HARDWARE_TODO.md)。软件侧没有已知未完成项；
若实物验证发现问题，按 `docs/DEBUG_GUIDE.md` §5 的故障判读表定位。

## 5. 提交记录（本轮）

| 提交 | 内容 |
|---|---|
| `da1eea2` | V1.5.0 主体：功能锁、可靠性、协议、安卓、上位机、清理 |
| `ec5a278` | 过压门槛按未标定误差放宽到 17.5 V，同步哈希 |
| `051d1b1` | 参数记录静态对齐缓冲，去掉多余看门狗持有 |
| `00828ce` | 文档补充构建依赖位置 |
| 本轮后续提交 | HARDWARE_INTERFACE / DEVELOPMENT_STATUS、SIM 契约测试、安卓协议向量测试 |


## 6. V1.5.1 轮（2026-12-14）

基线：V1.5.0 @ `bfddb31`。本轮不基于临时台架工程 V1.5.0ES。

| 阶段 | 内容 | 证据 |
|---:|---|---|
| 0 | 读实机截图、定位报错：0x20 = ESTOP（PE2 断开）；K1/K2 = PA4/PA6 悬空假读数；IMU 初始化顺序错误；RST 0x12 = 烧录复位 | 本文 §2、`CURRENT_STATE.md` §2 |
| 1 | V3.2 C01：删除 PA4/PA6 回读，ADC 2 级，`RELAY_FEEDBACK=0`，STATUS 40/42 = `0xFFFF`，参数表 26→22 项、记录版本 1→2 | `features.h`、`board_config.h`、`board.c`、`snapshot.c`、`params.*`、HMI |
| 2 | IMU 初始化按厂商序列重写（两次哑读→软复位→80 ms→两次读 ID，写后回读；带宽补必置位；SPI2 内核时钟显式选择） | `Firmware/BSP/imu.c` |
| 3 | PC 成为 remote owner；按 owner 链路监督；STOP/DISARM 出队闩锁、任意来源；HMI N/A 与“系统异常”填充 | `safety.*`、`debug_service.*`、`app.c`、`hmi.c` |
| 4 | PC 上位机：有线遥控面板（ARM/DISARM/STOP/方向/速度/舵机/PING）、ACK/NAK 日志、写锁、断开/关窗自动 STOP | `pc_host/gui.py`、`serial_link.py`、`protocol.py` |
| 5 | 安卓：1.5.1 / versionCode 8；0xFFFF 显示“未装配”；去 UTF-8 BOM | `AndroidManifest.xml`、`MainActivity.java`、`BleLink.java` |
| 6 | 测试与产物：Keil 0/0、ARM 三配置、主机 16 组、PC 14 项、Java 5 向量；hex/apk/图纸重新生成 | `TEST_REPORT.md` |
| 7 | 文档与版本统一：全部到 1.5.1，旧版本产物移除 | `docs/`、`README.md` |

**本轮仍然没有做**：烧录、带载、实机遥控、30 min 连续、急停/再使能实物复核。见
`TEST_REPORT.md` §5（H1–H14）。

## 7. V1.5.2 轮（2026-12-14）

基线：V1.5.1 @ `e0fdbaa`。按台架需求放宽急停/再使能门限。

| 阶段 | 内容 | 证据 |
|---:|---|---|
| 0 | 读上位机与 LCD 截图：LCD 急停未触发/故障码正常/待机；NAK 7=当时 PE3 未确认，NAK 5=没有有效 ARM 会话；“无控制权”= owner none | `CURRENT_STATE.md` §3 |
| 1 | 固件：PE2 仅显示、不再锁存 ESTOP/不阻止 ARM；ARM 不再要求 PE3；200 ms 运动超时从第一次 MOTION 起算；PE3 只清硬故障；ARM 失败原因码区分 | `safety.*`、`app.c`、`debug_service.c` |
| 2 | PC 上位机：ARM 后 100 ms 保持会话；ACK/NAK 带命令名；状态/控制权中文化；V1.5.2 提示 | `pc_host/gui.py`、`protocol.py` |
| 3 | 安卓：1.5.2 / versionCode 9；V1.5.2 状态显示“仅显示/不拦截” | `AndroidManifest.xml`、`MainActivity.java`、`build.ps1` |
| 4 | 测试与产物：Keil 0/0、ARM 三配置、主机 17 组 + SIM、PC 15 项、Java 5 向量；hex/apk/图纸 | `TEST_REPORT.md` |
| 5 | 文档与版本统一：全部到 1.5.2，旧 1.5.1 产物移除 | `docs/`、`README.md` |
| 6 | 修复 PC 负舵机角度解码（`H` format）导致轮询线程异常、自动 STOP 和断开；断线时顶部状态清零 | `pc_host/protocol.py`、`gui.py`、`test_protocol.py` |

**本轮仍然没有做**：烧录、带载、实机遥控、30 min 连续、PE2/PE3 实物确认。见
`TEST_REPORT.md` §5（H1–H15）。

## 8. V1.5.3 轮（2026-12-14）

基线：V1.5.2 @ `370ed65`。修复 ARM 后空闲误报 0x00000008 timeout，以及 PC 的 NAK 日志前缀。

| 阶段 | 内容 | 证据 |
|---:|---|---|
| 0 | 复现截图：ARM 后出现 `故障 0x00000008 (timeout)`；事件区 NAK 被写成 ACK MOTION | `CURRENT_STATE.md` §3、截图日志 |
| 1 | 固件：200 ms 死手只在非零 MOTION 时启用，`(0,0)` 清除；版本 1.5.3 | `safety.c`、`safety.h`、`version.h`、`test_core.c` |
| 2 | PC：NAK 日志前缀修正；版本 1.5.3 | `pc_host/gui.py` |
| 3 | 安卓：versionCode 10 / versionName 1.5.3 | `AndroidManifest.xml`、`build.ps1` |
| 4 | 测试与产物：Keil 0/0 Code 63,304；主机 17 组 + SIM；PC 15 项；Java 5 向量；新 hex/apk/图纸 | `TEST_REPORT.md` |
| 5 | 文档与版本统一到 1.5.3 | `docs/`、`README.md` |

**本轮仍然没有做**：1.5.3 烧录、带载、空闲保持/非零中断实物复测、绿色按键与急停回路实测。


## 9. 2026-12-14 舵机实物验证里程碑与成功基线冻结

### 9.1 实物事件与边界

- 2026-12-14 负责人现场实测回执：**V1.5.3 PC 有线舵机角度控制子项成功**——PC 下发 SERVO 后 LD-220MG 作出
  相应动作，固件 STATUS 的指令角度与输出脉宽回传并在 PC 显示。
- 现场截图数据（本地留存，未上传公开仓库）：V1.5.3 RUN、COM10 / 115200 / 协议 0x10、远程、PC 控制权、
  动力已接通、母线 14.62 V、遥测脉宽 1760 µs、指令角度 23400 m°（+23.4°）、左右轮 0‰ / 0 rpm、
  有效帧 36029 / 错误帧 0、最大循环 120 µs、运行 1944 s、K1/K2 后电压未装配；滑块本地值 1610 µs 与
  该帧遥测不同、历史事件区曾见 code 5（均未作因果归因）。
- 边界：仅 PC 有线舵机指令响应子项；底盘/编码器/BLE 真机遥控/PC 方向/STOP/急停/断链/空闲保持/舵机全行程与
  角度精度未验收；LD-220MG 无位置反馈，回传是指令/软件计算值，非独立机械测量。
- 现场参数（`servo_slew_us`、`telemetry_ms`、实际限位等）未读取，待负责人确认；未自动烧录或读写板上 Flash。

### 9.2 备份、标签与校验

- 修改前全量备份到本机桌面 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`：3955 个文件、4,652,009,474 B，
  含 `.git`、`hard1`、`build`、PC 工具、APK、图纸、文档及未跟踪本地 zip；robocopy 0 失败。
- 逐文件 SHA-256 比对：3955 个源文件全部与备份一致，0 不匹配、0 缺失；清单
  `_BACKUP_AUDIT\SOURCE_MANIFEST.sha256`、结果 `_BACKUP_AUDIT\BACKUP_VERIFY.json`；快速恢复集
  `_SUCCESS_RESTORE`（原成功 HEX/APK/PC 工具 + `SHA256SUMS.txt` + `RESTORE_STEPS.txt`）。
- 备份时工作区仅有：`uvoptx` CRLF 行尾伪修改（无内容 diff）与未跟踪 `1.5.3back_up.zip`（239,606 B，
  SHA-256 `CCCFAFC3400D2F79FC254C39553FDD8E9D9BA4BF68E1862377980ADCF52373CB`）；两者均原样备份，未提交。
- 成功基线标签 `v1.5.3-servo-pass-20261214` → `ead9f7333b5044529f66ca8c3a083e256b4d44bf`，已推送远程；
  维护分支 `maintenance/v1.5.3m1`；远程 `main` / `development/v1.2` 保持 `ead9f73`。
- 成功文件哈希：HEX `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08`；
  APK `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681`；
  `pc_host/gui.py` `E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18`；
  `pc_host/protocol.py` `31B6101075F02F741A8A47A577195C654720CB2A8097C71CC5061850A9F80B10`。
- 环境：Windows 10.0.26200；µVision 5.24a / Arm Compiler 5.06 update 5；Python 3.14.6；JDK 17.0.21.1；Git 2.56.1。

### 9.3 维护决策与回滚

- V1.5.3 成功工作区冻结；V1.5.3M1 只在 `maintenance/v1.5.3m1` 做 PC 接收/显示延迟、度显示、必要测试与文档，
  不改固件/APK/接线/控制保护；不自动烧录、不读取/改写 Flash 参数。
- 保留原 HEX/APK 与成功 PC 工具；本阶段只交付 PC 工具，随后 §11 另交付 Android M1a 维护 APK（固件改动仍需另行说明）。
- 未完成人工复测前：不合并主线、不打正式 `v1.5.3m1` 标签、不覆盖成功产物。
- 回滚：`git worktree add <新目录> v1.5.3-servo-pass-20261214`，或使用完整备份与 `_SUCCESS_RESTORE`；
  不要在含未备份修改的工作区直接 reset/clean/checkout。任何回归立即停止替换并恢复成功版本。

## 10. 2026-12-14 V1.5.3M1 PC 维护轮（随后由 §11 扩展 Android）

### 10.1 基线、分支与提交

- 基线：成功标签 `v1.5.3-servo-pass-20261214` → `ead9f73`；备份/恢复集见 §9.2，未改动。
- 分支：`maintenance/v1.5.3m1`（从成功标签建立）；不合并 `main`/`development/v1.2`，不移动成功标签。
- 小步提交（按时间）：
  - `23613c1` 记录 V1.5.3 舵机实物验证里程碑与成功基线冻结；
  - `4a79c85` PC：舵机指令角度按度显示，区分目标角度与输出脉宽；
  - `93b16ff` PC：主动遥测连续接收与低延迟刷新（含 25 项新增/扩展 PC 测试）；
  - `ef08407` 测试：可复现的模拟延迟基准 `pc_host/bench_latency.py`；
  - 本文档所在提交为 M1 文档/交付收尾；候选标签在人工复测前为 `v1.5.3m1-candidate`，正式 `v1.5.3m1` 未建立。
- 工作区中 `uvoptx` CRLF 伪修改与未跟踪 `1.5.3back_up.zip` 继续保留、不提交；未新增 M1 HEX/APK。

### 10.2 本轮实际执行与结果

- 版本/范围：PC 工具 `V1.5.3M1`；固件/APK/协议/接线/参数未改。固件 HEX/APK 哈希与成功基线一致；
  未重建 Keil/Android、未烧录、未读取/改写板上参数。
- PC 回归：`python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v` → **40 项通过**
  （原 15 项 + 新增 25 项；约 1.5 s，Python 3.14.6）。原协议/向量测试未删改。
- 主机固件回归：`python Tools\build.py host` → 17 组 + SIM 通过（重跑；源码未改）。
- 模拟延迟（`pc_host/bench_latency.py`，虚拟 MCU/串口，40 样本/版本；**非现场**）：
  界面刷新 9.95 → 20.0 Hz；目标角度释放→UI 显示 P95 11.5 s → 68.7 ms；UI 接收→显示 P95 102.9 → 35.8 ms；
  ACK 解码 14/40 → 40/40；活动 STATUS 解码 233/703 → 701/701；后台 STATUS 查询 350 → 0；
  keepalive 最大间隔 114.3 → 115.4 ms（均无 >200 ms），重复应用 0 → 0，目标显示 29/40 → 40/40。
- 测试调参：数值刷新 40 ms 与 30 ms 各做一轮 40 样本；30 ms 的目标显示 P95 68.7 ms 优于 40 ms 的 78.4 ms，
  keepalive 无超时，故采用 30 ms；曲线仍为 100 ms。完整方法/参数假设/边界见 `TEST_REPORT.md` §7。

### 10.3 尚未完成与回滚

- **未做**：M1 现场 A/B（负责人用 V1.5.3 RUN 固件 + 原/M1 PC 安全行程对比）、实际参数读取、舵机全行程/机械中位/精度、
  整车与无线验证。M1 只能称“软件维护候选已完成”，不能称实物验证通过。
- M1 人工复测前：不合并主线、不打正式 `v1.5.3m1` 标签、不替换成功基线产物；候选标签/分支供审查。
- 回滚：关闭 M1，从成功标签或备份 `_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3 PC；`git worktree add` 或完整备份恢复；
  固件/APK 不需变。任何回归立即停止替换并恢复成功版本。
- 维护版身份：PC 标题/页脚 `V1.5.3M1`；连接后固件显示仍为 `1.5.3 · RUN`；不得伪造 M1 固件。

## 11. 2026-12-14 V1.5.3M1 Android BLE / UI 初版（M1 code 11，随后由 §12 M1a 替换）

### 11.1 反馈与定位

- 负责人反馈：PC M1 正常、延迟明显下降；但安卓 BLE 只能读状态、不能稳定操控，PC 日志长期出现“蓝牙已连接/未连接”循环；
  安卓顶部被系统/标题条遮挡。
- 源码/截图分析：
  1. 固件 BLE owner 链路按最近有效帧判断，`link_timeout_ms` 默认且最小 500 ms；旧 App 状态轮询恰为 500 ms 且无 ARM 心跳，
     轮询稍晚即 `ble_link=false` → 降级/`disarm_motion`，会话反复丢失。
  2. 截图时 PC 已 ARM 并持有控制权；固件只允许一个 owner；旧 App 只显示 `NAK code 6`，无释放/接管入口。
  3. 旧 `onPause` 清空定时器但无 `onResume` 恢复；切后台 >10 s 会 link-loss。
  4. Manifest 未去 ActionBar/标签乱码；targetSdk 35 边到边未处理 inset。
- 以上为源码/截图分析，真机确认仍由负责人完成。

### 11.2 实现与交付

- 提交 `d1d2670`：Android 状态轮询 200 ms；ARM 后 100 ms `MOTION` 心跳；方向键统一心跳；控制权提示与“释放并接管”；
  仅释放蓝牙自己的后台会话；`onResume` 恢复轮询；ARM 期间保持亮屏；ACK/NAK 命令名、0x88 静默；去 ActionBar、
  应用标签 `chen_bot 遥控`、API 30 系统栏/刘海安全区。
- 版本/产物（初版，已撤回）：Android `1.5.3M1` / versionCode **11** → `android/chen_bot_v1.5.3m1.apk`（33,171 B，
  SHA-256 `94BE652118D82AE616CB1A58844138CEBD4BAD384E676CB2FA35BA5DFCCEFCD6`）；原 APK（1.5.3/10）保留。
  **该 code 11 真机点开即退出；文件已从维护分支移除，仅在历史 tag `v1.5.3m1-candidate2` 保留。**
- 固件/HEX/协议/接线/参数/PC 工具未改；不需要重烧固件。
- 测试：Android 协议 5 条向量通过；`BleSessionPolicyTest` 通过；`build.ps1` 构建/签名/清单核对通过；
  PC 回归仍为 40 项通过，主机 17 组 + SIM 重跑通过。
- 真机 BLE/UI 的正式复测尚未执行；但负责人已反馈 code 11 启动闪退，故该构建撤回。

### 11.3 状态与回滚

- 历史候选标签：`v1.5.3m1-candidate`（`0734d9d`，PC-only）与 `v1.5.3m1-candidate2`（`89a1095`，Android code 11，启动闪退）
  保留在远程用于追溯；正式 `v1.5.3m1` 仍未建立，未合并主线；成功基线标签/备份不动。
- 回滚 PC：成功标签/备份 `_SUCCESS_RESTORE\pc_host`；回滚 Android：回装 `chen_bot_v1.5.3.apk`；固件无需变。
- 当前状态以 `CURRENT_STATE.md` 为准；README/TEST_REPORT/ANDROID/OPEN_QUESTIONS/ACCEPTANCE 同步更新。

## 12. 2026-12-14 Android M1a 启动兼容性热修

- 反馈：M1 code 11 安装后点开 App 直接退出，交互不可用。
- 定位：code 11 首次引入 API 29/30 类/方法（`android.graphics.Insets`、`WindowInsets.Type`、`WindowInsetsController`、
  `setDecorFitsSystemWindows`、`setStatusBarColor`/`setNavigationBarColor`）并覆盖 Manifest 主题；在旧机型/旧 ROM 上存在
  类校验/资源风险。该结论基于源码与真机现象，未取得 logcat。
- 修复（提交 `a56a086`）：
  - 撤回并移除 code 11 APK；移除全部上述 API 引用与 Manifest 主题覆盖。
  - 恢复平台默认主题，`requestWindowFeature(FEATURE_NO_TITLE)` 去旧标题条（try/catch）；保留正确标签 `chen_bot 遥控`。
  - 仅 Android 15+（API 35）用 API 23 已有的 `WindowInsets` getter 加顶部/底部安全区；旧版系统默认 fit。
  - 所有新 UI 调用加 try/catch；BLE 心跳/控制权/生命周期代码保留。
- 产物：Android `1.5.3M1a` / versionCode **12** → `android/chen_bot_v1.5.3m1a.apk`（33,171 B，
  SHA-256 `B1C23512FDD32EBDFBE1E9963163463A1140210CD59E16971AC5B30814E1631C`）；原 APK（1.5.3/10）保留；
  同 debug 签名，可覆盖 code 11 安装。
- 测试：协议 5 条向量、`BleSessionPolicyTest`、构建/签名/清单通过；`dexdump` 确认上述 API 29/30 引用为 0；
  PC 40 项、主机 17+SIM 不受影响。**真机启动/BLE/UI 未执行**，启动是否修复待负责人安装 M1a 确认。
- 当前候选标签：`v1.5.3m1a-candidate`（本文档所在提交）；若 M1a 仍闪退，需要手机型号/Android 版本/弹窗文字及
  `adb logcat -d -s AndroidRuntime:E`。
