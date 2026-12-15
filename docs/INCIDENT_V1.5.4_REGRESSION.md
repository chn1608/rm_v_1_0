# V1.5.4 严重回归事故调查与 V1.5.4.2 修复证据

状态：**软件原因已确认的部分与无法证实的部分分开记录**。本文件不把现场推测写成根因，也不声称主控、电池、舵机或电机已经恢复实物功能。  
输入：成功冻结源码 `0949ca7`（tag `servo-release-20261215`）、故障分支 `motor/v1.5.4` = `c4d1c52`、现场报告与截图、2026-12-15 本地只读备份。  
限制：没有独立万用表、电池单节电压、精确时间序列、完整故障日志、ST-Link 错误原文或故障时板载镜像读取。

## 1. 证据等级定义

| 等级 | 含义 |
|---|---|
| E1 源码确认 | 差异/代码路径在冻结版与故障版 diff 中可直接核对 |
| E2 主机模拟确认 | 用真实 app/safety/ADC 逻辑与 fake BSP/FreeRTOS 复现，未接真实硬件 |
| E3 现场报告 | 负责人描述/截图；只能证明显示或人工观察，不能替代独立测量 |
| E4 独立实测 | 万用表/示波器/电池检测仪/ST-Link 读取等；**本轮没有新增** |
| E5 未验证 | 只能列为待现场确认，不能写成结论 |

## 2. 先给结论（分层）

### 2.1 软件层面已确认、可解释“故障无法解除/不能 ARM/舵机失能”的缺陷

1. **V1.5.4 把电压无效/越界做成了每 5 ms 重复触发的全局硬故障**：`safety_step()` 在 `!in.voltage_valid` 与 `!in.power_ok` 两个分支都调用 `safety_trip(FAULT_POWER)`；`gather_inputs()` 使用当周期采样。启动阶段没有独立“测量等待”状态，也没有电压恢复窗口；PE3 清除后，只要下一次采样仍无效/越界，同周期/下一周期立即重新锁存。证据：E1、E2。  
   位置（故障版 `c4d1c52`）：`Firmware/APP/app.c:386`、`Firmware/Control/safety.c:169`（分支在 194–202 行附近）。  
   现场报告中的约 4 V 仍需 H10/H04 独立验证；V1.5.4 的 5.35 V 截图会让该路径进入 `FAULT_POWER`，从而撤销所有 owner，舵机授权自然丢失。  
2. **PE3 在 V1.5.4 从“硬故障清除”扩大成启动/复位/急停释放的通用前提**：`safety_reenable()` 与 boot/estop 路径设置 `reenable_required`，`safety_arm()` 受此约束。现场“解除后立即复现/无法 ARM”与这种重复确认和实时故障环一致。证据：E1、E2。  
3. **V1.5.4 首次把历史 NVM 参数真正写回运行参数**：`param_store_load()` 新增 `if (found) *params = best;`，而 V1.5.3 读取但未应用。若 Flash 中存在旧版/错误 `vbus_gain_milli`/`vbus_offset_mv`，V1.5.3 用名义 8864/0，V1.5.4 会用历史标定，导致显示电压整体偏移或异常；**固定增益/偏移只能造成固定偏差，不能单独解释数分钟持续下降**。证据：E1、E2（故障注入）、E3（显示）；持续下降仍需 H04/H10/H11 现场验证。  
4. **V1.5.4 在启动满扇区时自动擦除/压缩参数扇区**，且 NVM 无效记录可触发擦除；这会在现场证据采集前改变 Flash 内容，并可能丢掉唯一有效记录。软件审计确认；本轮**未执行任何现场擦除**。证据：E1。  
5. **电机局部故障被错误升级为全局故障**：stall/encoder 及电机驱动失败走 `safety_soft_fault()`/`safety_trip()`，撤销整个 session，连健康舵机也失去控制权。这与“电机开发后舵机失效”的**故障域混淆**方向一致（不是证明电压/电池正常）。证据：E1、E2。  
6. **启动可达性缺陷**：`main.c` 在 `pwm_ok` 失败时直接 `board_panic(PANIC_INIT)`；`board_panic()` 连续 >3 次永久 `WFI`（故障版），会关闭 HMI/串口/BLE 并使 LCD 无法点亮、调试路径受限。证据：E1；现场 LCD 不亮仍可能同时由真实供电崩溃导致，不能只用软件解释。  
7. **ADC 驱动没有错误标志/raw/年龄/错误计数**，并且在 OVR/超时/rank 异常时未把数据明确标为无效；V1.5.3 同样存在此审计缺口，不能仅凭 V1.5.4 版本差异把原始值下降归因于它。证据：E1；本轮增加诊断，不改变分压/通道/阈值。  
8. **PC 与 LCD 消费同一 `Snapshot`，不是两个独立电压表**；两者同步只能证明同源显示一致。证据：E1、E3。

### 2.2 现场事实与尚未证实的原因

- **为什么电压会从约 12 V 数分钟缓降到约 4 V**：目前没有 E4 证据，不能归因。候选：真实电池/电源路径压降或持续过放（H10）、ADC 原始值/参考/采样链漂移（H04）、历史 NVM 校准（H03，仅偏移）、软件错误负载/GPIO/反灌（H11，未证实）等。V1.5.4 改动中没有发现“主动拉低电池”的确定软件路径；不能因此排除真实供电问题是并发/后续原因。  
- **为什么最终 LCD 不亮、ST-Link 无法烧录**：优先检查真实 VIN/5V/3.3V、NRST、SWD 接线与目标电压；软件 `board_panic`/WFI/IWDG 只能解释主控不自检/无 LCD，不能解释外部 ST-Link 在目标供电正常时完全无法连接。二者都可能存在。  
- **为什么舵机失效**：软件上由全局 `FAULT_POWER`、全局故障（含电机局部故障错误升级）、PE3/PE2 策略及无法 ARM 共同解释；不能证明硬件舵机/PE9/TIM1 已损坏。  
- **为什么不能解除故障**：软件上由“实时电压故障每 5 ms 重新锁存 + PE3 清除后立即再锁 + 启动/急停 PE3 策略 + 故障后不回到 ARM”解释。

### 2.3 本轮不能宣称的结论

- 不能宣称电池/电源硬件正常或损坏；不能宣称电机/编码器没有新增硬件故障；不能宣称主板已恢复、舵机已重新实测或 ST-Link 可烧录。  
- 不能宣称 4 V 是软件直接造成的；也不能宣称软件完全无关。  
- 不能宣称真实 ADC raw 已修复/已测得；只能声明诊断已增加、校准信任策略已改为名义默认。  

## 3. H01–H12 逐项对照

| ID | 证据/源码结论 | 本轮措施 | 测试/状态 |
|---|---|---|---|
| H01 | **E1** V1.5.4 `safety_step()` 对无效/越界直接 `FAULT_POWER`，无启动等待/恢复窗口；`safety_trip` 每 tick 重入（trip_count 也会重复计数） | 新增 `PowerMonitor`：500 ms 有界启动等待、20 ms 无效宽限、100 ms 稳定恢复；首因只记一次、计数饱和；自动回 STANDBY 不自动 ARM | E2 T01/T02/T03；主机 `test_power_monitor` |
| H02 | **E1** PE2 实时联锁 + boot/estop PE3 强制策略，和 V1.5.3 成功路径不同 | PE2 保留实时联锁；释放自动回 STANDBY（不自动 ARM、无需 PE3）；PE3 仅清硬故障；活动态拒绝 PE3 | E2 T06、`test_safety_estop` |
| H03 | **E1** `param_store_load` 新增回写；V1.5.4 满扇区启动压缩/擦除 | schema v3；v2 记录保留但不自动应用；无自动擦除/压缩；满扇区只读/拒绝保存并报告；电压改用名义 8864/0，标定待人工确认 | E2 参数扫描测试；未执行现场 Flash 写/擦 |
| H04 | **E1** ADC 驱动未检查 OVR/EOS/启动/超时计数；V1.5.3 同样缺失 | 保留 PC4/PA5、固定 rank、分压和阈值；增加 OVR/EOC/EOS/start/poll 错误计数、raw/年龄/连续计数；失败样本不更新缓存，不发布假有效 | E2 T02；T03；主机 fake 计数；真实 raw 待现场 |
| H05 | **E1** 固定标定误差可造成固定偏差，不能单独造成趋势；V1.5.4 会应用旧 NVM 标定 | 应用名义增益/偏移，记录 `nvm_calibration_ignored`；SYS_DIAG 显示 raw/gain/offset/年龄 | E2 T04；现场仍需独立测量 |
| H06 | **E1** 重复 `safety_step` 重锁 + 无首因；本版修复前无界反复触发 | 首因/时间记录；同故障不重复计数；PowerMonitor 稳定窗口；SYS_DIAG 暴露首因/计数；输出仍 fail-closed | E2 T01/T03/T06/T07 |
| H07 | **E1** `main.c` PWM 失败即 panic；>3 panic 永久 WFI；本版扫描到 IWDG/掉电调试风险 | PWM/自检失败不再阻止 LCD/PC/BLE/app 启动；ARM 拒绝；panic >3 进入输出关闭、看门狗受控的 park（仅此状态喂狗）；增栈；文档要求现场查真实供电/NRST/SWD | E2 T10；HardFault/真实 IWDG 仍待实物 |
| H08 | **E1/E3** V1.5.4 电机/编码器 GPIO/定时器改动仍需逐针、连接器、反灌确认；本轮未接线改线 | 无引脚/接线改动；保持硬件阻断清单；无动力软件开发；要求负责人限流、无动力测量 | 未验证，见 HARDWARE_TODO |
| H09 | **E1** stall/encoder/电机驱动失败被升级为全局故障 | 新增 `FAULT_MOTOR` 局部域；只清电机命令/底盘、不撤 session/舵机；STOP/ARM 清局部锁存；电源/急停仍全局 | E2 T07；主机 `test_motor_fault_isolation` |
| H10 | **E3** 无独立电池/电源测量；4S 总压 4 V 若为真则严重过放 | 不改变欠压/过压阈值；不靠放宽保护绕过；恢复步骤先断电独立测量，异常电池停用 | 未验证，列为现场第一优先 |
| H11 | **E1/E3** 未发现 V1.5.4 在未 ARM 时新增高电平输出路径；但 GPIO 冲突/反灌/驱动过载无独立测量 | 输出仲裁保持 STBY 先低/命令清零；PE2/电源故障断电；fake 输出顺序测试；要求无动力逐针测量 | 部分 E2；真实电流/温升未验证 |
| H12 | **E1** PC/LCD 同源 Snapshot，非独立表 | 文档明确；SYS_DIAG 只读增加原始值/年龄/错误计数，禁止称为独立测量 | E2；现场需要外部测量 |

## 4. 故障传播与恢复（V1.5.4.2 设计）

```
上电/复位
  -> SELF_TEST
      |-- 安全输出且 PWM 就绪，links/LCD 可用 --> STANDBY
      |-- 关键电源输出失败/PWM 失败 --> FAULT(SELF_TEST/WATCHDOG)  （LCD/PC/BLE 仍启动）
  STANDBY
      |-- 500 ms 内无有效母线样本 --> FAULT(POWER)  （不永久锁死，不要求 PE3）
      |-- 有效稳定 --> ARM（需要有效且稳定母线、PE2 健康、输出就绪）
      |-- PE2 开 --> ESTOP（实时，自动回 STANDBY）
  ACTIVE
      |-- 非零 MOTION 200 ms 超时 --> soft TIMEOUT，回 STANDBY（可重新 ARM）
      |-- 电压无效超过 20 ms / 越界 / PE2 开 --> 撤销输出；POWER/ESTOP 是实时条件
      |-- 10 s 链路丢失 --> FAULT_LINK（PE3 清）
      |-- 电机驱动/stall/encoder --> FAULT_MOTOR（停电机，保舵机与 owner）
      |-- 控制循环超时 --> soft OVERRUN（回 STANDBY，可重新 ARM）
      |-- STOP/DISARM --> STANDBY，清软/局部故障，不要求 PE3
  FAULT（仅硬故障：LINK/WATCHDOG/DEVICE/SELF_TEST 等）
      |-- 原因排除且供电有效稳定后按 PE3 --> STANDBY（不自动 ARM）
```

关键点：
- 实时条件（PE2、母线）不需要 PE3 解除；自动回待机但**绝不自动 ARM/重放旧命令**。
- 硬故障（IWDG/boot、10 s 断链、设备/输出、自检）仍需 PE3；PE3 只在非活动、PE2 健康、供电有效稳定时接受。
- 电机局部故障不再杀死健康舵机；共享电源/急停/主控完整性仍是全局。
- 所有保护仍 fail-closed；本轮没有提高过压上限或降低欠压下限。

## 5. 源码确认的缺陷位置

以下位置针对故障版 `c4d1c52`（`git show c4d1c52:<path>`）；修复版位置在 V1.5.4.2 分支：

| 文件/函数 | 故障版证据 | V1.5.4.2 处置 |
|---|---|---|
| `Firmware/APP/app.c` `gather_inputs()` | 386 行：每拍直接用 `battery` 判 `power_ok`，无等待/宽限/稳定 | `PowerMonitor` 接管；`gather_inputs()` 只复制状态 |
| `Firmware/Control/safety.c` `safety_step()` | 169 行起；无效/越界直接 `safety_trip(FAULT_POWER)`；PE2 分支设置 `reenable_required` | 实时条件与硬故障分离；PE2 释放自动回待机；PE3 仅硬故障 |
| `Firmware/Control/safety.c` `safety_reenable()` | 103 行；PE3 清除后同 tick/下一 tick 可再锁 | 只在非活动、真实条件健康时清硬故障；不自动 ARM |
| `Firmware/Service/param_store.c` `param_store_load()` | 147 行 `if (found) *params = best`；139/154 行自动 `flash_erase_sector` 压缩 | v3；legacy v2 保留不应用；无自动擦除/压缩 |
| `Firmware/main.c` `main()` | 91 行 `if (!pwm_ok) board_panic(PANIC_INIT)` | 不再 panic；启动 LCD/PC/BLE/app；自检失败进入 FAULT，ARM 拒绝 |
| `Firmware/BSP/board.c` `board_panic()` | 170 行；>3 次永久 WFI（且 IWDG 仍运行） | >3 次进入明确安全 park，输出关、仅 park 中受控喂狗；现场仍先查供电/SWD |
| `Firmware/BSP/board.c` ADC refresh | V1.5.3/V1.5.4 均无超时/OVR/EOS 计数，失败不更新缓存但缺少诊断 | 增加计数、raw、年龄、年龄未知哨兵；真实通道/阈值不变 |

## 6. 现场验证与复现命令

主机复现（不需要接板、不会驱动任何执行器）：

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0\chen_bot_v_1_0
python Tools\build.py host
python Tools\build.py arm --profile all
```

建议现场按 `docs/V1.5.4.2_RECOVERY_OPERATIONS.md` 执行，不直接运行故障版做带电对照。  
历史成功的只读证据入口：`C:\Users\33515\Desktop\rm_v_1_0_archives\rm_v_1_0_V1.5.3M1_SERVO_RELEASE_20261215.zip`（Hash 见 RELEASE_MANIFEST）。  
故障现场只读备份：`C:\Users\33515\Desktop\rm_v_1_0_archives\V1.5.4_FAULT_SCENE_20261215_1605.zip`。

## 7. 仍未闭合的风险

- 真实电池/电源路径与 ADC raw 时间序列（H04/H05/H10/H11）没有 E4 数据。  
- 真实 5 V/3.3 V、NRST、SWD、ST-Link 错误、LCD 背光/供电未测。  
- 真实 IWDG/HardFault、任务高水位、ADC 阻塞/MSP 栈未测；只有编译/主机 fake 证据。  
- 电机接线、PB4/PB5/PB6/PB7 与连接器、PC13–15 5V/BLE 供电等硬件阻断项仍未关闭；不进行电机带载。  
- 任何“主控恢复/舵机恢复/电池正常/硬件未损坏”的结论必须由负责人按恢复清单实际操作并记录后再写。
