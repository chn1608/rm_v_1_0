# 构建、烧录与调试指南 V1.5.4（附 V1.5.3 / V1.5.3M1 / Android M1a 冻结历史）

> **AI 不烧录、不带载、不做实测。** 本文只给可复现的步骤；所有实物操作由负责人执行。
> 不得把主机测试、构建或静态审查写成硬件/电机/真机已通过。

> **V1.5.4 范围（当前）**：固件 `1.5.4` + PC `V1.5.4` + Android `1.5.4`/code 13。恢复 RUN/BENCH 的 PE2 急停联锁、
> PE3 再使能、电压 fail-closed、按轮反馈堵转/共享预算、编码器与参数/NVM 修复；新增只读 `MOTOR_DIAG`/`BUILD_INFO`。
> **已执行**：主机 BENCH+RUN+SIM 测试、ARM 三 profile 编译、Keil RUN 重建（0 Error / 0 Warning）、PC 72 项测试、
> Android 7 向量 + `ProtocolV154Test` + BLE 策略测试与 APK 构建。**未执行**：烧录/读回、实物上电、电机带载、编码器标定、
> 闭环、温升/电流、30 min、PC/Android 真机与现场日志。详见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) 与
> [`TEST_REPORT.md`](TEST_REPORT.md) §10。

> **冻结历史（不随 V1.5.4 改变）**：2026-12-15 舵机控制正式冻结，tag `servo-release-20261215` → 源码 `0949ca7`；
> 冻结文档提交 `6511747`（当前 `main` / `maintenance/v1.5.3m1`）。冻结组合：固件 `1.5.3` + PC `V1.5.3M1` + Android `1.5.3M1a`（code 12）；
> 旧 HEX/APK/图保留。**V1.5.3 台架放宽策略（PE2 仅显示、PE3 不要求 ARM）已被 V1.5.4 取代，禁止当作现行安全设计。**
> 历史细节见 §7 与 [`CURRENT_STATE.md`](CURRENT_STATE.md) §0、[`TEST_REPORT.md`](TEST_REPORT.md) §9。

## 0. 构建依赖（不在 Git 内）

仓库不包含厂商库（体积 2.4 GB）。Keil 工程与脚本按相对路径引用：

    hard1/hard_lib_1/MC02_data/mc02_control/
      Core/Inc, Core/Src/system_stm32h7xx.c
      Drivers/STM32H7xx_HAL_Driver/{Inc,Src}
      Drivers/CMSIS/{Include,Device/ST/STM32H7xx/Include}
      Middlewares/Third_Party/FreeRTOS/Source{,/include,/portable/RVDS/ARM_CM4F}
      MDK-ARM/startup_stm32h723xx.s

缺失时 Keil 会报找不到头文件。把原厂 `mc02_control` 目录放回上述位置即可，无需改工程。
原厂手册、原理图、器件资料同样在 `hard1/` 下（只读）。

## 1. 构建

### 1.1 固件（Keil MDK-ARM，Arm Compiler 5，RUN）

```powershell
# 图形界面：打开 chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx，F7 编译
# 命令行（示例日志路径）：
D:\keil5\UV4\UV4.exe -r chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx -j0 -o build\v154_keil.log
```

- 产物：`build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex`；交付副本为 `MDK-ARM\chen_bot_v1.5.4.hex`
  （**新文件，不覆盖 `chen_bot_v1.5.3.hex`**）。
- 工程 Define：`STM32H723xx, USE_HAL_DRIVER, HSE_VALUE=24000000UL, CHEN_PROFILE=3, CHEN_FW_VERSION_STR="1.5.4"`。
  `keil_project.py` 的 Define 已同步；版本唯一来源仍是 `Firmware/Config/version.h`（1.5.4 / 完整串 `1.5.4`）。
- Scatter `Firmware/BSP/layout.sct` 把代码限制在扇区 0–6，扇区 7 留给参数。
- **本轮实际结果（已验证）**：Keil RUN 重建 **0 Error(s), 0 Warning(s)**；Code=68220、RO-data=10928、RW-data=180、ZI-data=25540。
  新 HEX `chen_bot_v1.5.4.hex`：223,178 B，SHA-256 `E0D089CC284A36F65596049C20196376C46909510BA33BF74231362152B4BF7D`；
  旧 `chen_bot_v1.5.3.hex`：209,220 B，SHA-256 仍 `A9B82E41…AD6E3A08`（未覆盖）。
- 注意：`Tools/build.py arm` 与 Keil 的优化/产物路径不同；Keil 数据只对应 Keil 工程构建，`build.py arm` 不生成交付 HEX。

### 1.2 三配置构建与主机测试（V1.5.4 起 host 为 BENCH+RUN+SIM）

```powershell
cd chen_bot_v_1_0
python Tools\build.py arm --profile all     # SIM / BENCH / RUN，armcc；产物 build\chen_bot_v_1_0\arm\<profile>\*.axf
python Tools\build.py host                  # 三个主机二进制：BENCH、RUN、SIM 契约
```

- **已验证**：本轮 `python Tools\build.py host` 通过，输出 `tests.exe`（`-DCHEN_PROFILE=2` BENCH）、`tests_run.exe`
  （`-DCHEN_PROFILE=3` RUN）、`tests_sim.exe`（`-DCHEN_PROFILE=1` SIM）。`test_core.c` 共 20 组：协议、参数、参数存储、安全 ARM/空闲、
  链路、PC 链路、急停、电压、舵机、底盘、堵转、反馈堵转、舵机整形、PID、速度环、按键、快照、`MOTOR_DIAG`/`BUILD_INFO`、调试服务。
- `test_sim_profile.c` 断言 SIM 不能 ARM/不能输出真实执行器；ARM 三 profile 编译通过。
- **测试缺口（未关闭）**：没有 fake-BSP/fake-HAL/FreeRTOS 桩的 `app.c` 控制链集成测试；`board.c` 只做编译/代码审查。
  “故障同周期、STOP/失权顺序、电源门控、本地 STOP、PARAM_SAVE 无预切”缺独立自动化回归（V1.5.4.1 优先）。

### 1.3 安卓 / 上位机

```powershell
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1     # 默认 chen_bot_v1.5.4.apk / code 13 / 1.5.4；旧 APK 不覆盖

# 纯 JVM：协议向量（7 条，读取 pc_host/vectors.txt）+ V1.5.4 协议 + BLE 策略
javac -encoding UTF-8 -d build\javatest src\com\chenbot\remote\Protocol.java src\com\chenbot\remote\BleSessionPolicy.java `
      test\com\chenbot\remote\ProtocolVectorTest.java test\com\chenbot\remote\ProtocolV154Test.java test\com\chenbot\remote\BleSessionPolicyTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest ..\pc_host\vectors.txt
java -cp build\javatest com.chenbot.remote.ProtocolV154Test
java -cp build\javatest com.chenbot.remote.BleSessionPolicyTest

cd ..\pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v   # 72 项
```

- **已验证（2026-12-15）**：
  - PC：**72/72 通过**（原 40 项保留 + 新增 32 项；含 V1.5.4 UI 联锁/PE3 提示回归；`test_protocol` 33、`test_vectors` 2、
    `test_gui_rx` 22、`test_m1_receive` 15）。原 40 项为 V1.5.3M1 历史基线。
  - Android：`ProtocolVectorTest` 7 向量通过；`ProtocolV154Test` 通过；`BleSessionPolicyTest` 通过；`build.ps1` 成功；
    `apksigner verify` 通过；`aapt2` 核对 `com.chenbot.remote` / code 13 / 1.5.4 / `chen_bot 遥控` / 无 Manifest 主题；
    `dexdump` 核对无 API 29/30 类引用、新协议类进入 dex。
    APK：`android/chen_bot_v1.5.4.apk`，**37,267 B**，SHA-256
    `5E7C75911650FDDBBFF8ADCCEB3CA9FF4B5A89FC0D39288BDF6BEB446AF4F7DC`（含 V1.5.4 UI 联锁提示修正；旧 `8BED…` 已作废）。
  - 旧 APK 未动：`chen_bot_v1.5.3.apk`（29,075 B，SHA `48EEDA…986681`）、`chen_bot_v1.5.3m1a.apk`（33,171 B，SHA `B1C235…E1631C`）。
- 细节与命令见 [`PC_HOST.md`](PC_HOST.md)、[`ANDROID.md`](ANDROID.md)、[`TEST_REPORT.md`](TEST_REPORT.md) §10.3/§10.4。
  `bench_latency.py` 的旧 40 样本数据是 V1.5.3M1 历史，**不是 V1.5.4 实测**。

### 1.4 重新生成 Keil 工程与图纸

```powershell
cd chen_bot_v_1_0
python Tools\keil_project.py        # 从 Tools/template 生成 uvprojx（Define 已 1.5.4）
python Tools\set_stlink_debugger.py # 强制 ST-Link V2
python Tools\wiring_diagram.py      # 生成 diag_photo/wiring_v1.5.4.*
python Tools\power_diagram.py       # 生成 diag_photo/power_distribution_v1.5.4.*
```

- V1.5.4 接线/引脚未变；图纸由并行任务补正/标注（TB6612 电流、UBEC、连接器、ULN/TB-2512/XT30、PC13–15 等），
  已生成 `diag_photo/wiring_v1.5.4.*` 与 `diag_photo/power_distribution_v1.5.4.*`（2026-12-15）；旧 `v1.5.3` 图保留、不覆盖。
  引用/截图前仍先核对文件名与版本，**不得把旧 `v1.5.3` 图当作 V1.5.4 图**；图纸用于接线/配电参考，不替代 §4.5 的实测确认。

## 2. 烧录与首启（负责人执行）

1. ST-Link V2 接 SWD：`P1.2=GND`、`P1.3=SWCLK`、`P1.4=SWDIO`；3.3 V 脚仅作参考，不要供电。
2. Keil → Options → Debug 已配置为 ST-LINKIII-KEIL_SWO，Flash 算法 `STM32H72x-73x_1024`。
3. Download（F8）烧 `chen_bot_v1.5.4.hex`（旧 `chen_bot_v1.5.3.hex` 保留，用于回滚重烧）。
4. 复位后 LCD 应显示 `V1.5.4`；`VERSION` 应答 1.5.4，`BUILD_INFO` 返回 `1.5.4`；`features` 预期 `0x007F37`
   （bit13/14）。若仍是 1.5.3，说明烧的是旧镜像。
5. **首启必须按 PE3**：上电/复位后 `reenable_required=true`，首次 ARM 会 `NAK 7`；确认 PE2 急停闭合、无硬故障后按一下 PE3
   （按下保持 ≥40 ms；PE3 清除 `reenable_required`，直到下次上电/硬故障/长断链/急停/链路恢复才再次要求），再 ARM。
   这是 V1.5.4 的正常流程，不是故障。`STATUS.flags2.1`（`reenable_ok`）只是 60 s 诊断位。
6. **RUN/BENCH 的 PE2 联锁**：PE2（NC2）断开即 `FAULT_ESTOP`、撤权、动力请求撤销；释放后需 PE3 再 ARM。
   未装急停的台架不要直接跑 RUN；BENCH 同样启用 PE2/PE3/电压策略（SIM 不监控、不输出）。
7. **不要为了版本一致去改 `version.h`/重命名旧 HEX**；V1.5.4 未烧录/读回验证，以上为操作步骤而非已执行结果。

> **V1.5.3M1/M1a 历史（冻结）**：M1/M1a 只改 PC/Android，不产生新固件，不重烧，不重命名 HEX；
> 板上是 1.5.3 时 PC 显示 `V1.5.3M1`、Android 为 `1.5.3M1a`/code 12。该组合已冻结，不并入 V1.5.4。

## 3. 参数表（22 项，`Config/params.c`）与生效/权限

| id | 名称 | 范围 | 默认 | 类别 | 单位 |
|---:|---|---|---:|---|---|
| 0 | telemetry_ms | 20–1000 | 50 | 运行 | ms |
| 1 | motor_limit | 100–1000 | 1000 | 安全 | ‰ |
| 2 | motor_ramp | 1–200 | 40 | 运行 | ‰/tick |
| 3 | reversal_ticks | **1–200** | 20 | 安全 | tick |
| 4 | servo_center_us | 1000–2000 | 1500 | 标定 | µs |
| 5 | servo_min_us | 500–1500 | 500 | 标定 | µs |
| 6 | servo_max_us | 1500–2500 | 2500 | 标定 | µs |
| 7 | servo_slew_us | 1–50 | 8 | 运行 | µs/tick |
| 8 | vbat_min_mv | 10000–16000 | 12000 | 安全 | mV |
| 9 | vbat_max_mv | 16000–18000 | 17400 | 安全 | mV |
| 10 | motion_timeout_ms | 50–1000 | 200 | 安全 | ms |
| 11 | link_timeout_ms | 200–5000 | 500 | 安全 | ms（有效下限 500） |
| 12 | arm_require_local | 0–1 | 1 | 安全 | —（遗留） |
| 13 | vbus_gain_milli | 5000–15000 | 8864 | 标定 | mV/count×1000 |
| 14 | vbus_offset_mv | −2000–2000 | 0 | 标定 | mV |
| 15 | speed_loop | 0–1 | 0 | 安全 | — |
| 16 | motor_max_rpm | 20–1000 | 150 | 标定 | rpm |
| 17 | pid_kp | 0–20000 | 1200 | 标定 | ×1000 |
| 18 | pid_ki | 0–20000 | 400 | 标定 | ×1000 |
| 19 | pid_kd | 0–20000 | 0 | 标定 | ×1000 |
| 20 | stall_pwm | 200–1000 | 700 | 安全 | ‰ |
| 21 | stall_ms | **200–2000** | 2000 | 安全 | ms |

- V1.5.4 未新增/删除参数：22 项，记录版本 **2**，128 B/记录，扇区 7。`reversal_ticks` 下限改 1（禁止用 0 关闭换向保持）；
  `stall_ms` 上限改 2000（不得延长到 2 s 以上）。旧记录（版本 1）仍被拒绝。
- V1.5.1 已删除 `k1/k2_gain/offset`（PA4/PA6 无回读通道）；K1/K2 状态只剩命令意图。
- 默认增益 8864 = 3300 mV × 11 ÷ 4095 × 1000（11 倍分压、3.3 V 参考理论值）；**未做两点标定前读数标记 `uncalibrated`**。

### 3.1 参数生效时机与维护入口（V1.5.4，如实）

**当前没有任何发布 UI 能编辑参数**：PC GUI 无参数界面、Android 无参数界面、LCD 无参数菜单；固件 `DebugService.maintenance`
从未置位。因此 22 项参数实际停留在默认值或既有 Flash 记录；`PARAM_SET` 只是协议能力，**不是已交付的维护功能**。
安全/标定类参数在 PC/BLE 上会被拒绝（`NAK 1`）；PC 仅能写运行时类，BLE 运行时类可写（需自备脚本/测试客户端），
发布 GUI 未暴露。

| 参数 | 类别 | 写入条件 | 生效时机（V1.5.4） |
|---|---|---|---|
| telemetry_ms (0) | 运行 | 任意状态 | 实时：遥测任务周期；健康窗口 `max(ms+100, 300)` |
| motor_ramp (2) | 运行 | 任意状态 | 实时：`chassis_configure` |
| servo_slew_us (7) | 运行 | 任意状态 | 实时：`servo_set_slew`（不重置当前脉宽） |
| vbat_min/max (8,9) | 安全 | 停机 | 写后控制步实时读取；有效过压 = `min(17500, vbat_max)` |
| motion_timeout_ms (10) | 安全 | 停机 | 写后控制步实时读取（MOTION 死手/过期判定） |
| link_timeout_ms (11) | 安全 | 停机 | 写后控制步实时读取，有效下限 500 ms；10 s 丢失固定 |
| motor_limit (1) | 安全 | 停机 | 停机时应用（限幅/换向/堵转阈值不得超过限幅） |
| reversal_ticks (3) | 安全 | 停机 | 停机时应用（最小 1） |
| stall_pwm (20)、stall_ms (21) | 安全 | 停机 | 停机时应用（有效阈值 `min(stall_pwm, motor_limit)`） |
| vbus_gain_milli、vbus_offset_mv (13,14) | 标定 | 停机 | 停机时应用（或下次启动） |
| speed_loop (15)、motor_max_rpm (16)、pid_kp/ki/kd (17–19) | 安全/标定 | 停机 | 停机时应用（闭环默认关闭） |
| servo_center/min/max_us (4–6) | 标定 | 停机 | **当前仅存储/校验，不参与控制、不热应用**；`ServoCal` 仍取 `BOARD_SERVO_*` 常量；待 V1.5.4.1 接入。不要声称重启/ARM 后生效 |
| arm_require_local (12) | 安全 | 停机 | 遗留：仅参与 `local_ack` 计算；不构成远程 ARM 旁路，无实际放宽效果 |

- `PARAM_SAVE`：**仅停机时接受**（活动态 `NAK 6` 且无输出副作用）；停机时先经安全路径清动力请求，再校验并**追加**写 Flash；
  不再“预切动力”，运行时不擦除。满扇区在下次启动、IWDG 启动前压缩；`param_store_load` 已把最新有效记录真正回写并处理脏槽。
- `link_timeout_ms` 范围虽为 200–5000，但有效下限 500 ms（`CHEN_LINK_DEGRADE_MS`）；`motion_timeout_ms` 为 50–1000 ms。
- 参数/维护面仍缺 V1.5.4.1：可抵达的本地面板维护入口、伺服三参数接入、`arm_require_local` 最终语义、NVM 满扇区/掉电注入。

## 4. 标定与台架流程（需实物；全部未执行）

> **前置硬件门禁**：在 PB5/PB4 连接器与 PC13–15 供电确认前，**不得进行电机带载测试**（见 §4.5）。
> 本节步骤是待执行清单，不是已完成记录；不得把计算值/设计值写成实测。

### 4.1 母线电压与过压门槛

1. 万用表实测母线电压 V1；读 `STATUS` 的 `bus_mv`（或原始计数，经调试口/等效推算）M1。
2. 换明显不同的电压（如可调电源 12.0 V），记 V2/M2。
3. `gain_milli = (V2−V1)×1000 / (M2_raw−M1_raw)`，`offset_mv = V1 − M1_raw×gain/1000`。
4. 写 `vbus_gain_milli` / `vbus_offset_mv`（需停机 + 维护权限），`PARAM_SAVE` 持久化。
   **当前没有可达维护 UI，`maintenance` 从未置位 → 这步暂不可通过发布接口完成**；需要后续维护入口/测试客户端。
5. 复测误差目标 <2%。**当前未标定**，读数数据源应为 `uncalibrated`；不得声称已标定或 16800 已生效。

**过压有效值**：`power_ok` 要求 `bus_mv <= BOARD_VBAT_OVERVOLT_MV(17500)` **且** `bus_mv <= PARAM_VBAT_MAX_MV`（默认 17400），
即当前有效上限 = **17400 mV**；欠压 = `vbat_min_mv` 默认 12000 mV。V3.2 目标是在标定后收紧到 **16800 mV**。
V1.5.4 电压为 **fail-closed**：本周期采样缺失/无效/越界即 `FAULT_POWER`（ARM 同样要求有效采样）；`BENCH` 与 `RUN` 同策略。
K1/K2 无回读通道（V3.2 C01），没有这两项标定；STATUS 40/42 恒 `0xFFFF`。

### 4.2 舵机中位与限位（冻结路径；参数当前未接入）

1. 舵机路径保持 V1.5.3 冻结成功语义（PE9/TIM1、1500 µs 中位、500–2500 µs 限幅、8 µs/tick 斜坡、300 ms 保持）；V1.5.4 未新增舵机实测。
2. `servo_center_us`/`servo_min_us`/`servo_max_us`（4–6）**当前只存储/校验，不改变输出**；`ServoCal` 仍由 `BOARD_SERVO_*` 常量构造。
   因此 `PARAM_SET` 写这三项不会让舵机限位/中位变化（且当前也无维护入口）；待 V1.5.4.1 接入后再按原步骤标定：
   只给舵机上电（K2 闭合、K1 断开）→ 发 `SERVO 1500` 确认机械中位 → 20 µs 步进找不顶限位的 min/max → 保存并复测。
3. 不得把 `servo_us`（软件计算）当作机械位置反馈；LD-220MG 无位置线。

### 4.3 速度环（默认关闭）

1. 先完成 §4.4 编码器计数/方向/低速阈值标定；否则闭环没有可信反馈。
2. 空载、车轮悬空，开环给 200/400/600/800/1000 ‰，记录稳定 rpm → 拟合 `motor_max_rpm`。
3. 置 `speed_loop=1`（默认 0；需停机 + 维护入口，当前无 UI），从小 `pid_kp`（如 300）逐步加到不振荡。
4. **V1.5.4 闭环失效行为**：闭环使能后，反馈无效/编码器未就绪会**停止输出并报 `FAULT_ENCODER`**（不再静默退回开环）；
   只有显式 `speed_loop=0` 才是开环直通。未调参、未带载验证前不要开闭环跑车。

### 4.4 编码器标定、堵转与电机台架（待执行清单）

**编码器标定步骤（需先关闭 PB5/PB4 硬件阻断）**

1. 断电/上电查 PB5（CAN2_RX/U3 收发器）与 PB4（LCD SPI1_MISO）是否被驱动/争用；查 PB6/PB7 与 CAN2/摄像头连接器的实际接线；
   查编码器输出类型（开集/推挽）、上拉电平/串阻、掉电电平（见 §4.5）。
2. 车轮悬空、无动力或安全限幅下：手转左/右轮一圈，读 `MOTOR_DIAG` 的 `left/right_enc_total` 与 `left/right_enc_delta`，
   核对每圈计数与 **4680 counts/rev 设计值**的偏差；记录实际每圈计数（当前固件无标定参数，先形成 V1.5.4.1 标定输入）。
3. 正转/反转各若干圈：记录 `enc_total` 符号与 `left/right_dir`/轮子实际方向；**方向符号与每圈计数未标定**，不要假定负值=倒车。
4. 示波器看 TIM3/TIM4 输入与滤波：V1.5.4 为 `CKD=DIV4` + ICxF=15（按 RM 计算约 **4.27 µs**，待实测；冻结版为 DIV1+滤波 4 ≈50 ns）。
   检查低速无丢计数、高速无混叠、回绕（自由运行 16 位差值）正常、掉电/断开不误计数。
5. 观察 `flags3.encoder_ready`、flags bit6/7（每轮 RPM 有效）、`left/right_encoder_invalid`；RPM 在 ≥20 ms 窗口后有效，
   **零转速也是有效值**，不能只凭 valid 判断“在转/断线”；低速阈值（当前 `BOARD_STALL_RPM_EPSILON=5 rpm`）需台架确认。
6. 记录 `MOTOR_DIAG` 的 `enc_delta`/`enc_total`、`guard_tripped`、`stall_ms`、`shared_budget_ms` 作为后续堵转/闭环基线。

**堵转/高占空台架（默认阈值，不要为提高转速而放宽）**

- 按轮反馈堵转：输出 ≥ **200‰** 才监控（更低不进入反馈堵转；200‰ 以上低占空也监控）；启动/换向有 **200 ms 宽限**；
  宽限后有效 RPM 绝对值 ≤5 rpm（**有效零速**）或反馈无效，持续默认 **2000 ms** → 触发：有效零速报 `FAULT_STALL`，
  无效反馈报 `FAULT_ENCODER`；`PARAM_STALL_MS` 上限 2000。宽限/阈值需台架确认。
- 高占空守卫：输出 ≥ `stall_pwm`（默认 700‰，有效阈值不超过 `motor_limit`）：单轮高占空计时达到 `stall_ms`（默认 2000 ms；
  ≥阈值累计、低于阈值递减）或 10 s 窗口内单轮累计 ≥5000 ms 或**双轮合计** ≥5000 ms 触发 `FAULT_STALL`；ARM/STOP/故障释放 latch，
  但**保留滚动预算**，重新 ARM 不能绕过预算。默认值待实车堵转/温升确认。
- 换向：方向切换必须过零并保持 `reversal_ticks`（默认 20 tick = 100 ms，最小 1）；STOP/故障清零斜坡但仍保留 `last_direction`，快速反向仍遵守换向保持。
- 输出顺序：正常驱动先写命令再使能 STBY；STOP/故障先断 STBY 再清零 CCR/方向；直接换向调用也有 STBY 低 + CCR 清零 + UG 防御。
  STBY/VM/VCC、20 kHz 波形、方向、换向、端子顺序全部**未实测**。
- 闭环：见 §4.3；默认关闭，未调参不启用。

### 4.5 硬件确认阻断项（负责人执行；全部未完成）

| 项 | 待确认内容 | 状态 |
|---|---|---|
| PB5 = CAN2_RX（U3 收发器） | 左编码器 E1B 与 CAN2_RX/U3 是否冲突；断电/上电测 PB5、查 U3 贴装/STBY、手转左轮读 TIM3 | **未做** |
| PB4 = LCD SPI1_MISO | PB4 与 LCD 模块 MISO 是否争用；查 LCD pin/波形、查 PB6/PB7 实际接线 | **未做** |
| PC13–15 / 可控 5V / BLE 供电 | 旧电源控制焊盘（`BOARD_FIXED_POWER_PINS`，当前推挽输出低）外部电路与输出类型/电平域；UART7 5V、PWM 排针 5V、24Pin VCC_5V、OUT1/2、BLE 供电脚；是否需使能 PC15 | **未做** |
| 编码器输出类型/电平/上拉/串阻 | 开集或推挽、5 V 容忍、掉电电平、上拉与串阻；掉电不误计数/无误倒灌 | **未做** |
| K1/K2/VM/VCC/STBY/TB6612 | 动作顺序 K2→100 ms→K1、K1→100 ms→K2；VM=5 V；无 K1/K2 反馈假设 | **未做** |
| PWM 波形/方向/换向 | PA0/PA2 20 kHz、1000‰=100%、无反向旧占空比、STOP 过零保持；示波器 | **未做** |
| 编码器计数/RPM/方向/滤波 | 手转一圈、正反转、低速、堵转、断线；每圈 counts、符号、4.27 µs 滤波、回绕 | **未做** |
| 开环/闭环/堵转/超时/断链/急停/PE3 | 台架空载/堵转/拔编码器/拔 BLE/PC；故障同周期断电、超时、断链、急停、再使能流程 | **未做** |
| 温升/电流/30 min | 热像/电流表/连续运行；无复位 | **未做** |
| V3.2 §10.4 G1–G5、§12.1 A-01–A-04 | 逐项测量记录与结论 | **未做** |

**在 PB5/PB4 连接器与供电确认前，不进行电机带载测试。** 硬件审计基础见 [`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md) §5。

## 5. 故障判读与 PE3 / STOP / 新诊断

### 5.1 PE3 再使能与 STOP 流程（V1.5.4）

| 场景 | 是否需要 PE3 | 说明 |
|---|---|---|
| 上电/复位后首次 ARM | **需要** | `reenable_required=true`；首次 ARM `NAK 7`；PE2 闭合、无硬故障后按 PE3（≥40 ms）；PE3 后不再因 60 s 过期重新要求 |
| 硬故障（self-test/interlock/link/device/power/param/comm/watchdog/nvm） | **需要** | 排除原因后按 PE3 清除，再 ARM；PE3 不能清仍打开的 PE2 |
| 急停（PE2 断开） | **需要** | 断开即 ESTOP/断电；旋出急停（PE2 闭合）→ PE3 → ARM；PE2 仍开时 PE3 无效 |
| 长断链 10 s（`FAULT_LINK`） | **需要** | 已断电锁存；恢复链路后 PE3 → ARM |
| 链路降级后恢复（500 ms–10 s 内重连） | **需要** | 降级时 PWM 已归零、动力保持；恢复后 `reenable_required=true`，PE3 后再 ARM |
| 普通操作员 STOP / DISARM | **不需要** | 回到 STANDBY、动力请求撤销；可直接重新 ARM |
| 软故障（timeout/overrun/stall/encoder） | **不需要** | 清权限、回 STANDBY；远程会话保留动力请求，本地 owner 无 `link_watch` 时下一安全步清动力请求；下一次 ARM 清软故障位（STOP 不清软故障位，但不阻止 ARM） |
| 活动态按 PE3 | 拒绝 | 不会清状态/重放目标；先用 STOP/DISARM |

- PE3 去抖 40 ms；按下后清除 `reenable_required`（直到下次上电/复位、硬故障、长断链/链路恢复、急停释放才再次要求）；
  `STATUS.flags2.1`（`reenable_ok`）只是“PE3 已确认且未用”的 60 s 诊断位，**60 s 后该位归零但不会重新锁 ARM**；
  ARM 门槛是 `reenable_required`，不是该位。
- **STOP/DISARM 语义**：远端收到即回 `ACK 0`（表示已锁存，不是“已归零”）；控制任务下一 5 ms tick 执行
  `safety_stop`（撤权、清指令、清动力请求）、清请求队列并递增 epoch、清斜坡/PID/latch；最终仲裁先断 STBY 再清零。
  V1.5.4 中 `DISARM` 与 `STOP` 同义（都清 owner 与动力请求）；活动态 STOP 后 `reenable_required=false`。
  本地中键 STOP 走同一 `stop_latch`，任意 owner 生效、带外、不入环；本地按键动作不产生 BLE/PC 应答。
  远端 STOP 的 ACK 时序**未做真实并发压力测试**。
- **PC/Android 提示（已对齐）**：PC V1.5.4 `_fw_relaxed()` 只对固件 1.5.2/1.5.3 返回真；V1.5.4 显示“急停触发（联锁）”，
  STANDBY 提示“普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3”。Android 仅对 1.5.2/1.5.3 用放宽策略，
  V1.5.4 显示“急停 触发（联锁）”。PC 新增回归测试；1.5.3 固件仍显示旧的放宽提示（历史行为）。

### 5.2 新诊断命令与读取入口

- `MOTOR_DIAG 0x0F → 0x8F`（64 B layout 1）与 `BUILD_INFO 0x12 → 0x92`（16 B layout 1）；完整字段见
  [`PROTOCOL.md`](PROTOCOL.md) §14。**先看 `VERSION.features` bit13/bit14 再发**；旧固件不置位时不得发，收到 `NAK 3` 应停查并降级。
- PC V1.5.4：收到 VERSION 且 bit13 置位后自动查询一次 `MOTOR_DIAG`，并提供“查询电机诊断”按钮；bit14 时查询一次 `BUILD_INFO`，
  完整版本显示在页脚/日志。`MOTOR_DIAG` 摘要/详情含指令/输出/CCR/方向/STBY/K1K2 命令意图/堵转/预算/编码器/RPM 有效/闭环/拒绝码。
- Android V1.5.4：bit13 时 1 Hz 只读 `MOTOR_DIAG`；bit14 时每版本查询一次 `BUILD_INFO`（未应答 3 s 重试）；旧固件自动降级。
- 判读要点：CCR 是**命令回执**，不是示波器波形；K1/K2/STBY/方向是**命令意图**，无触点/位置反馈；`left/right_stall` 是反馈堵转，
  `left/right_budget` 是高占空/预算；`left/right_stall_ms` 是连续高占空计时（不是反馈堵转静默时间）；RPM 有效位只表示已攒满
  20 ms 窗口，零速也有效。详细字段语义见 PROTOCOL §14.1。
- 旧主机不发送新查询即可兼容；若收到未知 `0x8F`/`0x92` 应忽略/记录。新主机不得把查询应答误当命令 ACK。
- **只读参数/故障查询（V1.5.4 排障用）**：关闭 PC GUI/Android 串口占用后运行
  `cd pc_host; python read_params.py --port COM10 --params key`。它只发送 `VERSION/STATUS/FAULTS/PARAM_GET`，**不发送 ARM/MOTION/SERVO/PARAM_SET/PARAM_SAVE**；输出 `vbus_gain_milli`、`vbus_offset_mv`、`vbat_min/max`、`params_revision`、母线电压和故障字。
  用于排查“V1.5.3 电压正常、V1.5.4 电压异常”是否由 NVM 校准参数被首次应用引起；该工具尚未在真实硬件上执行，首次运行需负责人确认串口/端口。

### 5.3 故障判读表（V1.5.4）

| 现象 | 可能原因 | 处理 |
|---|---|---|
| 首启 ARM 返回 `NAK 7`（reenable） | 上电/复位后尚未按 PE3；或 PE2 断开/硬故障/断链恢复/急停释放 | 确认 PE2 闭合、无硬故障；按 PE3（≥40 ms）后再 ARM |
| 按了 PE3 仍 `NAK 7` | PE2 仍断开/急停未旋出；PE3 按在活动态（被拒）；或板上仍是需要 PE3 的旧状态/固件 | 先排除 PE2/故障；STOP/DISARM 后再按 PE3（≥40 ms）；看状态/故障字/flags2.1 与固件版本 |
| PE2 断开，状态 `ESTOP`、动力断开 | V1.5.4 恢复正常联锁（非故障） | 旋出急停（PE2 闭合）→ 按 PE3 → ARM；不要短接 PE2 绕过 |
| 普通 STOP 后可直接 ARM 却报 `NAK 7` | 实际发生了硬故障/链路恢复/急停，或按的是旧板/旧固件 | 看 `FAULT`/状态/flags2；确认固件 1.5.4；按 §5.1 处理 |
| `故障 0x0004`（link） | 断链 10 s，已断电锁存 | 重连后按 PE3 再 ARM |
| `故障 0x0008`（timeout） | 非零运动后 `motion_timeout_ms`（默认 200 ms）内无新 MOTION（V1.5.3 起空闲/零运动不计时） | 软故障：重新 ARM 即可；检查运动指令是否连续/参数是否被改小 |
| `故障 0x0800`（stall） | 按轮反馈堵转（≥200‰、200 ms 宽限、默认 2000 ms 零速/无效）或高占空守卫（≥700‰、连续 2000 ms/10 s 窗口 5000 ms，双轮合计）；**不是单一“满占空 2 s”** | 查卡轮/负载/供电/阈值与 `MOTOR_DIAG`（stall/budget/编码器）；软故障重新 ARM；ARM 不能清滚动预算 |
| `故障 0x0004` / `0x0040` 一起出现 | 断链 10 s + 母线无效/越界（fail-closed） | 查电源/ADC/线束与电压窗口；清理后 PE3 |
| `故障 0x1000`（encoder） | 闭环使能且反馈无效/编码器未就绪，或反馈堵转期间编码器无效 | 查编码器供电/接线/PB4/PB5 冲突；确认闭环默认关闭；无效反馈会停输出，不再静默开环 |
| `故障 0x0020`（estop） | PE2 断开锁存；释放后未 PE3 | 旋出急停 → PE3 → ARM |
| `故障 0x0080`（power） | 母线采样缺失/无效/越界；有效过压 17400 mV、欠压 12000 mV | 查采样/供电/参数；当前未标定，不要按 16800 宣传；ARM 也要求有效采样 |
| `故障 0x0200`（watchdog） | 上次是看门狗复位 | 查各任务健康位图/栈高水位；复位后需 PE3；属硬故障 |
| `NAK 5`（not-armed） | 没有有效 ARM 会话，或另一 owner 占用 | 先 ARM；换端先 STOP/DISARM；V1.5.4 空闲不 timeout |
| `NAK 6`（state） | 旧 session/epoch/超时请求；非 STANDBY；MOTION 序号/范围/状态被拒；PARAM_SAVE 活动态 | 重新 ARM/刷新指令；停机后保存；看 `MOTOR_DIAG.last_deny` |
| `NAK 1`（denied） | 权限不足（PC 写非运行时参数/BLE 无维护权限/链路未刷新等） | 当前参数维护入口未实现；见 §3.1；链路类先确认连接 |
| `NAK 2`（range） | 参数越界/耦合非法/类别不允许 | 查范围与耦合关系（如 servo min<center<max、vbat min<max、reversal≥1、stall≤2000） |
| `NAK 3`（unknown） | 旧固件收到 `0x0F`/`0x12`；未知命令/参数 | 新主机按功能位门控；旧固件停查新诊断并降级 |
| `NAK 7`（reenable） | 硬故障/急停/断链/链路恢复/首启未 PE3 | 按 §5.1；PE3 在 PE2 仍开/活动态时无效 |
| PC 标题 `V1.5.4`，固件行 `1.5.4 · RUN` | 正常 V1.5.4 组合 | 1.5.3 固件会显示 `1.5.3` 且新诊断不可用（降级） |
| 电机诊断按钮灰/“当前固件不支持” | 固件无 bit13（如 1.5.3）或未连接 | 正常降级；确认 `VERSION.features` 含 `0x2000`；V1.5.4 预期 `0x007F37` |
| 页脚无“固件完整版本” | 固件无 bit14 或 `BUILD_INFO` 未回 | 正常降级；查 `NAK`/日志；V1.5.4 应回 `1.5.4` |
| LCD `K1/K2 电压 N/A`、`继电器反馈 N/A` | V3.2 C01：PA4/PA6 无回读通道 | 正常，不是故障；K1/K2 只有命令意图 |
| `RST 0x12`（PIN+SOFT） | 烧录/调试复位正常记录 | 无需处理；故障位 0x40 未置 |
| 烧录后 LCD 仍 `V1.5.3` | 烧错旧 HEX/未复位 | 确认文件名与 SHA-256，重新烧 `chen_bot_v1.5.4.hex` |

### 5.4 PC 有线串口遥控（V1.5.4 快速步骤）

1. USB-UART 桥：桥 RX ← PA9(TX)，桥 TX → PA10(RX)，GND 共地；**桥 VCC 不接**；115200 8N1。
2. 关闭旧 GUI，运行 `pc_host\gui.py`（V1.5.4）选 COM 口；标题 `chen_bot V1.5.4 上位机`；顶部应显示 `固件 1.5.4 · RUN`、
   功能位 `0x007F37`；页脚含“固件完整版本 1.5.4”。
3. **PE3**：首次连接/上电后先按车上 PE3，再点 ARM；若状态为 `故障/急停`，按 §5.1 排除后按 PE3 再 ARM。
   STANDBY 时 GUI 提示“普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3”；急停行显示“联锁”。
4. ARM 后每 100 ms 自动发 `MOTION(0,0)`；`(0,0)` 不启动死手，空闲/松开方向不 timeout；方向键按住发非零、松开回 (0,0)。
5. 新诊断：连接后自动查一次 `MOTOR_DIAG`，也可点“查询电机诊断”；旧固件自动禁用并提示。`BUILD_INFO` 完整版本在页脚/日志。
6. STOP/断开/关闭窗口会发 STOP；`STOP` 与 `DISARM` 在固件同义。换端前先 STOP/DISARM；PC 占用时 BLE 不能直接操控。
7. 详细字段、延迟历史与权限见 [`PC_HOST.md`](PC_HOST.md)；事件日志保留真实 NAK（含历史 code 5）。

### 5.5 Android BLE（V1.5.4 快速步骤）

- 安装 `android\chen_bot_v1.5.4.apk`（1.5.4/13；同 debug 签名，可覆盖 1.5.3/10 或 M1a/12）；旧 APK 保留。
  应用标签 `chen_bot 遥控`；启动日志 `安卓 App V1.5.4（…只读诊断）`。
- 连接后顶部显示固件 V1.5.4、功能位（含电机诊断/构建信息）、构建版本 1.5.4；旧固件显示“固件未提供/当前固件不支持”。
- 200 ms STATUS 轮询 + ARM 后 100 ms 心跳；`MOTOR_DIAG` 仅 1 Hz 只读附加；`BUILD_INFO` 每版本一次（未回应 3 s 重试）。
- **PE3**：首启/硬故障/急停/长断链/链路恢复后先按 PE3 再按 ARM；普通 STOP/软故障可直接 ARM；V1.5.4 遥测显示“急停 触发（联锁）”。
- 控制权：PC/本地占用时按 ARM 弹“释放并接管”（先 DISARM、等 STANDBY 再 ARM）；切后台仅释放蓝牙自己的会话。
- **未执行真机启动/BLE/布局/诊断显示**；需负责人安装复测，提供机型/Android 版本/logcat（如闪退）。
- 细节/根因/历史见 [`ANDROID.md`](ANDROID.md) 与 [`android/README.md`](../android/README.md)。

## 6. 调试纪律

- 只用 `STATUS`/`HEALTH`/`VERSION`/`FAULTS`/`MOTOR_DIAG`/`BUILD_INFO` 观测，不额外加探针固件。
- 任何提高输出、改互锁、改超时的操作都必须走参数表并留下记录；当前参数维护入口未实现，**不要绕过安全层直接改代码/默认值**。
- 不得放宽 `stall_pwm`/`stall_ms`/`reversal_ticks`/电压窗口来“让电机转起来”；V1.5.4 的阈值不得高于电机限幅/安全上限。
- PB4/PB5/PC13–15/编码器输出类型等硬件阻断未关闭前不做电机带载；软硬件验证结论分别写进 `TEST_REPORT.md` 与
  `V1.5.4_MOTOR_AUDIT.md`，不写进代码注释或本文冒充事实。
- AI 不烧录、不带载、不伪造现场数据；所有现场数据与最终提交由负责人确认（官方中期截止 **2026-12-20 23:59**；AI 不评分）。

## 7. 冻结历史记录（V1.5.3 / V1.5.3M1 / Android M1a；不随 V1.5.4 改变）

- **冻结组合**：固件 `1.5.3`（HEX `A9B82E…AD6E3A08`）+ PC `V1.5.3M1` + Android `1.5.3M1a`（code 12）。
  tag `servo-release-20261215` → `0949ca7`；冻结文档提交 `6511747`；`main`/`maintenance/v1.5.3m1` 指向 `6511747`。
  负责人报告 2026-12-14 完成 V1.5.3 舵机实物角度控制，随后 PC 有线与 Android BLE 远程舵机控制成功；无独立真机日志，
  冻结仅针对舵机功能，不外推为车体/电机验收。归档见 `CURRENT_STATE.md` §0 与 `TEST_REPORT.md` §9。
- **V1.5.3M1（PC）**：只改接收/显示/UI，不改协议与固件；主动遥测优先、最新快照/事件分离、30 ms 数值/100 ms 曲线、度显示；
  100 ms keepalive、零/非零运动、STOP/DISARM、断线/关闭清理保留。PC 测试 40 项（原 15 + 新增 25）通过。
  `bench_latency.py` 旧 40 样本：界面刷新 9.95→20.0 Hz、目标角度释放→显示 P95 11.5 s→68.7 ms、UI 接收→显示 102.9→35.8 ms、
  ACK 14/40→40/40、后台 STATUS 查询 350→0（虚拟 MCU/软件路径，**非现场机械/串口延迟**；V1.5.4 未重测）。
- **Android M1 / M1a**：M1 code 11 因 API 29/30 类引用 + 主题覆盖导致真机点开即退出，已撤回；M1a（code 12）移除这些引用、
  恢复默认主题 + `requestWindowFeature`、仅 Android 15+ 用旧 `WindowInsets` getter 加安全区；BLE 轮询 500→200 ms、
  ARM 后 100 ms 心跳、控制权提示/释放接管、生命周期修复。M1a 构建/5 向量/策略测试通过；**真机启动/BLE/布局仍需负责人复测**。
  旧 APK 保留：`chen_bot_v1.5.3.apk`（1.5.3/10）、`chen_bot_v1.5.3m1a.apk`（1.5.3M1a/12）。
- **V1.5.3 台架策略（历史，已废弃）**：PE2 仅显示不拦截、PE3 不要求 ARM、仅硬故障清除；200 ms 死手仅非零运动；`(0,0)` 清除。
  **V1.5.4 已恢复 PE2 联锁与 PE3 再使能；禁止把 V1.5.3 放宽策略用于实车/现行调试。**
- **历史常见现象**（仅对旧固件/旧工具）：1.5.2 的事件 `ACK MOTION` 前缀 bug、200 ms 死手从首次 MOTION 起算导致空闲 timeout、
  旧 PC 负舵机角度 `'H' format` 崩溃、旧 Android 500 ms 轮询+无心跳导致 BLE 闪断、M1 code 11 启动闪退、旧 PC 目标角度延迟等，
  均已在对应历史版本修复并记录；V1.5.4 不再复现，若看到请先确认固件/APK/PC 版本。
- **回滚**：固件回滚需重新烧 `chen_bot_v1.5.3.hex`（V1.5.4 新行为与旧主机的 PE2/PE3 提示不同）。
  冻结舵机组合：PC 用 tag `servo-release-20261215`（`0949ca7`）的 `pc_host`（V1.5.3M1，`gui.py` SHA `388E54B9…40B1A`）+ Android
  `chen_bot_v1.5.3m1a.apk`；前序成功基线：PC 用 tag `v1.5.3-servo-pass-20261214` 或本机备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host`（V1.5.3，`gui.py` SHA `E4059BAA…422D18`）+ Android
  `chen_bot_v1.5.3.apk`。图纸用 `diag_photo/*v1.5.3*`。冻结 tag/旧产物/旧图不移动、不覆盖；V1.5.4 合并 `main` 前须完成硬件、
  PE2/PE3、舵机回归、PC/Android 真机与台架门禁。
