# 固件工程 chen_bot_v_1_0（V1.5.4.2 回归整改候选）

STM32H723VGT6 / 达妙 MC02 的正式固件工程。分层结构、Keil MDK-ARM 工程、主机单元测试与
图纸生成脚本都在这里；工程文档统一放在仓库根目录的 [`../docs`](../docs)。

> **V1.5.4.2 范围（当前，`motor/v1.5.4.2-recovery`，未合并 `main`）**：固件 `1.5.4.2`（VERSION 仍 1/5/4；BUILD_INFO 完整串 1.5.4.2），
> PC `V1.5.4.2`，Android `1.5.4.2`/code 15。修复 V1.5.4 电压故障 5 ms 重锁、上电/急停 PE3 过度强制、NVM 自动回写/启动压缩、
> 电机局部故障撤舵机、PWM 初始化失败全机 panic；恢复成功舵机链路；新增只读 `SYS_DIAG`（feature bit15）。
> **没有做真实电池/电源/ADC/SWD/舵机/电机/带载/闭环/温升/30 min 或烧录验证；不得宣称主控/舵机/电机专项通过。**
> 硬件阻断（PB5=CAN2_RX、PB4/LCD MISO、PC13–15/供电、编码器输出类型等）未关闭，确认前不做电机带载。
> 详见 [`../docs/INCIDENT_V1.5.4_REGRESSION.md`](../docs/INCIDENT_V1.5.4_REGRESSION.md)、
> [`../docs/V1.5.4.2_RECOVERY_OPERATIONS.md`](../docs/V1.5.4.2_RECOVERY_OPERATIONS.md)、
> [`../docs/V1.5.4.2_TEST_REPORT.md`](../docs/V1.5.4.2_TEST_REPORT.md)；V1.5.4 审计作为历史保留。

> **冻结历史（不随 V1.5.4 改变）**：2026-12-15 舵机控制正式冻结，tag `servo-release-20261215` → 源码 `0949ca7`
> （当前 `main`/`maintenance/v1.5.3m1` 为冻结文档提交 `6511747`）。冻结组合为固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a；
> 旧 `chen_bot_v1.5.3.hex`（209,220 B，SHA-256 `A9B82E41…AD6E3A08`）保留，不覆盖。V1.5.3M1/M1a 未改固件、不重烧。
> 冻结只针对舵机功能，不外推为整车/电机验收。

## 入口

| 内容 | 路径 |
|---|---|
| Keil 工程 | `MDK-ARM/chen_bot_v_1_0.uvprojx`（ST-Link V2 / 1 MB @ 0x08000000） |
| 候选镜像（V1.5.4.2） | `MDK-ARM/chen_bot_v1.5.4.2.hex`（最终哈希/大小见 `../docs/V1.5.4.2_RELEASE_MANIFEST.md`；不覆盖旧镜像） |
| 冻结镜像（保留） | `MDK-ARM/chen_bot_v1.5.3.hex`（不覆盖，用于回滚） |
| 版本唯一来源 | `Firmware/Config/version.h`（1.5.4.2；完整外部版本串 `CHEN_FW_FULL_VERSION_STR="1.5.4.2"`） |
| 引脚与常量 | `Firmware/Config/board_config.h` |
| 功能开关与位图 | `Firmware/Config/features.h` |
| 任务与周期 | `Firmware/Config/profile.h` |
| 当前状态 | [`../docs/CURRENT_STATE.md`](../docs/CURRENT_STATE.md) |
| 协议 | [`../docs/PROTOCOL.md`](../docs/PROTOCOL.md) |
| 审计/未验项 | [`../docs/V1.5.4_MOTOR_AUDIT.md`](../docs/V1.5.4_MOTOR_AUDIT.md) |

## 构建

```powershell
# Keil 命令行（或直接打开工程 F7）
D:\keil5\UV4\UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0
# 产物：..\build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex；复制为 MDK-ARM\chen_bot_v1.5.4.hex

# 三配置（SIM/BENCH/RUN）用 armcc 直接构建（产物为 AXF，不是交付 HEX）
python Tools\build.py arm --profile all

# 主机单元测试（GCC）：BENCH + RUN + SIM 三个二进制
python Tools\build.py host
```

- Keil Define：`STM32H723xx, USE_HAL_DRIVER, HSE_VALUE=24000000UL, CHEN_PROFILE=3, CHEN_FW_VERSION_STR="1.5.4"`。
- **本轮实际结果**：Keil RUN 重建 **0 Error(s), 0 Warning(s)**；Code=68220、RO-data=10928、RW-data=180、ZI-data=25540；
  HEX 223,178 B，SHA-256 `E0D089CC284A36F65596049C20196376C46909510BA33BF74231362152B4BF7D`。
  `python Tools\build.py host` 通过（BENCH、RUN、SIM）；`python Tools\build.py arm --profile all` 三 profile 编译通过。
  旧 `chen_bot_v1.5.3.hex` 哈希未变。
- `Tools/build.py arm` 与 Keil 的优化/产物路径不同；交付 HEX 以 Keil 构建为准，构建后需核对 SHA-256。
- `hard1/` 厂商库/手册未入库（约 2.4 GB）；新克隆需按 [`../docs/DEBUG_GUIDE.md`](../docs/DEBUG_GUIDE.md) §0 放回原厂 `mc02_control`。

## 目录

```
Firmware/
  main.c              启动顺序：安全引脚 → 时钟 → 总线 → 设备表 → 应用；SIM 编译隔离真实输出外设
  APP/app.c           五任务、请求/应答环、控制步、快照；session/epoch/过期请求、每 tick 最多 8 条、STOP 带外
  Control/            safety / chassis / servo_ctrl / speed_loop / pid
  Service/            protocol / snapshot / param_store / faults
  Debug/              debug_service（只读内联应答 + 状态变更应用）
  Config/             version / features / profile / board_config / params
  Device/             devices.h + Real/ + Mock/ + keys
  BSP/                board / uart_link / lcd / timebase / layout.sct
  HMI/                页面渲染与字体（text.json → hmi_text.h）
Tests/test_core.c     主机单元测试（20 组；BENCH 与 RUN 各编译一次）
Tests/test_sim_profile.c  SIM 不能 ARM/输出契约
Tools/                build.py / keil_project.py / 图纸脚本 / 模板
MDK-ARM/              Keil 工程与正式 HEX（1.5.4 新文件 + 1.5.3 冻结保留）
```

- 固件版本/协议：`VERSION` 仍 3 字节 1/5/4 + `profile` + `protocol 0x10` + 参数修订 + 功能位；
  完整版本串由只读 `BUILD_INFO(0x12)` 返回。`STATUS` 48 B layout 2（兼容 36 B）；
  新增只读 `MOTOR_DIAG(0x0F→64 B)`、`BUILD_INFO(0x12→16 B)`；`features` 预期 `0x007F37`（bit13/14；V1.5.3 为 `0x001F37`）。
  帧格式/旧命令不变，旧主机/旧固件兼容策略见 [`../docs/PROTOCOL.md`](../docs/PROTOCOL.md) §15。
- HMI 补方向/使能显示；`MOTOR_DIAG` 提供指令/输出/CCR/方向/STBY/K1K2 命令意图/编码器/RPM 有效/堵转/预算/闭环/拒绝码。
  LCD 实显未验证；LCD 无参数菜单（`maintenance` 未置位，安全/标定参数无维护 UI）。

## 运行配置

| 配置 | 真实输出 | 急停输入 | 用途 |
|---|---|---|---|
| SIM | 禁止（不启动 TIM1/TIM5、不初始化真实 ADC/编码器/IMU/LCD） | 不监控 | 主机/算法验证；不能 ARM |
| BENCH | 允许（需 ARM） | **PE2 联锁**（V1.5.4） | 台架调试；与 RUN 共用 PE2/PE3/电压策略 |
| RUN | 允许（需 ARM） | **PE2 联锁**（V1.5.4） | 交付；未烧录/实机验证 |

V1.5.4 恢复 V3.2 安全策略：RUN/BENCH 下 PE2（NC2）断开即 `FAULT_ESTOP`、撤权、断电请求；上电/复位、硬故障、急停释放、
10 s 断链/链路恢复后必须 PE3 再使能；普通 STOP 与软故障（timeout/overrun/stall/encoder）后可直接重新 ARM；活动态 PE3 被拒绝。
**V1.5.3 的“PE2 仅显示/无需 PE3”是台架放宽历史，不再适用。** 上实车前仍需完成硬件确认与现场验证。

## 安全约定（V1.5.4）

- 上电无动力：K1/K2 断开、STBY 低、PWM 0；SIM 编译隔离真实输出定时器，`board.c` 在 SIM 拒绝真实输出。
- **PE2/PE3**：RUN/BENCH PE2 联锁；PE3 用于上电/复位、硬故障、急停释放、长断链/链路恢复；普通 STOP/软故障无需 PE3；
  PE3 清除 `reenable_required`（直到下次上述事件才再次要求）；`reenable_ok`/flags2.1 只是 60 s 诊断位；活动态拒绝；
  PE2 打开时不能清除。`PARAM_ARM_REQUIRE_LOCAL` 为遗留项，不是远程 ARM 旁路。
- **PC/BLE 双远程 owner**：保留 V1.5.3 已验证的 PC 有线遥控路径（与 V3.2 §6.2 的差异已登记）；PC 会话看 PC 链路，
  BLE 会话看 BLE 链路；STOP/DISARM 任意来源、收到即 ACK、控制任务下一拍执行；本地中键 STOP 带外生效，本地按键不发 BLE 应答。
- **电压 fail-closed**：本周期采样；缺失/无效/越界即 `FAULT_POWER`（ARM 同样要求）；有效过压
  `min(17500, vbat_max 默认 17400)` = **17400 mV**；欠压默认 12000 mV；标定后目标 16800 mV（当前未标定，不声称已收紧）。
- **电机/堵转**：按轮反馈堵转（输出 ≥200‰、200 ms 启动/换向宽限、默认 2000 ms 零速/无效反馈）＋共享高占空预算
  （默认 700‰、10 s 窗口、5000 ms 双轮合计）；`stall_ms` 上限 2000、`reversal_ticks` 下限 1；阈值不高于电机限幅。
  ARM 释放 latch 但保留滚动预算。**不是“满占空比 2 s”单一判据。**
- **编码器/闭环**：自由运行 16 位差值；TIM3/TIM4 CKD=DIV4 + 滤波 15（计算值约 4.27 µs，待台架确认）；4680 counts/rev 与方向未标定；
  RPM 20 ms 窗口后有效、零速也有效、无法完全区分零速/断线；闭环默认关闭，反馈无效停止输出并报 `FAULT_ENCODER`，不再静默开环。
- **输出顺序**：非零斜坡只在 armed+power ready+bus ok+非急停时推进；正常先写命令再使能 STBY；STOP/故障先断 STBY 再清零 CCR/方向，
  清斜坡/PID/latch；直接换向有 STBY 低 + CCR 清零 + UG 防御；app 路径仍强制过零 `reversal_ticks`。
- **参数/NVM**：`PARAM_SAVE` 仅停机、不再预切动力；`param_store_load` 回写 best、脏槽追加、满扇区启动压缩；
  运行时/停机参数重配；`servo_center/min/max_us`（4–6）当前仅存储/校验，不参与控制（V1.5.4.1）；`motion_timeout_ms` 已接入。
- 看门狗 500 ms，只在 5 个任务健康时喂狗；遥测健康窗口 `max(telemetry_ms+100, 300)`；复位后不恢复运动。
- **未做/未验**：烧录/读回、硬件上电、电机带载、编码器标定、闭环、温升/电流、30 min、K1/K2 触点反馈（无通道）、
  APP 控制链 fake-BSP/FreeRTOS 集成测试；硬件阻断见审计 §5。**不得把代码/主机测试/构建结论当作电机或整车通过。**

**AI 不烧录、不带载、不伪造测试结果。** 所有实物/现场数据由负责人确认；官方中期截止 **2026-12-20 23:59**（AI 不评分）。
