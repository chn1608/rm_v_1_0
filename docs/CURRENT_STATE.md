# 现行工程状态 · V1.5.4.3 电机专项重启（从 V1.5.3 成功冻结源码重建）

更新：2026-12-15　｜　**唯一现行状态文档**；与其他文档冲突时以本文和 `V1.5.4.3_RELEASE_MANIFEST.md` 为准。  
成功冻结母版：`servo-release-20261215` → `0949ca7658762f6aac0b690fa0044cd579b51ecf`。  
更早成功：`v1.5.3-servo-pass-20261214` → `ead9f7333b5044529f66ca8c3a083e256b4d44bf`。  
故障历史：`motor/v1.5.4` → `c4d1c52`；`motor/v1.5.4.2-recovery` → `94f6978`；均不作为本轮母版。  
本轮分支/工作树：`motor/v1.5.4.3-clean` / `C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean`。

## 1. 一句话状态

**V1.5.4.3 是从真正成功冻结源码重建的电机专项候选；不是整车实物验收。** 已保留成功 ADC/继电器/舵机/PC/Android/通信路径，完成双路开环 PWM 输出仲裁、速度环失效安全、霍尔编码器差值和回绕、按轮反馈监视、局部电机故障锁存、旧请求失效及电机专项测试；软件侧已通过 host（含 fake-BSP motor app）、ARM 三 profile、Keil RUN、冻结 PC/Android 回归。  
**2026-12-15 23:13 负责人现场更正：桌面新工作树路径的 V1.5.4.3 候选已实测，遥控使能和对舵机角度控制成功；电机仍无法运动。** 此前基于旧根目录工程的失败反馈已撤回，不作为 V1.5.4.3 结果。**电机没有在成功基线中被验证过（F11），因此“电机不动”目前应视为未实现/未定位，不能写成新引入的功能回归，也不能写成完成。**

- 读数档实验 F07–F10 由负责人完成：重新烧录 V1.5.3 后电压读取、继电器操作、舵机使能、舵机实际运动及状态回传恢复；这强烈支持 V1.5.4 系列软件回归是当前故障的重要原因。  
- V1.5.4.3 候选本身已由负责人完成一次正确路径现场测试（F12/F13）：遥控使能、舵机角度控制成功；电机不动。它不是全面失败，也不是电机速度验收。  
- 但不能据此认定 K1 的 5 V 电机路径、TB6612、霍尔编码器、电池负载能力、接线、急停、长时间运行可靠；F05 的 12 V→4 V 真实原因仍是开放问题。  
- 不重新设计已成功的 ADC、舵机、继电器、通信；`VERSION` 三段仍 1/5/4，LCD 完整显示 V1.5.4.3，构建清单/HEX 文件名亦为 V1.5.4.3；旧 PC M1/Android M1a 直接复用（无新 APK）。

## 2. 负责人读档/候选现场证据（F01–F13）

详见 [`V1.5.4.3_MOTOR_AUDIT.md`](V1.5.4.3_MOTOR_AUDIT.md) §2。简表：

| 编号 | 事实 | 边界 |
|---|---|---|
| F01–F03 | PC 有线舵机成功、PC M1/Android M1a 成功、遥测约 14.6 V/角度变化 | 遥测/指令角度，不是独立表/机械角精度 |
| F04 | V1.5.4 系列上电报故障、无法解除/ARM、舵机失效 | 跨模块回归事实 |
| F05 | 早期 LCD/PC 同步显示约 12→4 V，最终 LCD 灭、烧录困难 | 同源显示；真实原因未闭合 |
| F06 | V1.5.4.2 后读不到电池电压并持续锁定 | 本轮发现其 EOS postcheck 与 HAL 清除语义冲突（强候选机制） |
| **F07** | **重新烧录 V1.5.3 后电压读取恢复** | 版本对照；烧录细节未提供 |
| **F08** | **继电器操作成功** | 负责人观察；无分别触点/线圈测量 |
| **F09** | **舵机动力使能成功** | 软件使能非独立 K1/K2 回读 |
| **F10** | **舵机可实际运动、遥控及回传** | 核心功能恢复；未分别重测 PC/Android 两端 |
| F11 | 除电机速度外的视频已拍摄 | 保留成果；不是官方评分 |
| **F12** | **2026-12-15 23:13 更正后：桌面新工作树 V1.5.4.3 候选上，遥控使能成功；舵机角度控制成功** | 负责人现场确认；未分别说明 PC/Android/BLE，不把一端结果外推；候选部分 G3 通过 |
| **F13** | **同一候选电机仍无法运动** | 负责人现场观察；未提供 STATUS/FAULTS、`motion_permitted`、left/right out、PWM/STBY、TB6612 VM 等，定位待 T18/软件状态回读；成功基线本身也未验证过电机 |

> Evidence-identity correction：约 22:58 本机主工作区仍构建出 `14A94EAD...`（旧 V1.5.4.2 候选），此前有反馈基于该旧工程；负责人已于 23:13 撤回旧工程发言。V1.5.4.3 的新测试以上表 F12/F13 为准；旧工程结果不得用于评价 V1.5.4.3。此事件同时证明烧录前必须核对 Keil 工程路径与 HEX SHA。

## 3. 本轮实际代码改动（仅电机范围）

1. **BSP/驱动**：`board_motor_set`/`board_motor_enable` 改为可观察失败；保留 PWM 20 kHz、CCR 预装载、方向/CCR/STBY 状态查询；方向翻转先 STBY 低/清 CCR；`real_motor` 不再无条件返回成功；自由运行 16 位编码器差值/回绕（不改 ADC/舵机/继电器）；SIM 不启动 TIM5/TIM1 电机/舵机输出。
2. **速度控制**：默认开环直通；使能闭环但反馈无效/未就绪时返回 0 并标记 invalid，绝不静默非零开环；新增 abort 清理；`encoder_watch` 按每轮实际输出幅值和反馈有效性判断，不再用两轮有符号 max，未驱动轮不误判。
3. **输出仲裁与安全**：先算供电/PE2/功率级/局部故障最终门控；停止/故障先 STBY 低再 CCR 清零；驱动/写入失败进入局部锁存；供电/PE2 运行时异常也锁存电机而不自动恢复旧指令；局部故障保留 owner/session/舵机；STOP/DISARM/新 ARM/PE3 清局部；10 s 断链、电源越界、强故障/看门狗保持全局；不重做 PE2/PE3 状态机（成功版 PE2 历史台架语义保留，电机额外门控，T17 必须确认）。
4. **请求纪律**：请求入队带 session/epoch；STOP/失权清队列并推进 epoch；ARM+MOTION 同批时旧 session MOTION 不执行；每拍最多处理 8 条；STOP 优先；不增加新协议命令。
5. **诊断/显示**：复用现有 STATUS/FAULTS；STATUS 的 left/right out 反映实际最终输出，`motion_permitted` 仅实际输出为真；LCD 填充实际电机 enabled/方向/脉宽；`encoder_ok` 保留真实来源；代码中未引入 V1.5.4 的 MOTOR_DIAG/SYS_DIAG/PowerMonitor/NVM 改造。
6. **版本**：`version.h` 1.5.4.3；VERSION 1/5/4；LCD 四段 V1.5.4.3；`CHEN_FW_FULL_VERSION_STR="1.5.4.3"`；Keil define 1.5.4.3。
7. **测试**：新增 `test_motor_app.exe`（真实 app.c + fake board：输出顺序、局部锁存、供电/PE2、旧 session/STOP 队列）与 host motor contract（映射、速度环、编码器回绕、HAL EOS 行为桩）；原成功测试保留。

## 4. 成功基线与本轮实际构建结果

| 项目 | 结果 |
|---|---|
| 成功 ZIP 重新 SHA-256 | `FB2C584B...FFB123` 匹配；本轮从 ZIP 流式核对 4204 项清单 **0 mismatch/0 missing**（4206 entries）；bundle `739769D1...71A8D` verify 通过 |
| 成功源重建 | host 通过；ARM 三 profile 通过；Keil 0 Error/0 Warning；Code=63304 RO=10896 RW=164 ZI=25140；HEX 与成功 HEX `A9B82E41...6E3A08` 一致 |
| V1.5.4.3 host | `tests.exe` + `tests_sim.exe` + `tests_motor_app.exe` 全部通过 |
| V1.5.4.3 ARM | SIM/BENCH/RUN 通过 |
| V1.5.4.3 Keil RUN | 0 Error/0 Warning；Code=64984 RO=10896 RW=176 ZI=25352 |
| PC M1 回归 | 40 项通过（PC 代码未改） |
| Android M1a 回归 | 协议向量 5 条 + BLE 策略通过（APK/源码未改，未真机） |
| **负责人现场已执行（F12/F13）** | 桌面新路径 V1.5.4.3 候选：遥控使能成功、舵机角度控制成功、电机不动；未提供电压/继电器/STATUS/波形/烧录 SHA 细节 |
| **仍未执行** | 独立电池/电源测量、ST-Link/SWD/NRST、无动力 PWM/方向/STBY 波形、电机带载/单双轮、编码器标定、温升/30 min、Android 真机对照 |

## 5. 必须现场确认（按优先级）

1. **T17 成功基线**：电池/单节/供电独立测量、限流上电、读档原 V1.5.3 成功组合，电压/继电器/舵机/回传逐项复核。  
2. **T18 候选**：VERSION 应为 1/5/4、LCD 四段完整 V1.5.4.3；先无动力 PWM/方向/STBY，再单轮/双轮、反馈、STOP/断链/急停；任何异常回滚。  
   当前 F13 电机不动，优先回读 STATUS/FAULTS：state、faults、motion_permitted、estop_active/estop_monitored、power_enabled、left/right cmd/out、rpm.valid；区分“MOTION 未受理/电机门控未放行”与“门控放行但无物理运动/VM/STBY/TB6612”。  
3. **V3.2 阻断**：PB5=CAN2_RX、PB4=LCD SPI1_MISO、PB6/PB7 连接器、PC13–15 5V/BLE、编码器输出/掉电、TB6612 端子顺序。  
4. **编码器/电机**：每圈 4680 计数、RPM 符号/低速窗口、开环低占空、堵转、温升、30 min；PID 默认关闭，电流传感器不存在。  
5. **ADC**：原成功 ADC 保持；V1.5.4.2 的 EOS postcheck 是强候选软件缺陷，但真实 F05/F06 仍需现场 raw/供电独立证据。

## 6. 风险与未闭合

- PE2 成功版仅显示；本轮电机输出增加 PE2/供电门控与局部锁存，全局安全仍不满足完整 V3.2 整车放行，不能把电机局部保护等同于全车安全；需负责人确认硬件 NC1/NC2 并决定后续独立安全整改。  
- **F13 电机不动未定位**：必须先用 STATUS 区分门控（PE2/供电/局部 latch/权限）与硬件（PWM/方向/STBY/VM/TB6612/接线）；在确认前不得把“电机无动作”归因于代码或电池单一方面，也不得继续带载试错。**优先排查 PE2 gate**：V1.5.3 对 PE2 仅显示，本轮新增“PE2 活动即锁存电机”的门控；若 NC2 未接/接触不良，会在 ARM 后出现“舵机正常、电机始终不动”。但这只是排查顺序，不是已证结论。  
- 现有 `FAULT_STALL/FAULT_ENCODER` 被复用为局部锁存（驱动失败按 STALL 类别显示），未新增故障位以保持旧主机兼容；驱动失败显示可能不精确。  
- `encoder_watch` 为 1 s 无反馈保护、chassis 仍有共享高占空守卫（未移植 V1.5.4 的每轮 stall 预算）；单轮未驱动误判已修正，但共享热负荷限制仍可能在单轮高占空时同时停两轮。  
- 真实 IWDG/HardFault、栈高水位、ADC/IMU 阻塞预算、VM/5 V 电流、30 min 未验证。  
- 1.5.4.1 独立源码/产物未找到，已记录待追溯；未把 1.5.4.2 问题归给它。  
- 旧 PC/Android 只显示 VERSION 三段 1.5.4；完整 1.5.4.3 在 LCD/HEX 名/manifest；不伪造新 APK 或 PC 版本。

## 7. 入口

- 成功基线/事故审计：[`V1.5.4.3_MOTOR_AUDIT.md`](V1.5.4.3_MOTOR_AUDIT.md)
- 人工验证顺序：[`V1.5.4.3_MANUAL_VERIFICATION.md`](V1.5.4.3_MANUAL_VERIFICATION.md)
- 实际测试报告：[`TEST_REPORT.md`](TEST_REPORT.md) §9
- 交付清单：[`V1.5.4.3_RELEASE_MANIFEST.md`](V1.5.4.3_RELEASE_MANIFEST.md)
- Codex 入口：[`CODEX_V1.5.4.3_READONLY_REVIEW.md`](CODEX_V1.5.4.3_READONLY_REVIEW.md)
- 硬件依据：[`../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md`](../机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md)（SHA-256 `1C8358F3...5DBEA94`；本轮未改）
