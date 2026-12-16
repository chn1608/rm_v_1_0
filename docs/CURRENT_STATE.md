# 现行工程状态 · V1.5.4.5 最小电机更新（基于 V1.5.3 成功基线）

更新：2026-12-16 23:00（Asia/Shanghai）　｜　**唯一现行状态文档**；与其他文档冲突时以本文为准。  
工作树/分支：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean` / `motor/v1.5.4.5`（从成功基线 `0949ca7` 新起；未新建 worktree/平行工程）  
基线：**`0949ca7` / tag `servo-release-20261215`**（V1.5.3 成功冻结源码；HEX SHA-256 `A9B82E41...6E3A08`）  
上一事故版本：**V1.5.4.4 永久废除、永不复用**；事故/恢复记录见 [`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md)、[`V1.5.3_RECOVERY_CARD.md`](V1.5.3_RECOVERY_CARD.md)。

## 1. 一句话状态

**V1.5.4.5 是基于 V1.5.3 成功基线的最小电机候选，尚未现场烧录/上电。**  
本版只做两件事：**恢复 V1.5.3 已验证行为**（不继承 V1.5.4.3/V1.5.4.4 的安全/启动/ADC/NVM 改动，PE2 保持仅显示）；**开环无编码器时 `encoder_watch` 不再误触发 `FAULT_ENCODER` 停电机**。继电器、舵机、PC/Android、协议、启动/IWDG、ADC、NVM、chassis 输出顺序均未改；**不增加额外安全限制，不大改架构**。目标聚焦 F13（电机不动），下一步按现场 STATUS/FAULTS 决定。

## 2. 本版改动（相对 `0949ca7`）

| 文件 | 改动 |
|---|---|
| `Firmware/APP/app.c` | `encoder_watch()` 仅在速度环启用时运行；默认开环/无编码器不因 0 计数触发 `FAULT_ENCODER`。闭环行为不变。 |
| `Firmware/Config/version.h` | 完整版本 `1.5.4.5`；VERSION 三段仍 `1/5/4`；HMI code `1050405`。 |
| `Firmware/HMI/hmi.c` | LCD 版本支持四段 `V1.5.4.5`。 |
| `MDK-ARM/`、`Tools/` | 工程入口 ARM MDK；`CreateHexFile=0`；移除跟踪的 V1.5.3 HEX；Keil define `CHEN_FW_VERSION_STR="1.5.4.5"`。 |
| 文档 | 本文件、[`V1.5.4.5_RELEASE_MANIFEST.md`](V1.5.4.5_RELEASE_MANIFEST.md)、[`V1.5.4.5_FIELD_TEST_CARD.md`](V1.5.4.5_FIELD_TEST_CARD.md)；事故与恢复归档保留。 |

**未改**：`safety.c`、`board.c`、`chassis.c`、`protocol.c`、`snapshot.c`、ADC、NVM、继电器、舵机、启动/IWDG、PC、Android、V1.5.4.4 MOTOR_DIAG/PE2 全局急停等。**V1.5.4.4 的任何代码都不在本版中。**

## 3. 构建/测试（实际执行）

- Host：`tests.exe`、`tests_sim.exe` 通过；
- ARM：SIM/BENCH/RUN 三 profile 通过；
- Keil RUN：**0 Error / 0 Warning**；Code=63456 RO-data=10896 RW-data=164 ZI-data=25140；无 HEX；
- 产物：
  - AXF `build\keil\chen_bot_v1.5.4.5.axf`：`D9E494B266C96B8112E69B0FE5C9822F186FB9DAE4C95975B2559B8288092F52`
  - BIN `build\keil\chen_bot_v1.5.4.5.bin`：`6CCF0AD486907C1FF0E2D018ADA7F33F41FC847EEB1C46A0CAB1CA53638C5530`
  - MAP `build\keil\chen_bot_v1.5.4.5.map`：`CFBE85735A5BD4AE1E73765B886B991FF253F482D30C81D2C38EECE32906705C`
  - Keil 日志 `build\keil_v1545_final.log` / `chen_bot_v_1_0\MDK-ARM\chen_bot_v1.5.4.5_keil.log`
- 工程入口：`chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`。

## 4. 现场验证（待负责人执行）

按 [`V1.5.4.5_FIELD_TEST_CARD.md`](V1.5.4.5_FIELD_TEST_CARD.md)：烧 AXF → ARM → 小指令 MOTION → 记录 `state/faults/motion_permitted/left_cmd/left_out/power_enabled/estop_active/stall_ms/ACK`。  
异常立即回退 V1.5.3；**不得使用 V1.5.4.4**。F13 仍未证明修复；本版不声称电机已通过。

## 5. 风险/边界

- F13 根因仍未知；本版只移除 V1.5.4.3 的 PE2 电机门控（通过回到 V1.5.3 基线）并关闭开环 encoder 误停；若仍不转，下一步按现场数据决定是否加最小只读诊断。
- PE2 为 V1.5.3 仅显示策略，不是电机门控；未新增软件限制；现场物理 NC1/STOP/限流自行保证。
- 未改启动/IWDG/boot；不重演 V1.5.4.4 启动 fatal；仍保留 BOOT0/V1.5.3 恢复路径。
- 无 V1.5.4.4 回退/交付；V1.5.4.4 归档/构建已隔离在 `_WITHDRAWN_V1.5.4.4_20261216`。
