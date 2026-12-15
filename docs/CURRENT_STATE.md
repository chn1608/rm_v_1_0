# 现行工程状态 · V1.5.4 电机专项开发中（冻结舵机基线 V1.5.3M1 / Android M1a）

更新：2026-12-15　｜　唯一现行状态文档：本文与其他文档冲突时，以本文为准。
前序成功基线：`v1.5.3-servo-pass-20261214`（`ead9f7333b5044529f66ca8c3a083e256b4d44bf`，不移动）；
舵机控制正式冻结标签：`servo-release-20261215`（解引用 `0949ca7`）；电机开发分支：`motor/v1.5.4`。
配套：[`HARDWARE_INTERFACE.md`](HARDWARE_INTERFACE.md)、[`PROTOCOL.md`](PROTOCOL.md)、[`TEST_REPORT.md`](TEST_REPORT.md)、[`DEBUG_GUIDE.md`](DEBUG_GUIDE.md)、[`PC_HOST.md`](PC_HOST.md)、[`ANDROID.md`](ANDROID.md)。

## 0. 2026-12-15 舵机控制正式冻结（当前结论）

- **现场报告**：负责人已明确报告：2026-12-14 V1.5.3 完成舵机实物角度控制；此后经两轮本地迭代，**PC 上位机有线控制**与
  **Android 上位机 BLE 远程遥控舵机**均成功实现（2026-12-15 任务书）。现场报告未附带独立手机/PC 日志或视频；
  不据此声称实际角度精度、位置反馈、整车安全或电机验证。
- **冻结组合**：固件 `V1.5.3`（`version.h` / Keil define；HEX `A9B82E...6E3A08`）；PC `V1.5.3M1`
  （`pc_host/gui.py` 哈希 `388E54...3340B1A`）；Android `V1.5.3M1a`（code 12，APK 哈希 `B1C235...E1631C`）。
  原 Android 1.5.3/code 10 APK（`48EEDA...986681`）保留回退；M1 code 11 因启动闪退已撤回。
- **冻结提交 / 标签**：源码 `0949ca7`（annotated tag `servo-release-20261215`，tag 对象 `7c17c0e`，解引用 `0949ca7`）；
  冻结记录文档提交 `6511747` 在本 tag 之后，不改变成功源码/产物。远程 `main` 与 `maintenance/v1.5.3m1` 当前均指向
  **`6511747`**；`development/v1.2` 保持 `ead9f73`；旧 tag `v1.5.3-servo-pass-20261214` 未移动。
- **本地完整归档**：`rm_v_1_0_V1.5.3M1_SERVO_RELEASE_20261215.zip`（4,425,899,653 B，SHA-256
  `FB2C584B6BB28567336303788641339E8372ECFA8E7CB3850565028776FFB123`；4206 文件，含 `.git`、`hard1/`、`build/`、
  原始 HEX/APK、`1.5.3back_up.zip` 与参考文件）。归档目录与 Git bundle 在负责人本机，不入公开仓库；绝对路径与解压验证见
  `TEST_REPORT.md` §9 与交付报告。Git bundle 已 `verify`/克隆验证；解压后 4204 文件哈希全匹配、Keil 重建 0/0 且 HEX 字节一致、
  主机/PC/Android 构建验证见 §9。
- **边界**：冻结只覆盖舵机上位机有线控制与远程 BLE 控制的成功组合；**不是**整车安全验收、全部中期考核完成或电机成功。
  板载镜像与 HEX、手机已安装 APK 与本地 APK 的一致性无法由软件独立证明（依赖负责人现场报告）；后续 V1.5.4 需按 V3.2
  重新完成电机联动与安全核验。
- **下一步**：从冻结基线创建 `motor/v1.5.4`；V1.5.4 为电机专项基础审查与更新版，之后按 V1.5.4.1、V1.5.4.2……迭代，
  不提前宣称迭代成功。

## 0.1 V1.5.4 电机专项基础更新（2026-12-15，进行中，未合并）

- **分支/版本**：`motor/v1.5.4` 已推送远程；固件 `1.5.4`；PC `V1.5.4`；Android `1.5.4` / code 13。
  冻结基线 tag/源码/归档未移动；V1.5.4 未合并 `main`，也尚未完成现场/台架验证。
  已推送提交：`2f72494`（固件/测试/HEX）、`e48b52c`（PC）、`6d3e6cd`（Android/APK）、`75516ee`（审计/文档/图纸/V3.2）；
  后续文档提交见 `git log`。
- **已完成（代码/构建/主机测试层面）**：
  - 安全：RUN/BENCH 恢复 PE2 急停联锁；上电/复位、硬故障、长断链/重连、急停释放后必须 PE3；普通 STOP/软故障可直接 ARM；
    活动态 PE3 拒绝；当前周期电压 fail-closed；`motion_timeout` 参数接入；PE2/PE3/电压/活动态用例在 BENCH/RUN 主机测试通过。
  - 控制链：请求带 session/epoch/rx_ms；STOP/故障/失权清队列并增 epoch；旧请求 NAK；每 tick 最多 8 条；
    本地 STOP 任意 owner、out-of-band；本地按键不向 BLE 回复；故障/失权同周期禁止输出；ARM 清斜坡/PID；先 STBY 低后清零。
  - 电机：按轮反馈堵转（200‰、200 ms 宽限、默认 2000 ms）＋共享高占空预算（700‰/10 s/5000 ms）；低占空监控；
    编码器无效/零速可触发；`stall_ms` 上限 2000、`reversal_ticks` 下限 1；闭环默认关闭、反馈失效停机报错；
    自由运行编码器计数、TIM3/4 CKD=DIV4 + 滤波 15（≈4.27 µs，按 RM 计算，待台架）；NVM load 回写/脏槽/满扇区启动压缩；
    参数运行时/停机重配；`PARAM_SAVE` 不再预切动力。
  - 诊断：`MOTOR_DIAG 0x0F→0x8F`（64B layout1）与 `BUILD_INFO 0x12→0x92`（16B layout1）；feature bit13/14（RUN 预期 `0x007F37`）；
    STATUS 48B/36B 与 VERSION 12B 不变；PC/Android 已适配并保留旧固件兼容。
  - 测试/构建：host BENCH+RUN+SIM 通过；ARM 三 profile 0 警告；Keil RUN 0 Error/0 Warning（Code=68220 RO=10928 RW=180 ZI=25540）；
    PC 72 项通过；Android 构建/7 向量/ProtocolV154Test/BLE 策略通过；APK 与哈希见 `TEST_REPORT.md` §10。
- **明确未完成/未验证**：
  - 电机实物：K1/K2/VM/VCC/STBY、20 kHz 波形、方向、开环多档、堵转/断链/超时、编码器计数/RPM、闭环、温升/电流、30 min 全部未做；
    V3.2 §10.4 G1–G5、§12.1 A-01–A-04 未关闭。
  - 硬件阻断：PB5=CAN2_RX 与左编码器 E1B、PB4 与 LCD MISO、PB6/PB7 连接器、PC13–15 供电/BLE 供电、编码器输出类型均待无动力确认；
    确认前不电机带载。
  - 软件缺口：无 fake-BSP/FreeRTOS 的 APP 控制链集成测试；ADC/IMU 阻塞、MSP 栈高水位、IWDG/WFI 异常路径、伺服三参数/
    `arm_require_local` 语义、NVM 故障注入等留待 V1.5.4.1；远端 STOP 仍“收到即 ACK、下一拍执行”。
  - 现场：无独立手机/PC 日志/视频、无电机/台架证据、无评分结论；官方中期截止 2026-12-20 23:59。
- **详细审计/决策/阻断**：见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md)。

## 1. 一句话状态

> **历史记录提示**：§1–§8 主要记录 V1.5.3M1/M1a 冻结时的状态与证据；V1.5.4 当前状态、策略与未验项以 §0.1 与
> [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) 为准。下文“PE2 仅显示/无需 PE3”是 V1.5.3 台架策略，
> **V1.5.4 已恢复 PE2 联锁与 PE3 再使能**，不得再当作现行安全设计。

**V1.5.3M1 / Android M1a 是已冻结的舵机控制基线**（原为 PC 上位机 + Android 蓝牙/UI 的维护候选版）：在已通过舵机实物验证的 V1.5.3 成功基线上，
PC 侧优化接收/显示延迟与度显示；Android 侧修复 BLE 会话被 500 ms 链路监督反复打断、控制权冲突无提示，以及顶部被系统/标题条遮挡。
**M1 的 Android code 11 在真机点开即退出，已撤回；M1a（code 12）是移除 API 29/30 类引用与主题覆盖后的启动兼容性重建。**
**固件、HEX、协议、接线、参数、控制与保护均未改变；不需要重新烧录固件。** PC 工具已是 M1；Android 需安装新 M1a APK
（`chen_bot_v1.5.3m1a.apk`，versionCode 12）；原成功版 `chen_bot_v1.5.3.apk` 保留可回退。

- **2026-12-14 实物里程碑**：负责人实测确认 PC 有线舵机角度控制子项成功（见 §1.1、`TEST_REPORT.md` §5.1）。
- 沿用 V1.5.3 台架策略：**PE2 急停仅显示、不锁存 `FAULT_ESTOP`、不阻止 ARM**；**PE3 不再是 ARM 前提**，只用于清除硬故障；
  **200 ms 运动死手只在非零运动指令期间运行**，收到 `(0,0)` 清除，空闲不 timeout。
- 冻结前测试：PC 软件回归/模拟延迟通过；Android M1a 构建、协议向量、BLE 策略测试、签名/API 引用核对通过；
  **PC M1 现场 A/B 与 Android 真机 BLE/UI 的独立日志未提供**；负责人已报告现场成功（见 §0）。
- 成功基线不移动；原 `chen_bot_v1.5.3.hex`/`chen_bot_v1.5.3.apk` 保留。PC 标题 `V1.5.3M1`、安卓 versionName `1.5.3M1a`；
  连接后顶部仍诚实显示固件 `1.5.3 · RUN`。
- **M1a 实现**：已移除 Android API 29/30 类/方法引用（`Insets`、`WindowInsets.Type`、`WindowInsetsController`、
  `setDecorFitsSystemWindows`、状态栏/导航栏颜色设置）及 Manifest 主题覆盖；恢复平台默认主题 + `requestWindowFeature` 去旧标题条；
  仅 Android 15+ 用旧版 `WindowInsets` getter 加安全区。**负责人现场报告已成功；独立真机日志仍未提供**（见 §0）。
- 标签：`servo-release-20261215` 为正式冻结；`v1.5.3m1a-candidate` 为同提交候选；`v1.5.3m1-candidate2` 的
  Android code 11 启动闪退已撤回；更早 `v1.5.3m1-candidate` 为 PC-only 候选。正式 `v1.5.3m1` 标签未建立。

> V1.5.3M1 仍属台架放宽版；V1.5.4 已恢复急停/再使能策略，但尚未经实车验证。

## 1.1 已完成实物里程碑（2026-12-14）

- 负责人现场实测并回执：**V1.5.3 PC 有线舵机角度控制子项成功**。PC 下发 SERVO 后 LD-220MG 作出相应动作，
  固件 STATUS 回传指令角度与输出脉宽并在 PC 显示。
- 现场截图数据（本地留存，未上传）：V1.5.3 RUN、COM10 / 115200 / 协议 0x10、远程、PC 控制权、动力已接通、
  母线 14.62 V、遥测脉宽 1760 µs、指令角度 23400 m°（+23.4°）、左右轮 0‰ / 0 rpm、有效帧 36029 / 错误帧 0、
  最大循环 120 µs、运行 1944 s、K1/K2 后电压未装配；滑块本地值 1610 µs 与该帧遥测不同，历史事件区曾见 code 5。
  截图只能证明当时显示状态，不能据此断言历史 NAK 已消失或滑块差异的唯一原因。
- **边界**：本次只证明 PC 有线舵机指令响应与回传显示；**BLE 真机遥控仍未验收**（旧 App 的 BLE 控制缺陷即本轮的修复对象，
  修复后仍需负责人真机复测）；底盘电机、编码器、PC 方向/STOP、急停/PE3、断链、空闲保持、舵机全行程/机械中位/角度精度/负载均未验收。
  LD-220MG 无位置反馈，回传不是独立机械测量。
- 成功基线：`ead9f73` / 标签 `v1.5.3-servo-pass-20261214`（已推送）；本机完整备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（本地，不入库，含 `_SUCCESS_RESTORE`）。完整证据见 `TEST_REPORT.md` §5.1。
- 现场参数 `servo_slew_us`、`telemetry_ms`、`link_timeout_ms`、限位等未读取，**待负责人确认**；未自动烧录/读取/改写 Flash。

## 2. 版本与交付物

| 项目 | 版本 | 产物 |
|---|---|---|
| 维护版本 | `V1.5.3M1`（候选） | PC 工具 + Android M1a APK |
| PC 工具 | `V1.5.3M1` | `pc_host/gui.py`（标题 `chen_bot V1.5.3M1 上位机`） |
| 固件 | `1.5.3`（未修改） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` |
| Android 成功基线（保留） | `1.5.3` / code 10 | `android/chen_bot_v1.5.3.apk` |
| Android M1a 维护 | `1.5.3M1a` / code 12 | `android/chen_bot_v1.5.3m1a.apk` |
| 协议 | `0x10`（未修改） | `docs/PROTOCOL.md` |
| 接线图 / 配电图 | `V1.5.3`（硬件与 M1 相同） | `diag_photo/wiring_v1.5.3.*`、`power_distribution_v1.5.3.*` |
| 成功基线 | `v1.5.3-servo-pass-20261214` | `ead9f73`；备份目录 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207` |

**身份**：PC 工具 `V1.5.3M1`；Android `1.5.3M1a`；固件仍是已验证的 `1.5.3`。M1/M1a 不改固件版本字符串、不新建 M1 HEX；
原 APK（1.5.3/code 10）保留，新 M1a APK 用同一 debug 签名（可直接覆盖安装）。PC 连接后的固件版本来自板载 `VERSION`，
仍为 `1.5.3 RUN`。

## 2.1 V1.5.3M1 / M1a 维护范围与交付状态

- **PC**：接收调度、最新快照/事件分离、有界队列、30 ms 数值 + 100 ms 曲线、度显示、目标/输出标签、回归与模拟延迟基准。
- **Android**：BLE 状态轮询 500→200 ms、ARM 后 100 ms `MOTION` 心跳、统一方向心跳、控制权提示/“释放并接管”、
  离开前台只释放蓝牙自己的会话、ACK/NAK 命令名；M1a 用 `requestWindowFeature` 去旧标题条、修正乱码标签、
  仅 Android 15+ 用旧版 `WindowInsets` 加安全区，并移除 M1 code 11 的 API 29/30 引用与主题覆盖。
- **不改**：固件源码、HEX、协议帧、GPIO、接线、舵机 PWM/斜坡/限位、继电器时序、电量/运动/链路保护、BLE AT/GATT 流程、
  PC 工具、原成功 APK；未自动烧录/读/写 Flash。
- **PC 测试**：40 项通过（原 15 项协议/向量 + 新增 25 项显示/接收/UI）；主机 17 组 + SIM 重跑通过。
- **Android 测试**：协议 5 条向量通过；BLE 策略 JVM 测试通过；M1a 构建、签名、清单标签/版本及 API 引用审计通过；
  **未上真机**；M1 code 11 已确认启动闪退并撤回。
- **PC 性能（模拟）**：同一虚拟场景 V1.5.3 → M1：目标显示 P95 约 11.5 s → 68.7 ms；UI 接收→显示 102.9 → 35.8 ms；
  刷新 9.95 → 20.0 Hz；详见 `TEST_REPORT.md` §7（**非实物**）。
- **Android 根因/修复**：旧 App 的 500 ms 轮询恰好落在固件 500 ms 链路监督边界，且无 ARM 心跳 → 会话反复被 disarm；
  旧 UI 无 NoActionBar、标签乱码、targetSdk 35 边到边无 inset → 顶部被系统条遮挡；M1 code 11 的 API 29/30 引用/主题覆盖又导致启动闪退。
  修复见 §4.1 与 `ANDROID.md`。
- **冻结后待补证**：负责人已报告 PC 有线与 Android BLE 远程舵机控制成功（§0）；独立现场 A/B 记录、手机/PC 日志、实际角度精度、
  顶部布局截图等未提供，留待 V1.5.4 前/期间补充；不再以“未合并主线/候选”描述冻结状态。电机专项从 `motor/v1.5.4` 开始。

## 3. 报错码与“看不懂的状态词”（对截图）

| 上位机/安卓字样或现象 | 含义 | V1.5.3 / M1 处理 |
|---|---|---|
| `NAK：reenable (code 7)` | 硬故障锁存，需要 PE3 清除（旧固件也用于 ARM 前置） | V1.5.3 普通 ARM 不再需要 PE3；仅硬故障锁存时返回 7，按 PE3 清除 |
| `NAK：not-armed (code 5)` | 没有有效 ARM 会话，MOTION/SERVO 被拒 | ARM 后空闲/零运动不会因 200 ms 掉线；code 5 表示会话已因 STOP/断链/硬故障结束。M1 仍如实显示 NAK |
| `NAK：state (code 6)` | 当前状态不允许（例如 PC/本地已占用控制权） | 安卓 M1a 显示控制权并在 ARM 时提供“释放并接管”；PC M1 仍按固件规则显示 NAK |
| 蓝牙能读状态但不能操控/PC 日志反复“蓝牙已连接/未连接” | 旧 App 500 ms 轮询+无心跳，落在 500 ms `ble_link` 监督边界，反复 disarm；也可能同时存在 PC owner 占用 | 安卓 M1a：200 ms 轮询 + 100 ms 心跳；PC owner 时 ARM 提供 DISARM 后接管；PC 日志应稳定（App 在前台时） |
| 安卓顶部被系统条/标题条遮挡 | 旧 App 无 NoActionBar，标签乱码；targetSdk 35 强制边到边 | 安卓 M1a：默认主题 + requestWindowFeature 去旧标题条、正确标签；Android 15+ 用旧版 WindowInsets 加安全区；旧版默认 fit |
| 历史事件区曾见 `code 5` | 至少一次 MOTION/SERVO 在会话已结束时被拒；截图不能证明历史 NAK 已完全消失 | M1 保留真实 NAK 日志；重新 ARM 后再操作。现场复测时保存完整事件日志确认 |
| 滑块本地 `1610 µs` 与遥测 `1760 µs` 不同 | 滑块数字是**尚未发送的本地目标**，只在释放鼠标时发送 SERVO；遥测来自最近 STATUS | PC M1 已把滑块标为“目标脉宽（松开发送）”，并区分“舵机指令角度 (°)”与“舵机输出脉宽 (µs，软件计算)” |
| `错误: 'H' format requires 0 <= number <= 65535` | 旧 PC 把有符号舵机角度（<1500 µs 为负）按无符号打包 | 已在 V1.5.3 PC 修复；M1 保留 |
| 旧 `ACK：命令已执行`（无命令名） | 1.5.1 PC 未记录命令 | V1.5.3 起带命令名；安卓 M1a 也映射 ACK/NAK 到命令名 |
| `系统状态 standby` / `控制权 none` | 未 ARM 的待机状态，当前没有控制端拥有权限 | 显示为 `待机` / `无控制权`；ARM 成功后 control owner 变为 `PC`/`BLE`/`本地` |
| `动力断开` / `动力已接通` | K1/K2 是否闭合；不是急停故障 | 按 ARM 会话和电源请求显示；软故障可能保留动力 |
| `急停正常（仅显示）` | PE2 急停触点闭合/断开只是显示 | V1.5.3 不再因 PE2 产生 `FAULT_ESTOP` 或阻止 ARM；硬件 NC1 仍可能切线圈 |

**`没有控制权`**：`owner = none`，没有控制端拥有 ARM 会话。ARM 成功后 owner 变为 `pc` / `ble` / `local`，才可 MOTION/SERVO。
PC 与安卓同一时刻只能一个 owner；切端前先 STOP/DISARM，或使用安卓的“释放并接管”。

**为什么 ARM 后会出现 0x00000008 timeout**：1.5.1 在 ARM 时开始 200 ms 计时；1.5.2 改为第一次 MOTION 后开始，
但 PC 的 `MOTION(0,0)` keepalive 也算一次。GUI/串口停顿 >200 ms 就会超时。V1.5.3 改为只有非零运动指令才启用死手，
收到 `(0,0)` 清除；空闲会话不再退出，同时保留“非零运动中断 200 ms 就停”的保护。

## 4. 改动

### 4.1 Android BLE / UI（V1.5.3M1 → M1a，2026-12-14）

- 固件按最近有效应用帧判断 BLE owner 链路（`link_timeout_ms` 默认且最小 500 ms）。旧 App 状态轮询恰为 500 ms 且无 ARM 心跳，
  导致 `ble_link` 在边界抖动、固件降级并 disarm，会话反复丢失。M1：状态轮询 200 ms；ARM ACK 后 100 ms `MOTION` 心跳；
  方向键由同一心跳驱动；`BleSessionPolicy` + JVM 测试锁定时序。
- 控制权：遥测显示 owner/提示；PC/本地占用时按 ARM 弹“释放并接管”（DISARM→等待 STANDBY→ARM）；同一时刻只能一个 owner。
- 生命周期：离开前台只释放蓝牙自己拥有的会话并停轮询；监视 PC/本地时不发 DISARM；回前台恢复 VERSION/STATUS 轮询；
  ARM 期间保持亮屏，避免息屏 pause。
- 协议处理：ACK/NAK 映射序号到命令名，`MOTION_REPLY(0x88)` 静默；NAK 显示控制权原因；未改协议格式。
- UI（M1 code 11）：Manifest 去 ActionBar、标签修正为 `chen_bot 遥控`；API 30+ 用 `WindowInsets.Type`/`WindowInsetsController` 显式边到边。
  **该构建真机启动即退出**：引用 API 29/30 类/方法且改动主题，旧机型/旧 ROM 上不可靠；已由 M1a 替换。
- UI（M1a，当前）：恢复平台默认主题并用 `requestWindowFeature(Window.FEATURE_NO_TITLE)` 去旧标题条（try/catch）；
  不再引用任何 API 29/30 类/方法；仅 Android 15+（系统强制边到边）用 API 23 已有的 `WindowInsets` getter 给 ScrollView 加顶部/底部安全区，
  旧版维持系统默认 fit；所有新 UI 调用带异常保护。标签仍为 `chen_bot 遥控`。
- 版本：M1a `1.5.3M1a` / versionCode 12；APK `chen_bot_v1.5.3m1a.apk`，同 debug 签名覆盖旧版；原 `chen_bot_v1.5.3.apk` 保留。
  M1 code 11 APK（`chen_bot_v1.5.3m1.apk`）已从维护分支移除，仅在历史候选 tag 中保留。
- 未改固件/HEX/GATT/AT/协议/PC 工具；未自动安装或操作真机。

### 4.2 PC（V1.5.3M1，2026-12-14）

- `pc_host/gui.py`：后台连续读取；每次读到的数据交唯一 `Decoder`（真实单调时间毫秒）；同批次所有帧全部处理，
  不再在收到 STATUS 后 break 丢弃后续 ACK/NAK/VERSION/HEALTH。
- 主动遥测优先：正常 50 ms 主动 STATUS 流下不发送 STATUS 查询；无主动流 200 ms 后才用 200 ms 间隔回退查询；
  主动流静默 1.5 s 切回退，恢复后自动停止查询。命令/查询共用线程安全序号源并跳过 0。
- 遥测最新快照与事件分离：UI 只显示最新 STATUS；故障、状态/控制权、链路、急停、BLE、ACK/NAK、VERSION/警告单独入有界队列（2048）；
  每 tick 最多处理 256 条/8 ms。断线/重连清空旧会话快照与事件。
- 数值刷新 30 ms、曲线 100 ms；字段“舵机指令角度 (°)”与“舵机输出脉宽 (µs，软件计算)”；滑块“目标脉宽（松开发送）”；
  `23400 m° → +23.4°` 等显示；缺失 `--`。原始/CSV `servo_mdeg` 仍为毫度。
- 新增 `test_gui_rx.py`（14 项）与 `test_m1_receive.py`（11 项）；PC 合计 40 项通过；`bench_latency.py` 为可复现模拟基准。
- **PC 侧**：固件、HEX、协议、接线、参数与控制/保护全部未改。

### 4.3 V1.5.3（成功基线，沿用）

- `safety_step()`：删除急停锁存；`in.estop` 仅用于显示。
- `safety_arm()`：删除 PE2/PE3 前置门限；ARM 真空闲不超时。
- `motion_timeout_armed` 仅在非零 MOTION 置位，`(0,0)`/ARM 清零。
- 200 ms 运动死手、300 ms 舵机超时、500 ms/10 s 链路监督、堵转/电压/看门狗、硬故障 PE3 清除保留。
- PC 负角度解码、NAK 前缀、固件版本显示等修复保留；详见历史提交与 `TEST_REPORT.md` §5。

## 5. 仍然保留的保护

| 保护 | 状态 |
|---|---|
| 上电无动力（K1/K2 断开、STBY 低、PWM 0） | 保留 |
| ARM 会话、控制权互斥、session 递增 | 保留 |
| MOTION 200 ms 死手（仅非零运动指令期间） | 保留 |
| SERVO 300 ms 超时、保持脉宽 | 保留 |
| 500 ms / 10 s 两段断链监督（按 owner 链路） | 保留 |
| 电压窗口（PC4 母线） | 保留 |
| 堵转限时、编码器监视、IWDG | 保留 |
| 硬故障锁存与 PE3 清除 | 保留 |
| 急停 PE2 软件联锁 | **V1.5.3 取消（仍显示）** |
| PE3 作为 ARM 前置条件 | **V1.5.3 取消（仅硬故障清除）** |

## 6. 构建与测试结果

**V1.5.3 成功基线记录（未在 M1 重建；HEX 哈希已核对不变）**：
Keil 0 Error/0 Warning、Code 63,304 / RO 10,896 / RW 164 / ZI 25,140；ARM SIM/BENCH/RUN 通过；
主机 17 组 + SIM 通过；APK versionCode 10 / 1.5.3；原 PC 协议 15 项通过；安卓向量 5 条通过。

**V1.5.3M1 本轮实际执行**：

| 项目 | 命令 | 结果 |
|---|---|---|
| PC 全量回归 | `python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v` | **40 项通过**（原 15 + 新增 25；约 1.5 s） |
| 主机固件回归 | `python Tools\build.py host` | 17 组 + SIM 通过（固件源码未改，重跑） |
| 固件 HEX 完整性 | SHA-256 核对 | `A9B82E...6E3A08`，与成功基线一致；**未重建 Keil/HEX** |
| Android APK 构建 | `cd android; powershell -ExecutionPolicy Bypass -File .\build.ps1` | 成功；输出 `chen_bot_v1.5.3m1a.apk`（33,171 B / code 12 / 1.5.3M1a）；签名校验通过 |
| Android 协议向量 | `ProtocolVectorTest pc_host\vectors.txt` | **5 条通过** |
| Android BLE 策略 | `BleSessionPolicyTest` | **通过**（500 ms 窗口、200 ms 轮询、100 ms 心跳、owner 判定） |
| APK 清单/兼容性核对 | `aapt2 dump badging/xmltree`、`dexdump` | 包名 `com.chenbot.remote`、code 12、1.5.3M1a、label `chen_bot 遥控`；manifest 无自定义主题；dex 中 `WindowInsetsController`/`WindowInsets$Type`/`android/graphics/Insets`/`setDecorFitsSystemWindows`/`setStatusBarColor` 引用均为 0 |
| 真机启动/BLE/UI | 负责人 | 独立日志**未提供**；负责人已报告 M1a 后续可用于 BLE 远程舵机控制；M1 code 11 已确认真机启动闪退并撤回 |
| PC 模拟延迟 | `bench_latency.py` | 40 样本/版本；详见 `TEST_REPORT.md` §7（**虚拟 MCU，非实物**） |

模拟对比摘要（同一场景、各 40 样本；基线与 M1 分别为 V1.5.3 PC 与 M1）：
UI 刷新 9.95 Hz → 20.0 Hz；目标角度释放→UI 显示 P95 11.5 s → 68.7 ms；UI 接收→显示 P95 102.9 ms → 35.8 ms；
ACK 解码 14/40 → 40/40；目标显示 29/40 → 40/40；活动状态解码 233/703 → 701/701；STATUS 查询 350 → 0；
keepalive 最大间隔 114.3 ms → 115.4 ms，>200 ms 次数均为 0；重复应用 0 → 0。完整定义见 `TEST_REPORT.md` §7。

## 7. 交付产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1_0/MDK-ARM/chen_bot_v1.5.3.hex`（未改） | 209,220 B | `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| `android/chen_bot_v1.5.3.apk`（成功基线，保留） | 29,075 B | `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681` |
| `android/chen_bot_v1.5.3m1a.apk`（M1a 维护，code 12/1.5.3M1a） | 33,171 B | `B1C23512FDD32EBDFBE1E9963163463A1140210CD59E16971AC5B30814E1631C` |
| `pc_host/gui.py` V1.5.3 成功版 | 33,588 B | `E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18` |
| `pc_host/gui.py` M1 | 46,781 B | `388E54B95E372A2D960293D27BE9159DA38ED53385D88E98D0A97104B3340B1A` |
| `pc_host/protocol.py`（未改） | 9,323 B | `31B6101075F02F741A8A47A577195C654720CB2A8097C71CC5061850A9F80B10` |
| `pc_host/serial_link.py`（未改） | 1,386 B | `499037E4A81F7BC524F35D724A766403831DC89455CB095255520C64AE0058DC` |

M1 新增/变更文件见维护分支历史：PC 侧 `test_gui_rx.py`、`test_m1_receive.py`、`bench_latency.py`、`gui.py`、
`android/src/.../BleSessionPolicy.java`、`android/test/.../BleSessionPolicyTest.java`、`chen_bot_v1.5.3m1a.apk` 等。
完整成功备份及恢复集：本机桌面 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（本地，不入库；`_SUCCESS_RESTORE` 含原 HEX/APK/PC 工具）。
新 APK 与旧 APK 同 debug 证书（SHA-256 `4a22a956...e9989c3a`），可直接覆盖安装。

## 8. 使用方式（当前接线不变）

1. 固件已是 V1.5.3 时**不需要重烧**；若板子不是 1.5.3，烧 `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex`，LCD 应为 `V1.5.3`。
2. **PC M1**：关闭所有旧 V1.5.3 上位机窗口，运行维护分支 `pc_host\gui.py`。标题应为 `chen_bot V1.5.3M1 上位机`；
   连接后顶部固件行显示 `固件 1.5.3 · RUN`。COM 口、115200 8N1、PA9/PA10 不变。
3. **Android M1a**：安装 `android\chen_bot_v1.5.3m1a.apk`（覆盖旧版，同签名）；应用标签 `chen_bot 遥控`，版本 1.5.3M1a/12。
   旧标题条已通过 requestWindowFeature 去掉；Android 15+ 顶部内容由旧版 WindowInsets 安全区下移。**先确认 App 能正常启动**。
4. 控制权：同一时刻只有一个 owner。PC 或本地占用时，安卓遥测显示“控制权在 PC/本地”，按 ARM 可弹窗“释放并接管”
   （先 DISARM，再 ARM）；也可在任意端先 DISARM。PC 占用时蓝牙不能直接控制，这是固件策略，不是丢包。
5. 安卓 BLE：状态轮询 200 ms；ARM 后每 100 ms 发 `MOTION`（方向/0,0）；松开归零；离开前台时若蓝牙拥有会话会 DISARM，
   监视 PC/本地时不会误断；回前台恢复轮询。PC 日志中的 BLE 连接状态在 App 前台应稳定；App 切后台后断开是预期。
6. 舵机：PC 滑块显示“目标脉宽”（本地未发送值，松开才发 SERVO）；指标区“舵机指令角度 (°)”来自目标角度，
   “舵机输出脉宽 (µs，软件计算)”来自斜坡后的软件输出，短时不同属正常。数值刷新 30 ms，曲线 100 ms。
7. 正常主动遥测下 PC 不轮询 STATUS；无主动流时自动回退低频查询。断线/重连会清空旧快照与旧事件，不会自动恢复旧会话动作。
8. STOP/DISARM、关闭 PC 窗口时发 STOP；安卓退出/切后台只释放自己的会话；断链仍按 500 ms/10 s 两段处理；硬故障按 PE3 清除。
9. **回滚**：PC 从成功基线标签 `v1.5.3-servo-pass-20261214` 或备份 `_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3 上位机；
   Android 回装 `android\chen_bot_v1.5.3.apk`（1.5.3/10）。**固件/HEX 不需要变**。不要在含未备份修改的工作区执行 reset/clean/checkout。

## 9. 仍需验证（含 M1 现场 A/B 与安卓真机）

1. **PC M1 现场 A/B**：负责人用同一台 V1.5.3 RUN 板、同一安全行程，分别运行原 V1.5.3 与 M1 上位机，
   对比舵机正/负/零角度动作、遥测刷新、STOP、是否出现 timeout/NAK；M1 目前只有软件模拟延迟与回归结果。
2. **Android M1a 现场报告与补证**：负责人已报告 M1a 后续可启动并完成 BLE 远程舵机控制；独立启动/BLE/PC 日志未提供。仍建议补记：
   PC 日志 BLE 是否稳定、控制权接管、切后台、顶部安全区、手机型号/Android 版本；若再闪退请提供 logcat。
3. PC 已显示 V1.5.3 RUN（2026-12-14）；LCD 版本、VERSION 应答 1/5/3、功能位 bit3（relay）= 0 的完整独立核对仍待做。
4. PE2 断开时 LCD/PC 只显示急停触发、ARM 仍成功；PE3 不按也能 ARM、硬故障锁存后按 PE3 能清除。
5. ARM 后受控空闲、发过 `(0,0)` 或松开方向超过 200 ms 仍保持；只有非零运动中断才报 0x8。
6. PC 拔线：500 ms 停运动、10 s 断电锁存；BLE 断链两段回归。
7. IMU 读数、电压窗口、堵转、编码器、30 min 连续运行。
8. 急停 NC1 硬件切断；底盘电机/编码器、PC 方向/STOP、舵机全行程/机械中位/角度精度/负载特性。
9. 现场实际 `servo_slew_us`、`telemetry_ms`、`link_timeout_ms`、限位等参数仍未读取，待负责人确认。

## 10. 规则

- AI 不烧录、不带载、不伪造测试结果；现场 M1/Android 复测与烧录由负责人完成。
- 2026-12-14 舵机实物成功只覆盖 PC 有线舵机指令响应子项；不得外推为无线对频、底盘、全行程精度或整车安全验收。
- 前序成功基线 `v1.5.3-servo-pass-20261214` 不移动；舵机冻结 tag `servo-release-20261215`（`0949ca7`）不移动；
  `main`/`maintenance/v1.5.3m1` 已同步到冻结提交；电机开发在 `motor/v1.5.4`；正式 `v1.5.3m1` 标签未建立。
- 备份与回滚：本机桌面 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`（含 `.git`、`_SUCCESS_RESTORE`、`BACKUP_MANIFEST.txt`）。
- 版本身份：PC 工具 `V1.5.3M1`、Android `V1.5.3M1a`；固件 `1.5.3`；原 APK 1.5.3/10 保留，新 M1a APK 1.5.3M1a/12；不得修改固件版本来伪造 M1 重编译。
- V1.5.3 的急停/再使能放宽只针对台架；上实车前重新评估。
