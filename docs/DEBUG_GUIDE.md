# 构建、烧录与调试指南 V1.5.3

> **AI 不烧录、不带载、不做实测。** 本文只给可复现的步骤；所有实物操作由负责人执行。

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
cd ..\pc_host; python -m unittest test_protocol test_vectors -v

# 三端一致性：安卓实现跑同一份字节向量（桌面 JVM，不需要手机）
cd ..; javac -encoding UTF-8 -d build\javatest android\src\com\chenbot\remote\Protocol.java android\test\com\chenbot\remote\ProtocolVectorTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt
```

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
| LCD `K1/K2 电压 N/A`、`继电器反馈 N/A` | V3.2 C01：PA4/PA6 仅在摄像头座，没有回读通道 | 正常，不是故障 |
| `RST` 行非 0 且含 0x04/0x40 | 看门狗/异常复位 | 结合 HEALTH 的 `reset_cause` 分析 |

## 5.1 PC 有线串口遥控

1. USB-UART 桥：桥 RX ← PA9(TX)，桥 TX → PA10(RX)，GND 共地；**桥 VCC 不接**；115200 8N1。
2. `pc_host\gui.py`（V1.5.3）选 COM 口连接；连接后顶部显示固件版本与功能位图。
3. **直接点 ARM**：V1.5.3 不需要按 PE3，也不要求急停链闭合。若状态是 `故障`，先排除硬故障再按 PE3 清除。
   上位机状态 `无控制权` 表示还没有 ARM 会话；ARM 成功后控制权变为 `PC`。
4. ARM 成功后上位机每 100 ms 自动发 `MOTION(0,0)`；V1.5.3 起 `(0,0)` 不启动 200 ms 死手，
   空闲和松开方向都不会 timeout。方向键按住时发非零运动，松开后回到 (0,0)。
   速度滑条改变幅值；舵机滑条松开发 SERVO，“中位”回 1500 µs。
5. STOP 立即停止并断电；断开串口或关闭窗口时会自动发 STOP。
6. PC 与手机 BLE 同一时刻只有一个 owner：换端前先 STOP/DISARM。
7. V1.5.3 的 ACK/NAK 会带命令名，例如 `ACK ARM`、`NAK MOTION`；不再只有笼统的“命令已执行”。

## 6. 调试纪律

- 只用 `STATUS`/`HEALTH`/`VERSION`/`FAULTS` 观测，不额外加探针固件。
- 任何提高输出、改互锁、改超时的操作都必须走参数表并留下记录。
- 实物验证结论写进 `TEST_REPORT.md`，不要写进代码注释冒充事实。
