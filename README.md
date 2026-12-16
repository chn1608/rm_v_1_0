# 机甲杯机器人电控 V1.5.4.3（电机专项候选，从成功基线重建）

> ## 最终状态（2026-12-16 15:08）：V1.5.4.4 永久废除，开发暂停，唯一安全固件 V1.5.3
>
> - 负责人已恢复板卡并烧录 **V1.5.3 成功冻结版**，全部功能回归（继电器、舵机、遥测/控制等）。
> - **V1.5.4.4 永久废除、永不复用**；其首次上机启动失败（F18）及 BOOT0 恢复经过（F19）见 [`docs/V1.5.4.4_INCIDENT_REPORT.md`](docs/V1.5.4.4_INCIDENT_REPORT.md)。
> - **开发暂停**；本分支与 V1.5.4.4 构建产物仅作事故审计，**不得构建/烧录/交付**。唯一可运行/可交付固件为 V1.5.3（`0949ca7` / `servo-release-20261215`；HEX `A9B82E41...6E3A08`）。
> - 恢复速查：[`docs/V1.5.3_RECOVERY_CARD.md`](docs/V1.5.3_RECOVERY_CARD.md)；现行状态：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)。
> - 以下正文为事故前 V1.5.4.3/V1.5.4.4 开发记录，均已过时；以最终状态块与 `docs/CURRENT_STATE.md` 为准。

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。  
**本轮只做最小电机专项**；没有重新设计 ADC、NVM、继电器、舵机、通信或整车架构。

- **唯一成功母版**：`servo-release-20261215` → `0949ca7658762f6aac0b690fa0044cd579b51ecf`（V1.5.3 成功冻结源码）。
- **本轮分支**：`motor/v1.5.4.3-clean`；工作树：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean`。
- **故障历史不继承**：V1.5.4 (`c4d1c52`)、V1.5.4.2 (`94f6978`) 保留审计；未合并/覆盖/批量 cherry-pick；V1.5.4.1 独立源码/产物未找到，记录待追溯。
- **现场读档证据**：负责人重新烧录 V1.5.3 后，电池电压读取、继电器、舵机使能、舵机实际运动和状态回传全部恢复（F07–F10）；该事实强支持 V1.5.4 系列软件回归是当前失效的重要原因，但不替代电源/电池独立测量。
- **本轮软件状态**：host（含真实 app.c + fake board 电机测试）、ARM SIM/BENCH/RUN、Keil RUN 0 Error/0 Warning、冻结 PC M1 40 项、冻结 Android 向量/BLE 策略通过。  
- **2026-12-15 23:13 负责人现场确认（F12/F13）**：桌面新路径 V1.5.4.3 候选上，**遥控使能成功、舵机角度控制成功；电机仍无法运动**。此前基于旧根目录 V1.5.4.2 工程的负面测试已撤回。**电机门控/硬件原因待定位；仍禁止在未确认前带动力。**
- **版本兼容**：固件 VERSION 三段保持 **1/5/4**；LCD 完整显示 **V1.5.4.3**；HEX 文件名/构建清单完整 1.5.4.3。PC V1.5.3M1 与 Android V1.5.3M1a **直接复用**（无新 APK/PC 功能变更），旧 IP 协议不变。
- **唯一现行状态**：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)（冲突时以它为准）。
- **审计/验证**：[`docs/V1.5.4.3_MOTOR_AUDIT.md`](docs/V1.5.4.3_MOTOR_AUDIT.md)、[`docs/V1.5.4.3_MANUAL_VERIFICATION.md`](docs/V1.5.4.3_MANUAL_VERIFICATION.md)、[`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §9、[`docs/V1.5.4.3_RELEASE_MANIFEST.md`](docs/V1.5.4.3_RELEASE_MANIFEST.md)。
- **硬件依据**：[`机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md)（SHA-256 `1C8358F3F74EC96053F60FC2D50E20E9F43141CD2B1DCF68883A23CFF5DBEA94`）。

> AI 没有烧录/擦除 Flash/选项字节、上电、ARM、驱动真实电机或舵机。任何实物动作由负责人按 `docs/V1.5.4.3_MANUAL_VERIFICATION.md` 明确批准并执行。  
> V1.5.3 台架策略：PE2 在本轮仍主要作成功版显示/硬件 NC1/NC2，电机输出另有局部供电/PE2 门控和锁存；未把 V1.5.4 的过耦合全局锁存带入。**上实车前仍需独立评估整车级急停/再使能策略。**

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 固件工程（V1.5.4.3 候选；Keil MDK-ARM + 源码 + 工具 + host 测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.4.3.hex` | 本轮候选烧录文件（需负责人批准/另存，不覆盖成功 HEX） |
| `pc_host/` | PC 上位机 V1.5.3M1（成功基线，未改；与本固件兼容） |
| `android/` | 安卓源码/APK V1.5.3M1a（成功基线，未改；code 12，不重新分发 code 11） |
| `docs/` | 现行状态、审计、测试、恢复/验证、硬件与协议文档 |
| `hard1/` | 厂商库（非 Git，来自已冻结成功备份；不要提交 2.5 GB 库） |

## 成功版本保留

- 成功归档：`C:\Users\33515\Desktop\rm_v_1_0_archives\rm_v_1_0_V1.5.3M1_SERVO_RELEASE_20261215.zip`（SHA-256 `FB2C584B6BB28567336303788641339E8372ECFA8E7CB3850565028776FFB123`）。
- 冻结 tag：`servo-release-20261215` → `0949ca7`；原成功 HEX `A9B82E41...6E3A08`；PC M1 `gui.py` LF `388E54B9...40B1A`；Android M1a APK `B1C23512...E1631C`。
- 原文件不移动/不删除；候选产物单独命名并列入 manifest。
