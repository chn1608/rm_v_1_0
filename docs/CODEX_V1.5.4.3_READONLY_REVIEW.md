# Codex 只读审查入口 · V1.5.4.3

> **只读审查；禁止修改/提交/烧录/上电/ARM/驱动真实输出。** 审查范围以分支 `motor/v1.5.4.3-clean`
> 相对 `0949ca7658762f6aac0b690fa0044cd579b51ecf` 的 diff 为准。代码提交 `79f36e5`；文档/产物追加提交视 branch tip。
> 工作树：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean`。**不要审查或使用 `motor/v1.5.4` / `motor/v1.5.4.2-recovery` 作为母版。**

## 1. 先看什么

1. `git diff 0949ca7..HEAD -- chen_bot_v_1_0/Firmware`；确认没有 ADC/NVM/servo/relay/通信重构或 V1.5.4.2 PowerMonitor/SYS_DIAG 代码。
2. `docs/V1.5.4.3_MOTOR_AUDIT.md`（F01–F13、差异矩阵、HAL EOS 机制、现场边界）。
3. `chen_bot_v_1_0/Firmware/APP/app.c`（局部锁存、最终输出仲裁、请求 epoch/session、STOP 清队列）。
4. `chen_bot_v_1_0/Firmware/BSP/board.c`（motor set/enable 返回、STBY/CCR 顺序、自由运行编码器、SIM PWM 隔离）。
5. `chen_bot_v_1_0/Tests/test_motor_app.c`、`Tests/test_core.c`、`Tests/fake_motor_bsp.c` 与 `Tools/build.py`。
6. `docs/V1.5.4.3_MANUAL_VERIFICATION.md`（T17/T18 只由负责人执行）。

## 2. 需要重点审查的问题

- 是否仍从成功 ADC 路径读取电压，启动/急停/STOP/断链/电源越界的全局安全是否未被 V1.5.4.3 破坏？  
- 电机局部锁存是否真的只停电机而保留 owner/session/舵机？`FAULT_STALL/FAULT_ENCODER` 复用是否有未预期的全局副作用？  
- 供电无效/PE2 开路时 `motor_fault_set` 的锁存与 `safety_step` 的 200 ms 死手、10 s 断链、`safety_motion` 拒绝是否构成不可恢复/死锁？  
- 最终输出顺序是否在所有路径保证“先 STBY 低，再零 CCR/方向”；PWM 正常路径是否“先 CCR/方向，再 STBY 高”；失败返回是否覆盖 `board_motor_set`、`board_motor_enable`、设备空/失败？  
- `board_motor_set` 的 ±1000 范围/CCR 映射/方向翻转防护是否可能产生非法 PWM 或残留输出？  
- 自由运行编码器差值与 `board_encoder_reset_total()`、TIM3/TIM4 CNT 回绕、首拍 seed、RPM 符号/低速是否一致？  
- STOP/失权清队列、epoch/session 检查、ARM/MOTION 同批是否可能丢合法新命令或放过旧命令？每拍 8 条是否饿死通信/DISARM/STOP 之外的请求？  
- SIM `board_pwm_init` 提前返回是否导致其他模块依赖的 `pwm_ready`/安全输入/舵机输出异常？BENCH/RUN 是否仍完整初始化？  
- LCD 四段 V1.5.4.3 与三段 VERSION 1/5/4 是否兼容旧 PC/Android；是否错误宣称新协议/新诊断？  
- 测试是否真实覆盖失败、边界、旧 session、STOP 顺序；是否把 fake-BSP 结果外推成实物证据？

## 3. 已关闭/已知边界（不要重复误报）

- **H04/F06**：V1.5.4.2 的 `EOS` postcheck 与 hard1 HAL `HAL_ADC_PollForConversion` 在 `LowPowerAutoWait=0` 时清除 `EOC|EOS` 的语义冲突已由源码和 host 桩证明；V1.5.4.3 保持成功 ADC 原样。  
- **F07–F10**：负责人读档已确认成功 V1.5.3 下电压读取、继电器、舵机使能、实际运动和回传恢复；不等于电池/电机/整车安全验收。  
- **F05**：12 V→4 V 真实原因未闭合，不能断言是电池、ADC 或单纯显示；必须独立测量。  
- **V1.5.4.1**：无独立可追溯源码/产物记录；不拿 V1.5.4.2 代替。  
- **T17/T18**：真实烧录/上电/ARM/电机/舵机/PE2/K1/K2/SWD 未执行；任何“已通过”只指 host/ARM/Keil/PC/Android 软件层面。  
- **2026-12-15 23:13 现场更正（F12/F13）**：桌面新路径 V1.5.4.3 候选已由负责人测试，遥控使能、舵机角度控制成功；**电机仍不动**。此前基于旧根目录 V1.5.4.2 工程的失败反馈已撤回；审查 V1.5.4.3 时不要把旧工程结果混入。  
- 硬件阻断：PB5 CAN2_RX、PB4 LCD MISO、PB6/PB7、PC13–15、编码器输出/掉电、TB6612 端子顺序；在确认前不得电机带载。  
- 本轮没有新增 `FAULT_MOTOR`/MOTOR_DIAG/BUILD_INFO/SYS_DIAG；旧 PC/Android 仅显示 VERSION 三段 1.5.4，完整 1.5.4.3 见 LCD/HEX/manifest。  
- 未移植 V1.5.4 的 per-wheel stall guard；保留 chassis 共享高占空守卫，局部 encoder watch 已按轮修正。

## 4. 产物/测试入口

- 产物哈希：`docs/V1.5.4.3_RELEASE_MANIFEST.md`（HEX `D24CBB...F05E1`、MAP `45E4FF...2D09B`、AXF `2EEE14...3BB1A`、BIN `E3DE94...BB083`）。  
- 测试结果：`docs/TEST_REPORT.md` §9；host `tests.exe`/`tests_sim.exe`/`tests_motor_app.exe`；ARM `--profile all`；Keil RUN 0/0；PC 40；Android 向量 5 + BLE 策略。  
- 若发现安全关键缺陷，请给出文件:行、触发条件、最小修复建议和应补测试；**只读，不自行提交/烧录**。
