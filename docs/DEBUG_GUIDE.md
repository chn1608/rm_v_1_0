# 构建、烧录与调试指南 V1.5.3 / V1.5.3M1 / Android M1a（PC + Android 维护）

> ## 最终状态（2026-12-16 15:08）：V1.5.4.4 永久废除；禁止构建/烧录 V1.5.4.4
>
> 本次 V1.5.4.4 首次上机启动失败（F18），经 BOOT0 进入系统 Bootloader 擦除并重烧 **V1.5.3 成功固件**后全部功能回归（F19）。  
> **V1.5.4.4 版本号永久废除；开发暂停。** 下方 V1.5.4.4 构建/烧录说明全部废止，**不得执行**。  
> 以后台/板卡恢复请只用 [`V1.5.3_RECOVERY_CARD.md`](V1.5.3_RECOVERY_CARD.md)；事故路径见 [`V1.5.4.4_INCIDENT_REPORT.md`](V1.5.4.4_INCIDENT_REPORT.md)。  
> 注意：BOOT0/P14 短接 + MCU RESET 是本次实测有效的系统 Bootloader 恢复路径；正常启动必须断开 BOOT0。

> **V1.5.4.4 增补（2026-12-16）**：原地在 V1.5.4.3 工作树增量构建，版本 `1.5.4.4`（VERSION 仍 1/5/4，LCD/Keil 工程/清单完整四段）。**工程入口统一为 ARM MDK；不提供 HEX**，`CreateHexFile=0`；详见 [`V1.5.4.4_KEIL_MDK_ENTRY.md`](V1.5.4.4_KEIL_MDK_ENTRY.md)。  
> 工程入口：`C:\Users\33515\Desktop\rm_v_1_0_v1.5.4.3_clean\chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx`（Target `CHEN_BOT`，RUN）。  
> 构建：`cd chen_bot_v_1_0` → `python Tools\build.py host`、`python Tools\build.py arm --profile all` → Keil RUN：`UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0`，然后用 Keil Download 下载 AXF。  
> 本轮 Keil：**0 Error/0 Warning**，Code=67712 RO=10924 RW=180 ZI=25380；输出 `chen_bot_v_1_0.axf`（同批 AXF/BIN/MAP 哈希见 [`V1.5.4.4_RELEASE_MANIFEST.md`](V1.5.4.4_RELEASE_MANIFEST.md)）。  
> 首轮 PC 有线电机入口：`cd pc_motor_debug` → `python motor_debug.py --port COMx`；命令见 [`../pc_motor_debug/README.md`](../pc_motor_debug/README.md)。只做单轮、开环、无编码器、默认 ≤300‰、短时限时；**不自动 ARM/不自动重连/不自动升占空**。  
> 只读诊断：`motor_debug.py` 的 `diag` 发 `0x0F`，固件在完成控制拍后回 64 B `0x8F`；旧 `status` 不变。  
> **AI 不烧录/不擦除/不上电/不 ARM/不发运动命令。** V1.5.4.4 现场由负责人按 [`V1.5.4.4_FIELD_EVIDENCE.md`](V1.5.4.4_FIELD_EVIDENCE.md) 执行；先确认 NC1/NC2、限流/保险、Keil 工程/AXF 与下载目标；任何异常立即断电并回退冻结 V1.5.3（负责人另批）。旧冻结归档中的历史 HEX 仅审计，不再作为入口。  

> **V1.5.4.3 增补（2026-12-15）**：本工程从 tag `servo-release-20261215`（0949ca7）重建；构建命令仍为
> `python Tools\build.py host`、`python Tools\build.py arm --profile all`、Keil `UV4 -r`，host 新增 `tests_motor_app.exe`。
> Keil `ListingPath` 已改到工作树 `build\keil\chen_bot_v_1_0\`，避免 MAP 落到用户目录。产物识别：VERSION 1/5/4 + LCD V1.5.4.3。
> **AI 不烧录/不擦除/不上电/不 ARM/不驱动真实电机舵机**；烧录/读档/SWD/电池独立测量/PE2/PE3/K1/K2/电机验证由负责人按
> `V1.5.4.3_MANUAL_VERIFICATION.md` 执行。失败立即回滚原成功 V1.5.3 组合；详见 `V1.5.4.3_MOTOR_AUDIT.md`。

> **AI 不烧录、不带载、不做实测。** 本文只给可复现的步骤；所有实物操作由负责人执行。

> **V1.5.3M1 范围**：PC 上位机维护 + Android BLE/UI 维护。固件、HEX、协议、接线、参数未改，**不需要重新烧录固件**；
> 原成功 APK `chen_bot_v1.5.3.apk` 保留，Android 需安装新 M1a APK `chen_bot_v1.5.3m1a.apk`（1.5.3M1a / code 12）；
> PC 工具标题为 `V1.5.3M1`，无需重装。连接后顶部仍显示固件 `1.5.3 · RUN`；成功基线标签/备份不动。
> M1 code 11 真机点开即退出已撤回；Android 使用 M1a `chen_bot_v1.5.3m1a.apk`（code 12）。

## 0. 构建依赖（不在 Git 内）

仓库不包含厂商库（体积 2.4 GB）。Keil 工程与脚本按相对路径引用：

    hard1/hard_lib_1/MC02_data/mc02_control/
      Core/Inc, Core/Src/system_stm32h7xx.c
      Drivers/STM32H7xx_HAL_Driver/{Inc,Src}
      Drivers/CMSIS/{Include,Device/ST/STM32H7xx/Include}
      Middlewares/Third_Party/FreeRTOS/Source{,/include,/portable/RVDS/ARM_CM4F}
      MDK-ARM/startup_stm32h723xx.s

缺失时 Keil 会报找不到头文件。把原厂 mc02_control 目录放回上述位置即可，无需改工程。
原厂手册、原理图、器件资料同样在 hard1/ 下（只读）。

## 1. 构建

### 1.1 固件（Keil MDK-ARM，Arm Compiler 5）

```powershell
# 图形界面：打开 chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx，F7 编译
# 命令行：
D:\keil5\UV4\UV4.exe -r chen_bot_v_1_0\MDK-ARM\chen_bot_v_1_0.uvprojx -j0 -o build.log
```

产物 `build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex`，复制成 `MDK-ARM\chen_bot_v1.5.3.hex` 即为交付文件。

工程 Define：`STM32H723xx, USE_HAL_DRIVER, HSE_VALUE=24000000UL, CHEN_PROFILE=3, CHEN_FW_VERSION_STR="1.5.3"`。
Scatter `Firmware/BSP/layout.sct` 把代码限制在扇区 0–6，扇区 7 留给参数。

### 1.2 三配置构建（可选，用于回归）

```powershell
cd chen_bot_v_1_0
python Tools\build.py arm --profile all     # SIM / BENCH / RUN，armcc
python Tools\build.py host                  # 主机单元测试（GCC）
```

### 1.3 安卓 / 上位机

```powershell
cd android; powershell -ExecutionPolicy Bypass -File .\build.ps1
cd ..\pc_host; python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v
python bench_latency.py --pc-host . --out m1.json     # 模拟延迟基准；不开串口

# 三端一致性：安卓实现跑同一份字节向量（桌面 JVM，不需要手机）
cd ..; javac -encoding UTF-8 -d build\javatest android\src\com\chenbot\remote\Protocol.java android\test\com\chenbot\remote\ProtocolVectorTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt

# 安卓 BLE 时序/owner 策略测试（纯 JVM）
javac -encoding UTF-8 -d build\androidtest android\src\com\chenbot\remote\Protocol.java android\src\com\chenbot\remote\BleSessionPolicy.java android\test\com\chenbot\remote\BleSessionPolicyTest.java
java -cp build\androidtest com.chenbot.remote.BleSessionPolicyTest
```

PC 回归 40 项（原 15 项协议/向量 + 新增 25 项显示/接收/UI）；安卓 M1a 构建并运行 5 条协议向量 + BLE 策略测试。
M1 未改固件，因此不必重建 Keil/HEX；原 APK 保留，新 M1a APK 为 `chen_bot_v1.5.3m1a.apk`。PC 细节见
[`PC_HOST.md`](PC_HOST.md) 与 [`TEST_REPORT.md`](TEST_REPORT.md) §7，安卓见 [`ANDROID.md`](ANDROID.md) 与 §8。

### 1.4 重新生成 Keil 工程与图纸

```powershell
cd chen_bot_v_1_0
python Tools\keil_project.py        # 从 Tools/template 生成 uvprojx
python Tools\set_stlink_debugger.py # 强制 ST-Link V2
python Tools\wiring_diagram.py      # diag_photo/wiring_v1.5.3.*
python Tools\power_diagram.py       # diag_photo/power_distribution_v1.5.3.*
```

## 2. 烧录（负责人执行）

1. ST-Link V2 接 SWD：`P1.2=GND`、`P1.3=SWCLK`、`P1.4=SWDIO`；3.3 V 脚仅作参考，不要供电。
2. Keil → Options → Debug 已配置为 ST-LINKIII-KEIL_SWO，Flash 算法 `STM32H72x-73x_1024`。
3. Download（F8）烧 `chen_bot_v1.5.3.hex`。
4. 复位后 LCD 应显示 `V1.5.3`；若显示其他版本说明烧的是旧镜像。

**V1.5.3M1/M1a 不产生新固件**：不要为了 M1 修改 `version.h`、重命名 HEX 或重烧。板上已是 1.5.3 时，M1/M1a 只换 PC 工具和
Android 维护 APK（`chen_bot_v1.5.3m1a.apk`，原 `chen_bot_v1.5.3.apk` 保留）；固件/LCD 仍为 1.5.3，PC 与 Android
维护版标识分别为 1.5.3M1 / 1.5.3M1a。M1a 现场复测前不要合并主线或打正式 `v1.5.3m1` 标签。

**V1.5.3 台架策略**：PE2 急停输入仍被采样并显示（LCD/STATUS），但**不再锁存 `FAULT_ESTOP`，
也不再阻止 ARM**；PE3 不再是 ARM 的前置条件，只用于清除硬故障。未装急停的台架可以直接烧 RUN 版使用；
如急停 NC1 仍串在 13 V 线圈回路里，按下它仍会硬件释放 K1/K2。上实车前需要重新评估并恢复联锁。

## 3. 参数表（22 项，`Config/params.c`）

| id | 名称 | 范围 | 默认 | 类别 | 单位 |
|---:|---|---|---:|---|---|
| 0 | telemetry_ms | 20–1000 | 50 | 运行 | ms |
| 1 | motor_limit | 100–1000 | 1000 | 安全 | ‰ |
| 2 | motor_ramp | 1–200 | 40 | 运行 | ‰/tick |
| 3 | reversal_ticks | 0–200 | 20 | 安全 | tick |
| 4 | servo_center_us | 1000–2000 | 1500 | 标定 | µs |
| 5 | servo_min_us | 500–1500 | 500 | 标定 | µs |
| 6 | servo_max_us | 1500–2500 | 2500 | 标定 | µs |
| 7 | servo_slew_us | 1–50 | 8 | 运行 | µs/tick |
| 8 | vbat_min_mv | 10000–16000 | 12000 | 安全 | mV |
| 9 | vbat_max_mv | 16000–18000 | 17400 | 安全 | mV |
| 10 | motion_timeout_ms | 50–1000 | 200 | 安全 | ms |
| 11 | link_timeout_ms | 200–5000 | 500 | 安全 | ms |
| 12 | arm_require_local | 0–1 | 1 | 安全 | — |
| 13 | vbus_gain_milli | 5000–15000 | 8864 | 标定 | mV/count×1000 |
| 14 | vbus_offset_mv | −2000–2000 | 0 | 标定 | mV |
| 15 | speed_loop | 0–1 | 0 | 安全 | — |
| 16 | motor_max_rpm | 20–1000 | 150 | 标定 | rpm |
| 17 | pid_kp | 0–20000 | 1200 | 标定 | ×1000 |
| 18 | pid_ki | 0–20000 | 400 | 标定 | ×1000 |
| 19 | pid_kd | 0–20000 | 0 | 标定 | ×1000 |
| 20 | stall_pwm | 200–1000 | 700 | 安全 | ‰ |
| 21 | stall_ms | 200–5000 | 2000 | 安全 | ms |

V1.5.1 删除了 `k1_gain_milli / k1_offset_mv / k2_gain_milli / k2_offset_mv`：V3.2 C01 确认
PA4/PA6 不能做继电器回读，没有可标定的通道。参数记录版本升到 **2**，旧记录会被拒绝。

默认增益 8864 = 3300 mV × 11 ÷ 4095 × 1000，即 11 倍分压在 3.3 V 参考下的理论值。
**未做过两点标定前，读数标记为 `uncalibrated`**；标定后自动变 `measured`。

## 4. 三点标定流程（需实物）

### 4.1 电压

1. 万用表实测母线电压，记为 V1；读 `STATUS` 的 `bus_mv`，记为 M1。
2. 换一个明显不同的电压（如接可调电源 12.0 V），记 V2 / M2。
3. `gain_milli = (V2−V1)×1000 / (M2_raw−M1_raw)`（raw 计数可从固件调试口或等效推算），
   `offset_mv = V1 − M1_raw×gain/1000`。
4. `PARAM_SET` 写入 `vbus_gain_milli` / `vbus_offset_mv`（需停机 + 维护权限），`PARAM_SAVE` 持久化。
5. 复测误差应 <2%（V3.0 R6）。K1/K2 没有回读通道（V3.2 C01），没有这两项标定。

### 4.2 舵机中位与限位

1. 只给舵机上电（K2 闭合、K1 断开），发 `SERVO 1500`，确认机械中位。
2. 逐 20 µs 试 `servo_min_us` / `servo_max_us`，找到不顶机械限位的边界。
3. 写入并保存；`servo_center_us` 必须严格位于两者之间（`PARAM_SET` 会校验耦合关系）。

### 4.3 速度环（可选）

1. 空载、车轮悬空，开环给 200/400/600/800/1000 ‰，记录稳定 rpm → 拟合 `motor_max_rpm`。
2. 写 `motor_max_rpm`，置 `speed_loop=1`，从小 `pid_kp`（如 300）开始，逐步加到不振荡。
3. **有载验证前不要开环跑车**：闭环参数不当会引起抖动。

## 5. 故障判读

| 现象 | 可能原因 | 处理 |
|---|---|---|
| LCD `急停 触发`，但状态仍为待机、ARM 成功 | V1.5.3 急停仅显示、不拦截（正常现象） | 可继续 ARM；若还要报警可检查急停接线；不再需要短接 PE2 |
| 仍看到故障码 `0x20` 或 LCD 状态 `急停` | 烧的是 ≤V1.5.1 旧固件，或固件被替换 | 确认 VERSION 应答为 1.5.3；重新烧 `chen_bot_v1.5.3.hex` |
| ARM 返回 `NAK 7`（reenable） | V1.5.3 只在硬故障锁存时返回：链路 10 s 丢失、电源/互锁硬故障等 | 排除硬故障后按 PE3 清除，再 ARM；普通 ARM 不再需要 PE3 |
| 上位机 `NAK not-armed (5)` | 当前没有有效 ARM 会话：未 ARM、已 STOP、断链或硬故障 | 先 ARM；V1.5.3 空闲/零运动不会 timeout；PC 上位机会自动保持链路 |
| 事件日志显示 `ACK MOTION: 尚未 ARM…` | 1.5.2 PC 前缀 bug：NAK 也写成 ACK | V1.5.3 改为 `NAK MOTION`；code 5 表示没有 ARM 会话 |
| 上位机 ARM 后空闲出现 `故障 0x00000008 (timeout)`，中控屏同报 | 1.5.2 的 200 ms 死手从第一次 MOTION 起算；PC keepalive 的 `(0,0)` 会启动计时，GUI/串口停顿 >200 ms 即超时 | 烧 V1.5.3：只有非零运动指令才启用死手，`(0,0)` 清除；重新 ARM 后再试 |
| `故障 0x0004`（link） | 断链 10 s，已断电 | 重连后按 PE3 再 ARM |
| `故障 0x0008`（timeout） | 非零运动后 200 ms 没有新 MOTION 帧（V1.5.3 空闲/零运动不计时） | 一般重新 ARM 即可（软故障） |
| `故障 0x0800`（stall） | 满占空比持续 2 s | 检查是否卡住/堵转，降低指令 |
| `故障 0x0200`（watchdog） | 上次是看门狗复位 | 查各任务健康位图与栈高水位 |
| `RST 0x12`（PIN + SOFT） | 烧录/调试复位后的正常记录；`FAULT` 位（0x40）未置 | 无需处理 |
| 发送 SERVO 后上位机报 `'H' format requires 0 <= number <= 65535` 并断开 | 旧 PC 解码把负舵机角度当无符号；固件已 ACK SERVO，随后 GUI 异常自动 STOP | 更新 `pc_host` 到当前 V1.5.3 并重启；负角度回归测试已覆盖 |
| 舵机指令 ACK，但舵机不动（上位机保持连接） | 先确认是否曾因旧上位机异常自动 STOP；若连接保持仍不动，查 K2 后 UBEC 7.4 V、PE9 信号、GND 与舵机本体 | 更新上位机后重测；硬件项用万用表/示波器核对 |
| PC 标题 `V1.5.3M1`，但顶部固件仍显示 `1.5.3` | **正常**：M1 是 PC + Android 维护版，固件仍为已验证的 V1.5.3 | 固件不重烧；PC 工具已 M1；Android 需安装新 M1a APK（1.5.3M1a/code 12）；核对固件哈希 |
| 安卓 App 点开即退出 | M1 code 11 引入 API 29/30 类引用并覆盖 Manifest 主题，真机启动闪退；M1a 已移除这些引用、恢复默认主题 + `requestWindowFeature` | 安装 M1a `chen_bot_v1.5.3m1a.apk`（code 12）；若 M1a 仍退出，记录机型/Android 版本/弹窗，并提供 `adb logcat -d -s AndroidRuntime:E` |
| 安卓 BLE 能读状态但不能操控，PC 日志反复“蓝牙已连接/未连接” | 旧 App 500 ms 轮询恰在固件 500 ms 链路监督边界且无心跳，会话反复 disarm；PC owner 占用时也会被 NAK 6 | 安装 `chen_bot_v1.5.3m1a.apk`；App 前台持续 200 ms 状态+100 ms 心跳；PC 占用时用“释放并接管”或先 DISARM；真机仍待复测 |
| 安卓顶部被 Android 自带标题/文件名称条遮挡 | 旧 Manifest 无 NoActionBar/标签乱码；targetSdk 35 边到边未处理 inset | 安装 M1a APK；用 `requestWindowFeature` 去旧标题条、修正标签、Android 15+ 用旧版 `WindowInsets` getter 加安全区（旧版默认 fit）；仍异常时记录机型/Android 版本/截图 |
| 旧上位机数据延迟大、目标角度显示晚、滑块值与遥测不一致 | 旧 PC 每轮只处理一条 STATUS 并持续查询，主动流下积压；滑块是本地未发送目标，遥测是最近一帧 | 关闭旧 GUI，运行 M1；M1 主动流优先、最新快照、30 ms 数值刷新（仍受 50 ms 主动帧间隔限制）。现场 A/B 待负责人做 |
| 事件区历史出现 `NAK ... (code 5)`，但当前操作正常 | 至少一次 MOTION/SERVO 在会话已结束后被拒（STOP/断链/硬故障）；历史日志不能证明现在仍会复现 | M1 保留真实 NAK 日志，不隐藏/不吞；重新 ARM 后再操作，现场复测保存完整日志 |
| 延迟数据来源 | 仅来自虚拟 MCU + 模拟串口 + 真实 Tk GUI/DataWorker，非现场 USB 桥/机械响应 | 用 `pc_host\bench_latency.py` 复现；现场 M1 需负责人按 `TEST_REPORT.md` §7.4 复测，不得把模拟值当现场值 |
| LCD `K1/K2 电压 N/A`、`继电器反馈 N/A` | V3.2 C01：PA4/PA6 仅在摄像头座，没有回读通道 | 正常，不是故障 |
| `RST` 行非 0 且含 0x04/0x40 | 看门狗/异常复位 | 结合 HEALTH 的 `reset_cause` 分析 |

## 5.1 PC 有线串口遥控

1. USB-UART 桥：桥 RX ← PA9(TX)，桥 TX → PA10(RX)，GND 共地；**桥 VCC 不接**；115200 8N1。
2. 关闭旧 V1.5.3 图形界面，运行 `pc_host\gui.py`（V1.5.3M1）选 COM 口连接；标题应为 `chen_bot V1.5.3M1 上位机`，
   连接后顶部显示固件版本与功能位图（应为 `固件 1.5.3 · RUN`）。
3. **直接点 ARM**：V1.5.3 不需要按 PE3，也不要求急停链闭合。若状态是 `故障`，先排除硬故障再按 PE3 清除。
   上位机状态 `无控制权` 表示还没有 ARM 会话；ARM 成功后控制权变为 `PC`。
4. ARM 成功后上位机每 100 ms 自动发 `MOTION(0,0)`；V1.5.3 起 `(0,0)` 不启动 200 ms 死手，
   空闲和松开方向都不会 timeout。方向键按住时发非零运动，松开后回到 (0,0)。
   速度滑条改变幅值；舵机滑条显示“目标脉宽”，**松开发 SERVO**，“中位”回 1500 µs。
5. STOP 立即停止并断电；断开串口或关闭窗口时会自动发 STOP。
6. PC 与手机 BLE 同一时刻只有一个 owner：换端前先 STOP/DISARM。Android M1a 在 PC/本地占用时按 ARM 会弹“释放并接管”
   （先 DISARM，等 STANDBY 后自动 ARM）；也可在任意端先 DISARM。PC 占用时蓝牙不能直接操控是固件规则。
7. V1.5.3 的 ACK/NAK 会带命令名，例如 `ACK ARM`、`NAK MOTION`；不再只有笼统的“命令已执行”。M1 保留真实 NAK（含 code 5），不隐藏。

## 5.2 V1.5.3M1 PC 维护、延迟测量与回滚

- **身份与重烧**：PC 工具标题/页脚 `V1.5.3M1`；Android M1a APK 为 1.5.3M1a/code 12；固件/HEX 仍是 `V1.5.3`，
  **无需重烧固件**。原成功 APK `chen_bot_v1.5.3.apk` 保留；连接后固件行来自 `VERSION` 应答，仍显示 `1.5.3`。
  不要为了“版本一致”修改 `version.h` 或重命名固件。
- **显示**：指标区“舵机指令角度 (°)”来自 STATUS 目标角度（wire 为 0.1°，PC 内部换算为 `servo_mdeg` 毫度，GUI 再显示度）；
  “舵机输出脉宽 (µs，软件计算)”来自 STATUS 脉宽字段。两者短时不同属斜坡/保持。滑块数字是本地目标，松开发送。
  CSV/JSON 的 `servo_mdeg` 仍为原毫度，未改列；详见 [`PC_HOST.md`](PC_HOST.md) §2。
- **接收/刷新**：主动 STATUS 流优先，无主动流 200 ms 后回退 200 ms 查询，主动流静默 1.5 s 切回退，恢复后停止；
  最新快照单独显示，事件（故障/状态/链路/急停/BLE/ACK/NAK）独立入有界队列；数值 30 ms、曲线 100 ms。
  不改变 100 ms keepalive、零运动/非零运动语义与 STOP/DISARM。
- **延迟测量**：在 `pc_host` 运行 `python bench_latency.py --pc-host . --out m1.json`（虚拟 MCU，不打开串口、不驱动硬件）；
  基线用成功基线标签的 PC 工具另行 worktree 运行。本机 40 样本结果：目标角度释放→UI 显示 P95 11.5 s → 68.7 ms、
  UI 接收→显示 P95 102.9 → 35.8 ms、刷新 9.95 → 20.0 Hz、ACK 14/40 → 40/40；完整表和参数假设见 `TEST_REPORT.md` §7.3。
  **这是软件模拟，不是现场机械/串口延迟；现场 M1 A/B 尚未做。**
- **现场复测**：同一台 V1.5.3 RUN 板、同一安全行程，用旧/新 PC 各做正/负/零角度、STOP、连续刷新和事件日志对比；
  不改固件、不重装 PC；保存日志；不把模拟值当现场验收。复测要求见 `TEST_REPORT.md` §7.4。
- **回滚**：关闭 M1 后，从成功基线标签 `v1.5.3-servo-pass-20261214` 或本机备份
  `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207\_SUCCESS_RESTORE\pc_host` 运行原 V1.5.3 上位机；Android 回装
  `android\chen_bot_v1.5.3.apk`（1.5.3/code 10）；固件/HEX 不需变。
  成功基线标签不移动；M1 人工复测前不合并主线、不打正式 `v1.5.3m1` 标签。

## 5.3 V1.5.3M1 Android BLE / UI 维护与复测

- **安装**：`android\chen_bot_v1.5.3m1a.apk`（versionCode 12 / 1.5.3M1a），与旧 APK 同 debug 签名，可直接覆盖 code 11 或原版；
  旧 `chen_bot_v1.5.3.apk` 保留。应用标签应为 `chen_bot 遥控`。固件仍是 V1.5.3，无需重烧。
- **启动优先**：先确认点开 App 能停留在界面、不闪退；M1 code 11 已确认真机启动闪退并撤回。若 M1a 仍闪退，
  记录手机型号/Android 版本、系统弹窗文字，并在可用时提供 `adb logcat -d -s AndroidRuntime:E`，再谈 BLE/布局。
- **BLE 会话**：状态轮询 200 ms、ARM 后 100 ms `MOTION` 心跳（方向/0,0）。旧版 500 ms 轮询+无心跳会在固件 500 ms
  链路监督边界被 disarm，表现为“能读状态但不能操控”和 PC 日志闪断。真机复测时请确认 PC 日志 BLE 链接稳定（App 前台）。
- **控制权**：同一时刻一个 owner。PC/本地占用时安卓按 ARM 弹“释放并接管”（DISARM→STANDBY→ARM）；也可手动 DISARM。
- **生命周期**：蓝牙自己拥有会话时切后台会发 DISARM 并停轮询；仅监视 PC/本地时不发 DISARM；回前台恢复轮询。
  ARM 期间保持亮屏，避免息屏触发 pause。
- **布局**：不改 Manifest 主题，恢复平台默认主题 + `requestWindowFeature(FEATURE_NO_TITLE)` 去旧标题条；修标签为 `chen_bot 遥控`；
  仅 Android 15+ 用 API 23 已有的旧 `WindowInsets` getter 加安全区，旧版使用系统默认 fit。真机检查顶部/底部不被遮挡。
- **构建/测试**：`cd android; powershell -ExecutionPolicy Bypass -File .\build.ps1` → `chen_bot_v1.5.3m1a.apk`；
  协议向量 5 条通过；`BleSessionPolicyTest` 通过；APK 签名/标签/versionCode 已核对；M1a dex 中 API 29/30 类/方法引用为 0。
  **本机无 adb/设备，真机启动/BLE/布局未测**。
  详细根因、命令与复测清单见 [`ANDROID.md`](ANDROID.md) 与 [`TEST_REPORT.md`](TEST_REPORT.md) §8。

## 6. 调试纪律

- 只用 `STATUS`/`HEALTH`/`VERSION`/`FAULTS` 观测，不额外加探针固件。
- 任何提高输出、改互锁、改超时的操作都必须走参数表并留下记录。
- 实物验证结论写进 `TEST_REPORT.md`，不要写进代码注释冒充事实。
