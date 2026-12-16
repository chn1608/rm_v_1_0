# 现行工程状态 · V1.5.3 成功基线（V1.5.4.4 永久废除；开发暂停）

更新：2026-12-16 15:08（Asia/Shanghai）　｜　**唯一现行状态文档**；与其他文档冲突时以本文为准。

> ## 最终状态（覆盖本文以下全部旧状态）
>
> - **板卡已恢复**：负责人现场确认已烧录 **V1.5.3 成功固件**，全部功能回归，尤其继电器控制、舵机控制等核心成果恢复。
> - **V1.5.4.4 永久废除，版本号永不复用**；所有 V1.5.4.4 候选、归档、构建产物隔离；不得烧录、下载、分发或作为回退版本。
> - **开发暂停**：停止 V1.5.4.4 及后续固件开发/构建/烧录/发布，直到满足 [`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md) §8 的恢复条件。
> - **当前唯一可运行/可交付固件**：V1.5.3 成功冻结版（`0949ca7` / `servo-release-20261215`；HEX SHA-256 `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08`）。
> - **当前 Git 分支仅作事故审计**，不作构建/烧录来源；不得用当前 HEAD 的 V1.5.4.4 代码烧板。
> - **事故报告**：[`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md)；恢复速查：[`V1.5.3_RECOVERY_CARD.md`](V1.5.3_RECOVERY_CARD.md)；现场证据 F18/F19：[`V1.5.4.4_FIELD_EVIDENCE.md`](V1.5.4.4_FIELD_EVIDENCE.md)。
> - **事故结论边界**：直接原因是 V1.5.4.4 启动路径的未验证 fail-closed IWDG/`board_fatal()` 改动；不是接线、复位或电源问题；BOOT0 恢复证明 MCU 未永久损坏；V1.5.4.4 的修复构建（`1a4c83d`）未现场使用，已随版本一并废除。
>
> **以下为事故前 V1.5.4.4 历史记录，全部废止，仅作审计；不得据此构建、烧录、验收或宣称通过。**

---

更新（历史）：2026-12-16　｜　**唯一现行状态文档**；与其他文档冲突时以本文和 `V1.5.4.4_RELEASE_MANIFEST.md` 为准。  
工作树/分支：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean` / `motor/v1.5.4.3-clean`（未新建分支/worktree/平行工程）。  
起点：`f877ba7f6c129f198faf4d90761ea823e73cab0c`（tree `6076db06...`）。  
**本轮实现提交**：`53ed9e4a5205e817ab86fa87f13c1e0b629843f1` + `2b8a1db7ce12ddb08c13eb3fdd0ab33cc4ba4905`（MOTOR_DIAG 按完成拍回答）+ 本次“ARM MDK 入口/去 HEX”工程与文档提交。最终 HEAD 以 `git log`/归档记录/交付报告为准。  
成功冻结母版：`servo-release-20261215` → `0949ca7658762f6aac0b690fa0044cd579b51ecf`，成功 HEX `A9B82E41...6E3A08`。  
故障历史：`motor/v1.5.4` → `c4d1c52`；`motor/v1.5.4.2-recovery` → `94f6978`；V1.5.4.1 无独立可核对源码/产物。旧文件、新分支、冻结 tag 均未移动。

## 1. 一句话状态

**V1.5.4.4 是软件候选，不是电机实物验收。** 工程入口统一为 Keil ARM MDK 工程（`chen_bot_v1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`），不再以 HEX 作为入口/交付；`CreateHexFile=0`，当前分支不跟踪 HEX。已在成功 ADC/继电器/舵机/PC/Android 路径上完成首轮电机最小增量：当前拍母线采样与年龄、显式开环/无编码器、真实时间换向、PE2 配置化急停策略、STOP 前置/中途复核、零目标可停、SAVE/BLE 隔离、PE3 活动态拒绝、首因只读诊断、IWDG/健康修补、独立 PC 有线单轮调试 CLI。  
**代码、host（含真实 app.c + fake BSP）、ARM 三 profile、Keil RUN、PC 40 项、Android 5 向量 + BLE 策略、PC 调试入口 8 项均已执行通过。**  
**V1.5.4.4 尚未由负责人烧录/上电/带电机验证；F13 仍无新的第一首因现场证据，根因明确为“未知”。** F14 只证明手动 K1+TB6612 时受测电机可空转；F17 只证明成功工程可听继电器吸合/释放和舵机动作；都不能替代 V1.5.4.4 的正常自动供电/TIM5/TB6612/电机动作与停止证据。

## 2. 负责人现场与新增证据（F01–F17）

详见 [`V1.5.4.4_FIELD_EVIDENCE.md`](V1.5.4.4_FIELD_EVIDENCE.md)。要点：

| 编号 | 事实 | 边界 |
|---|---|---|
| F01–F03 | V1.5.3 PC 有线舵机成功、PC M1/Android M1a 成功、约 14.6 V/角度回传 | 不是全工况/机械角/电机 |
| F04–F06 | 旧 .4 系列故障；显示 12→4 V；.2 电压不可读/EOS 冲突 | 真实电压原因仍未知；不整体移植 |
| F07–F10 | 读档 V1.5.3 后电压、继电器、舵机使能/运动/回传恢复 | 版本关联强证据；不证明电机/全部硬件 |
| F11 | 除电机速度外视频已拍 | 成果保护；不是评分 |
| **F12/F15** | **正确路径 V1.5.4.3：遥控使能、舵机角度控制成功** | V1.5.4.3 是直接开发母版；电机在 .3 仍不动；未分别给出 PC/BLE 端日志 |
| **F13** | **V1.5.4.3 电机仍不动；根因未唯一确定** | 不能写成已证明某门控/PE2/硬件；需新候选 `MOTOR_DIAG`/STATUS 首因 |
| **F14** | **手动 K1 + TB6612 输入后受测电机成功空转** | 只证明手动路径；不证明 MCU 自动、30% 起转、双轮、带载 |
| **F16** | **六芯端子仅两根动力线接入** | 首轮无编码器开环；不把未接编码器当开环前置条件 |
| **F17** | **负责人新增：历次成功工程可遥控使能/失能，清楚听到继电器吸合/释放，舵机实际动作** | 机械/听觉证据；未逐只识别 K1/K2、未测触点后 VM、未证明 NC1/NC2 全链路 |

**本轮没有新增 V1.5.4.4 实物测试、未烧录、未上电、未发送运动命令。** 任何“电机已转/已停止”的 V1.5.4.4 结论必须等待负责人按现场清单执行。

## 3. 本轮实际代码增量（相对 f877ba7）

1. **版本身份/入口**：`version.h` 完整 `1.5.4.4`、iteration 4、HMI code 1050404；VERSION 三段仍 1/5/4；Keil define `CHEN_FW_VERSION_STR="1.5.4.4"`；工程入口 `chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`；`CreateHexFile=0`，不生成/不交付 HEX。
2. **安全逻辑减法/PE2**：删除 V1.5.4.3 的“供电无效/PE2 非零才锁存 `FAULT_STALL`”电机专属门；新增 RUN/真实输出 profile 的 NC2 配置检测：首次健康后 PE2 高=全局 ESTOP/断电/不自动复电；从未健康按未配置降级、硬件 NC1 兜底；开机高→首次闭合清权并要求新 ARM。详见 `V1.5.4.4_SAFETY_GATES.md`。**NC2 实线/极性待负责人确认。**
3. **R06/电压**：`gather_inputs` 消费本拍 `snap.battery_mv`；`board_analog_refresh` 记录实际 `analog_sample_ms`；增加 50 ms 采样年龄；ADC 时钟/rank/校准/阈值/成功逻辑未改；无效不当堵转，恢复后需新 MOTION。
4. **R07/换向/STOP**：STOP 在 ADC 前、ADC/请求后、电源前、最终输出前再消费；`chassis_set_wheels_at` 以真实时间 `reversal_ms=reversal_ticks×5 ms` 换向（默认 100 ms）；旧 tick API 仅留给纯测试；200 ms 死手/高占空预算保留。
5. **R12/开环**：`encoder_watch` 仅在 `speed_loop_on`（闭环）启用；首轮默认开环不把未装编码器的 0 当堵转；诊断显示 feedback 配置/RPM valid；闭环/标定/真实有效性延期。
6. **R01/R03/R04/R05**：PE3 活动态拒绝、新 ARM 清左右目标/session/epoch；删除 LCD 电机页 ±300‰ 隐式点动，本地 STOP 走最高优先 `app_request_stop`（电机页上下仅浏览，本地舵机用途保留）；删除 SAVE 前切电，首轮 SAVE 需本地维护且空闲，否则零副作用 NAK；BLE 非零 MOTION 首轮 ACK_DENIED（BLE ARM/SERVO/STOP 保留）。
7. **R11/R22/诊断**：新增只读 `0x0F/0x8F` MOTOR_DIAG 64 B，记录首因/轮别/seq/请求/目标/输出/PE2 raw+configured/电源 stage/CCR/方向/PWM ready/反馈配置；查询在控制拍完成后以同一拍发布/输出回答（同拍快照）；首因保存跨 STOP、不被后续故障/清目标覆盖；零目标在局部故障下接受且不清故障；旧 STATUS 48 B/VERSION 12 B 不变。
8. **R17**：IWDG 启动失败/更新超时不再声明 running；启动检查失败 `board_fatal`；每任务首次真实心跳 `beat_seen` 后才计健康；`telemetry_ms` 上限 250 ms；不改 500 ms 狗期/不关闭看门狗。
9. **R19**：软撤权/链路丢失进入 STANDBY 时持有当前舵机脉宽，不继续旧目标也不回中；硬故障/STOP/PE3 仍清；同会话正常 SERVO 不变；异常姿态策略交负责人。
10. **R21**：BENCH 与 RUN 均要求有效母线并监测 PE2；SIM `CHEN_REAL_OUTPUTS=0` 无执行器；首轮只交付 RUN。
11. **PC 有线入口**：独立 `pc_motor_debug/`（复用 `pc_host/protocol.py`、`serial_link.py`，不改冻结 PC M1）：`arm/diag/status/left/right/both/hold/release/stop/quit`；非零必须最新 STATUS 证明 remote/PC/motion_permitted；状态过期、写失败、失焦/EOF/Ctrl+C、退出→清意图并 STOP；默认 ≤300‰、hold ≤2 s、默认周期 100 ms；不自动 ARM/重连/重试。R20 首轮以该入口为电机控制端；旧 M1 不作为异常工况已验证控制端。
12. **未改/未迁移**：正常 `board_power_set` 继电器时序、TIM5/TIM1 时钟与引脚、成功 ADC 底层、PC M1 GUI/协议、Android APK/源码、旧 NVM 参数、旧 V1.5.4.3 产物/冻结 tag。

## 4. 构建、测试与产物（已实际执行）

| 项目 | 结果 | 日志/证据 |
|---|---|---|
| Host 单元 + SIM + 真实 APP+fake BSP | **通过** | `build\v1544_logs\host_final.log`；`tests.exe`、`tests_sim.exe`、`tests_motor_app.exe`（含 99/100 ms 换向、零目标、PE2 配置/未配置、SAVE/BLE、首因/STOP 后查询、无反馈开环） |
| ARM 三 profile | **通过** | `build\v1544_logs\arm_all_final.log`（SIM/BENCH/RUN） |
| Keil RUN | **0 Error / 0 Warning**；Code=67712 RO-data=10924 RW-data=180 ZI-data=25380；`CreateHexFile=0` 无 HEX | `build\v1544_logs\keil_final.log`、`keil_v1544_build_log.htm`；`MDK-ARM\chen_bot_v1.5.4.4_keil.log` |
| PC M1 冻结回归 | **40 项通过** | `build\v1544_logs\pc_tests_final_v.log`（PC 代码未改） |
| Android M1a 冻结回归 | **协议 5 向量 + BLE 策略通过** | `build\v1544_logs\android_tests_final.log`（APK/源码未改；未真机） |
| PC 调试入口 | **8 项通过** | `build\v1544_logs\pc_motor_debug_tests.log`（状态过期/写失败/单轮/hold/STOP/新会话/诊断解析）；CLI `--help` 通过 |
| V1.5.4.4 产物 | 见 `V1.5.4.4_RELEASE_MANIFEST.md` | 见下方哈希 |

**最终产物 SHA-256（同一 Keil RUN 批次）**：

- BIN `chen_bot_v1.5.4.4.bin`：`E1CB61E80A31735095956D89C6C516BFD2AA8BABF6894834096A103019A4D625`（78,816 B）
- AXF `chen_bot_v1.5.4.4.axf`：`51F10BC72D275C4AD5CB1DC7D6BEE228EBB5E96DA544018ACD572BA9002DA648`（2,131,980 B）
- MAP `chen_bot_v1.5.4.4.map`：`6A9283DE88A61BE1C8F14524989F85AE067CDDCF7286141E4ABEE40C6C96123F`（490,036 B）

HEX：**不提供**（`CreateHexFile=0`；当前分支移除跟踪；旧冻结归档中的历史 HEX 仅审计、不作入口）。完整路径、入口与归档见 [`V1.5.4.4_KEIL_MDK_ENTRY.md`](V1.5.4.4_KEIL_MDK_ENTRY.md)、[`V1.5.4.4_RELEASE_MANIFEST.md`](V1.5.4.4_RELEASE_MANIFEST.md)。旧冻结归档未改。

## 5. 首轮必须现场确认（按优先级；AI 不执行）

1. **NC2/NC1**：NC2 是否实际接 PE2、低健康极性、NC1 独立硬切；未确认前不接动力。NC2 未接时软件只有 NC1 兜底，不能宣称 R02 全车通过。
2. **工程身份**：负责人用 Keil 打开 `MDK-ARM\chen_bot_v_1_0.uvprojx`，核对 Target `CHEN_BOT`、`CHEN_PROFILE=3`、`CHEN_FW_VERSION_STR="1.5.4.4"`，Build 后从 Keil 下载 AXF；不用 HEX、不烧旧工作树产物；LCD 应显示 V1.5.4.4，VERSION 仍 1/5/4。
3. **无动力核对**：K2→K1 时序、STM32 PA0/PA2、方向、PC10 STBY、TB6612 输入；确认 H1 针序（R14）与 VM/VCC/共地/保险/限流；不重复手动跨接试验。
4. **单轮开环**：接已核实一路、另一轮 0、四根编码器线断开绝缘、PC 有线 `pc_motor_debug`；`arm`→`diag`/`status`→`left 300 300` 或 `right 300 300`；先读首因（`cause/detail`、`power_stage`、`estop_configured`、`voltage_valid`、`gate`、`ccr`、`out`）再判断。
5. **若仍不转**：用 `MOTOR_DIAG` 定位首阻断（授权/电源等待/PE2/电压/驱动/PWM/死手/预算/启动不足）；不盲升占空、不自动重试、不连续试错。F13 仍未知。
6. **若转动**：验证松手/定时结束/STOP/串口失联/状态过期不续发；记录正转、停止；反向/双轮/编码器/闭环、带载、长测、温升均另批。
7. **回退**：异常立即断电；回退冻结 V1.5.3（`0949ca7`；新恢复包 `mdk/v1.5.3` 工程）须负责人另批。旧 V1.5.4.3 仅历史回退点。

## 6. 主要风险/未闭合

- **F13 真实首因**：本轮未实测，仍未知；PE2/旧快照/供电锁存/启动不足/硬件均只是候选，不能写成已证明。
- **NC2 未接/极性错误**：新策略可避免误锁，但此时没有软件急停，仅 NC1；R02 依赖负责人实线确认。
- **R03 本地舵机/ARM**：只移除了电机隐式点动；本地舵机与浏览事件复用未重构，首轮禁用 LCD 电机控制。
- **R07/R09/R20/R23 通信/时序残余**：无实测 WCET/IMU 阻塞；UART 恢复未改；旧 M1 未整改；未做重放强保证。
- **R12/R15/R16**：无编码器标定/闭环；高占空预算不是电流/热保护；旧 NVM 不迁移/保存禁用。
- **R21/R13/R14**：唯一 RUN 候选；PB4–7、TB6612 针号、K1 后 VM 等仍待硬件负责人。
- **现场成功不等于全车安全**：单轮空转不能外推双轮、带载、实测 RPM、PID、整车认证。

## 7. 入口

- 现场证据/F13：[`V1.5.4.4_FIELD_EVIDENCE.md`](V1.5.4.4_FIELD_EVIDENCE.md)
- ARM MDK 工程入口：[`V1.5.4.4_KEIL_MDK_ENTRY.md`](V1.5.4.4_KEIL_MDK_ENTRY.md)
- 首轮现场验证卡：[`V1.5.4.4_MANUAL_VERIFICATION.md`](V1.5.4.4_MANUAL_VERIFICATION.md)
- 安全去留/电压/PE2/PE3：[`V1.5.4.4_SAFETY_GATES.md`](V1.5.4.4_SAFETY_GATES.md)
- 官方来源/复用：[`V1.5.4.4_OFFICIAL_SOURCE_TABLE.md`](V1.5.4.4_OFFICIAL_SOURCE_TABLE.md)
- R01–R26 / H01–H14：[`V1.5.4.4_REVIEW_DISPOSITION.md`](V1.5.4.4_REVIEW_DISPOSITION.md)
- 交付/哈希/回退：[`V1.5.4.4_RELEASE_MANIFEST.md`](V1.5.4.4_RELEASE_MANIFEST.md)
- PC 调试：[`../pc_motor_debug/README.md`](../pc_motor_debug/README.md)、[`PC_HOST.md`](PC_HOST.md)
- 协议新增诊断：[`PROTOCOL.md`](PROTOCOL.md) §V1.5.4.4
- 历史：[`V1.5.4.3_RELEASE_MANIFEST.md`](V1.5.4.3_RELEASE_MANIFEST.md)、[`V1.5.4.3_MOTOR_AUDIT.md`](V1.5.4.3_MOTOR_AUDIT.md)、[`CODEX_V1.5.4.3_READONLY_REVIEW.md`](CODEX_V1.5.4.3_READONLY_REVIEW.md)
- 硬件依据：[`../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md`](../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md)（未改）
