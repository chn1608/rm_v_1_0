# 构建、烧录与调试指南 V1.5.1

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

产物 `build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex`，复制成 `MDK-ARM\chen_bot_v1.5.1.hex` 即为交付文件。

工程 Define：`STM32H723xx, USE_HAL_DRIVER, HSE_VALUE=24000000UL, CHEN_PROFILE=3, CHEN_FW_VERSION_STR="1.5.1"`。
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
python Tools\wiring_diagram.py      # diag_photo/wiring_v1.5.1.*
python Tools\power_diagram.py       # diag_photo/power_distribution_v1.5.1.*
```

## 2. 烧录（负责人执行）

1. ST-Link V2 接 SWD：`P1.2=GND`、`P1.3=SWCLK`、`P1.4=SWDIO`；3.3 V 脚仅作参考，不要供电。
2. Keil → Options → Debug 已配置为 ST-LINKIII-KEIL_SWO，Flash 算法 `STM32H72x-73x_1024`。
3. Download（F8）烧 `chen_bot_v1.5.1.hex`。
4. 复位后 LCD 应显示 `V1.5.1`；若显示其他版本说明烧的是旧镜像。

**切勿**在未接急停的台架上直接跑 RUN 并尝试 ARM：RUN 会因 PE2 未闭合锁存 `FAULT_ESTOP`
（故障码 `0x00000020`）。台架没有急停时请改用 BENCH 构建（`python Tools\build.py arm --profile BENCH`，
LCD 急停显示“未知”，不会伪装成正常），或者把真实急停 NC2 接到 PE2–GND；**不要短接 PE2 当验收**。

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
| LCD `急停 触发`，故障码 `0x20`，ARM 被拒 | PE2 未闭合（急停未接 / 按钮按下 / NC2 接成 NO） | 接好急停 NC2（PE2↔GND，未按下闭合）后按 PE3；台架无急停用 BENCH 构建 |
| ARM 返回 `NAK 7` | 未按再使能，或超过 60 s | 按车上绿色按钮后立即 ARM |
| `故障 0x0004`（link） | 断链 10 s，已断电 | 重连后按 PE3 再 ARM |
| `故障 0x0008`（timeout） | 200 ms 没有新 MOTION 帧 | 一般重新 ARM 即可（软故障） |
| `故障 0x0800`（stall） | 满占空比持续 2 s | 检查是否卡住/堵转，降低指令 |
| `故障 0x0200`（watchdog） | 上次是看门狗复位 | 查各任务健康位图与栈高水位 |
| `RST 0x12`（PIN + SOFT） | 烧录/调试复位后的正常记录；`FAULT` 位（0x40）未置 | 无需处理 |
| LCD `K1/K2 电压 N/A`、`继电器反馈 N/A` | V3.2 C01：PA4/PA6 仅在摄像头座，没有回读通道 | 正常，不是故障 |
| `RST` 行非 0 且含 0x04/0x40 | 看门狗/异常复位 | 结合 HEALTH 的 `reset_cause` 分析 |

## 5.1 PC 有线串口遥控

1. USB-UART 桥：桥 RX ← PA9(TX)，桥 TX → PA10(RX)，GND 共地；**桥 VCC 不接**；115200 8N1。
2. `pc_host\gui.py` 选 COM 口连接；连接后顶部显示固件版本与功能位图。
3. 急停链闭合，在车上按一次 **PE3**（绿色再使能，60 s 内有效），点 **ARM**；NAK 会显示原因码
   （`reenable` 表示还没按再使能或已超时）。
4. 方向键按住每 100 ms 发一次 MOTION，松开即发 (0,0)；速度滑条改变幅值；舵机滑条松开发 SERVO，
   “中位”按钮回 1500 µs。
5. STOP 立即停止并断电；断开串口或关闭窗口时会自动发 STOP。
6. PC 与手机 BLE 同一时刻只有一个 owner：换端前先 STOP/DISARM。

## 6. 调试纪律

- 只用 `STATUS`/`HEALTH`/`VERSION`/`FAULTS` 观测，不额外加探针固件。
- 任何提高输出、改互锁、改超时的操作都必须走参数表并留下记录。
- 实物验证结论写进 `TEST_REPORT.md`，不要写进代码注释冒充事实。
