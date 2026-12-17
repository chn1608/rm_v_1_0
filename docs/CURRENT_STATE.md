# 现行工程状态 · V1.5.4.5m1 改进版（LCD 电机方向/使能修复）

更新：2026-12-16 23:45（Asia/Shanghai）　｜　**唯一现行状态文档**；与其他文档冲突时以本文为准。  
路径：`C:\Users\33515\Desktop\电机开发版本`　｜　分支：`motor/v1.5.4.5`  
基线：`0949ca7`（V1.5.3 成功冻结版）　｜　上一版：V1.5.4.5（F20 实地基础回执）　｜　V1.5.4.4 永久废除、不复用。

## 1. 一句话状态

**V1.5.4.5m1 是基于 V1.5.4.5 的最小改进版：只补 LCD 电机页“方向/使能”真实显示，并把版本标识改为 `V1.5.4.5m1`。**  
运动控制、安全、启动、ADC、NVM、继电器、舵机、协议、PC/Android、PE2 仅显示策略均未改；**不增加额外安全限制**。**m1 尚未现场复测；F13 电机不动仍未被证明解决。**

## 2. F20 现场回执（V1.5.4.5）

负责人实测：

- V1.5.3 标准下所有功能正常（继电器、舵机、通信等）。
- LCD 版本显示 `V1.5.4.5`；同页 RST 显示 `0x00000012`。
- 电机页：左右指令/PWM 占空比均为 0；方向、使能均显示“未知”；转速均为 0；故障码正常。

**判读：**

1. `RST 0x12` = `BOARD_RST_SOFT (0x10) + BOARD_RST_PIN (0x02)`，无 `IWDG (0x04)`、无 `FAULT (0x40)`；属正常烧录/复位组合，不是看门狗/故障复位。
2. 方向/使能“未知”是 V1.5.4.5 HMI 未填 `HMI_MOTOR_DIRECTION_L/R`、`HMI_MOTOR_ENABLED`；m1 已补。
3. 指令/占空比/转速 0：若未 ARM 或未发非零 MOTION，属正常；须 ARM + 非零 MOTION 再观察；本回执**没有电机转动证据**。
4. 故障码正常：当前无故障锁存，是好基线，但不等于电机通过。

### 2.1 F21 回执（V1.5.4.5m1，2026-12-16 23:37）

- LCD 电机页已显示 **方向=停止、使能=使能**（“未知”已修复）。
- PC 截图（`docs\evidence\F21_pc_gui_20261216.png`）：ARM 前 MOTION 被 NAK“尚未 ARM”；`23:37:39` ARM 成功；之后只有 SERVO，**没有 MOTION**；左右输出/转速 0、故障正常。
- **结论**：这是“已 ARM 使能、但未发运动指令”的正常状态；**还不是电机运动测试**。下一步需在 ARM 后**按住方向键**发送非零 MOTION，再看 `ACK MOTION`/左右输出/方向/使能；只 ARM 或只动舵机不会转。

### 2.2 F22 回执（V1.5.4.5m1，2026-12-16 23:42）

- 截图 `docs\evidence\F22_pc_gui_motion_outputs_20261216.png`：**左轮输出 -200‰、右轮输出 +200‰**；RPM 0；故障正常；事件区无 `ACK MOTION`。
- **纠正 F21 结论**：固件成功 MOTION 回复 `MSG_MOTION_REPLY(0x88)`，旧 PC M1 只记录 ACK/NAK，不记录 0x88；所以“没有 ACK MOTION”是 PC 日志限制，**不代表没有 MOTION**。±200 输出证明非零 MOTION 已被固件接受并输出。
- **RPM 0 是 F16 无编码器 + 开环的预期**，不能据此判断电机静止。
- 下一步：看 LCD 方向/使能；若输出非零、使能=使能仍不转，短时提高速度（如 500‰）排除起转不足，再查 PWM/STBY/VM/TB6612/接线；若使能=禁用，查电源/继电器/STBY 前门。

### 2.3 F23 回执（V1.5.4.5m1，2026-12-16 23:43）

- 负责人确认：**LCD 方向/使能/输出显示正常变化，但电机确定不转**。
- 软件链路（ARM→MOTION→输出±200→HMI）已通；不再从 UI/门控方向找原因。
- 重点：`使能=使能` 只是 `board_motor_enabled()` 的软件/STBY 置位；`K1/K2` 无反馈，**不能证明 K1 实际闭合、VM=5V**。F14 手动 K1+TB6612 可转，自动路径优先测 **K1 后 VM → PC10 STBY → PA0/PA2 PWM → 方向脚 → TB6612/接线**；并先短时试 500‰ 排除 200‰ 起转不足。

### 2.4 F24 回执（2026-12-17 13:01）与硬件分析

- 截图 `docs\evidence\F24_pc_gui_arm_nak_20261217.png`：电池 16.00V；状态=远程/PC；左右输出 0；K1/K2 未装配；13:01:27/28 再 ARM 得到 **NAK code 6（ACK_STATE，已处于活动态）**，不是故障；重新 ARM 需先 STOP/DISARM。
- **K1/K2 为何“未装配”**：V1.5.0 曾读 PA4/PA6；V1.5.1 按 V3.2 C01 删除（PA4/PA6 只在摄像头座，不能接 K1/K2 分压；旧读数为悬空假值）。当前 `CHEN_FEATURE_RELAY_FEEDBACK=0`，`board_analog_k1/k2` 永远 absent，PC 显示未装配；**无软件办法恢复**，必须万用表测。
- **ULN2003**：`hard1` 里是绿色 ULN2003 步进板资料（数据手册/原理图/51 例程），不是当前继电器驱动代码；照片左侧蓝色 **ULN2003A 7路板**才是当前实际驱动板，带 D1/D2 通道灯。ULN 芯片本身无灯/无反馈；通道有效时模块 D1/D2 通常亮，但**灯亮不能证明继电器触点闭合/VM 有电**。
- 当前接线：PE1→IN1→K1，PE0→IN2→K2；K1 切 5V→TB6612 VM，K2 切 16.8V→UBEC；伺服正常只证明 K2 支路，**K1/VM 仍是头号疑点**。
- 完整分析：[`V1.5.4.5m1_K1K2_ULN_ANALYSIS.md`](V1.5.4.5m1_K1K2_ULN_ANALYSIS.md)。

## 3. 本版改动（相对 V1.5.4.5，仅 3 个固件文件）

| 文件 | 改动 |
|---|---|
| `Firmware/APP/app.c` | 填 `HMI_MOTOR_DIRECTION_L/R`（取 `left_out/right_out` 符号：正/停/反）与 `HMI_MOTOR_ENABLED`（`board_motor_enabled()` 实际 STBY） |
| `Firmware/Config/version.h` | `CHEN_FW_VERSION_STR/FULL="1.5.4.5m1"`；`CHEN_FW_VERSION_SUFFIX="m1"`；VERSION 三段仍 `1/5/4`；HMI code `1050405` |
| `Firmware/HMI/hmi.c` | LCD 版本显示追加 `m1`，显示 `V1.5.4.5m1` |

未改：运动控制、`safety.c`、`board.c`、`chassis.c`、`protocol.c`、`snapshot.c`、ADC、NVM、继电器、舵机、启动/IWDG、PC/Android、V1.5.4.4 任何代码。

## 4. 构建/测试与产物（实际执行）

- Host：`tests.exe`、`tests_sim.exe` 通过（输出 V1.5.4.5m1）；
- ARM：SIM/BENCH/RUN 通过；
- Keil RUN：**0 Error / 0 Warning**；Code=63576 RO-data=10896 RW-data=164 ZI-data=25140；无 HEX；
- 工程：`chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`。

| 产物 | 路径 | 大小 | SHA-256 |
|---|---|---:|---|
| AXF | `build\keil\chen_bot_v1.5.4.5m1.axf` | 2,106,712 B | `0BE3D444CA7BBD5E4E837809C6FA3996AB0C4C6510246C53B0559824597CBE44` |
| BIN | `build\keil\chen_bot_v1.5.4.5m1.bin` | 74,636 B | `C23CE208870DC7B5DE40C478752CBE0EF038E97302F7447B15C6F3C2A4FD2715` |
| MAP | `build\keil\chen_bot_v1.5.4.5m1.map` | 59,394 B | `38AD45037D1F17EF0FC17657AC26D12F0215606429C6BADC79FEB68A7938BABA` |
| Keil 日志 | `build\keil_v1545m1_final.log`；`MDK-ARM\chen_bot_v1.5.4.5m1_keil.log` | — | — |

旧 V1.5.4.5 构建已移出活动目录；当前活动构建只有 m1。

## 5. 现场验证

按 [`V1.5.4.5m1_FIELD_TEST_CARD.md`](V1.5.4.5m1_FIELD_TEST_CARD.md)：

1. 烧 m1 AXF；LCD 应显示 **V1.5.4.5m1**；未 ARM 时电机页方向应“停止”、使能应“禁用”（不再未知）。
2. ARM 后发非零 MOTION（如单轮 +300‰），记录 `state/faults/motion_permitted/left_cmd/left_out/方向/使能/转速/ACK`。
3. 若 ARM 后指令仍 0：记录 state/faults/ACK；若输出非零但电机不转：查 PWM/STBY/VM/TB6612/接线；若转动：记录并 STOP。
4. 异常按 [`V1.5.3_RECOVERY_CARD.md`](V1.5.3_RECOVERY_CARD.md) 回退 V1.5.3；**禁止 V1.5.4.4**。

## 6. 边界

- m1 未现场验证；F13 仍未证明修复；只修 LCD 方向/使能显示和 m1 版本标识。
- 未新增/删除安全策略；PE2 仍仅显示；现场物理安全仍靠 NC1/STOP/限流。
- 历史/事故文档保留作审计；V1.5.4.4 永久废除。
