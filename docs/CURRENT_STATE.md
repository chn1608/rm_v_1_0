# 现行工程状态 · V1.5.4.2 严重回归修复与主控恢复候选

更新：2026-12-15　｜　**唯一现行状态文档**；与其他文档冲突时以本文和 `V1.5.4.2_RELEASE_MANIFEST.md` 为准。  
成功基线：`servo-release-20261215` → `0949ca7658762f6aac0b690fa0044cd579b51ecf`（`main` = `6511747...`）。  
故障版本：`motor/v1.5.4` → `c4d1c522c666163219fe57c288743977ff7df81c`。  
本轮分支：`motor/v1.5.4.2-recovery`（从 `0949ca7` 冻结源码创建，逐项移植/重写；未合并 `main`，不移动任何旧 tag/成功归档）。

## 1. 一句话状态

**V1.5.4.2 是“软件整改候选”，不是已恢复的实物系统。** 已从源码确认并修复 V1.5.4 的全局电压故障重锁、PE3 过度强制、NVM 自动回写/启动擦除、电机局部故障波及舵机、启动 PWM 失败导致全机 panic 等回归；已通过主机单元测试、fake-BSP/FreeRTOS 集成测试、ARM 三 profile 与 Keil 构建。**真实电池/电源、ADC raw、ST-Link、电池/电机/舵机实物均未由本轮验证；现场必须按 `V1.5.4.2_RECOVERY_OPERATIONS.md` 先断电独立测量、再恢复成功基线、再评估候选。**

- 舵机成功基线保留：V1.5.3 固件 + PC V1.5.3M1 + Android V1.5.3M1a(code 12)，旧 HEX/APK/图纸/归档不覆盖、不移动。  
- 本次主要根因（软件侧）：实时电压故障每 5 ms 重锁 + 启动/急停 PE3 强制 + 电机局部故障全局化，导致“故障无法解除、不能 ARM、舵机权限丢失”；**真实电压缓降/LCD/ST-Link 失能仍未证实为纯软件原因**。  
- 现场报告中的约 12 V → 4 V 和最终 LCD 不亮、ST-Link 无法烧录：没有独立万用表/电池/电源/NRST/SWD 证据，不能归因；不得把“软件修复”说成“电池/主板已恢复”。

## 2. 版本与产物

| 项目 | 版本/身份 | 产物 |
|---|---|---|
| 固件候选 | **V1.5.4.2 RUN**；VERSION 仍 1/5/4；完整串 `1.5.4.2`（BUILD_INFO） | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.4.2.hex`（最终哈希/大小见 `V1.5.4.2_RELEASE_MANIFEST.md`） |
| PC 上位机 | **V1.5.4.2** | `pc_host/gui.py`（标题 `chen_bot V1.5.4.2 上位机`） |
| Android | **1.5.4.2 / versionCode 15**（debug 签名） | `android/chen_bot_v1.5.4.2.apk` |
| 协议 | `0x10`；STATUS 48/36 B 不变；新增只读 SYS_DIAG 0x13→0x93（64 B，feature bit15） | `docs/PROTOCOL.md` |
| 成功基线（保留） | 固件 1.5.3 / PC M1 / Android M1a(code 12) | 原 HEX `A9B82E...6E3A08`；成功归档不改 |
| 故障现场备份 | 只读副本 | `rm_v_1_0_archives\V1.5.4_FAULT_SCENE_20261215_1605.zip` |
| 恢复包 | 原成功 HEX+PC M1+Android M1a+说明 | `rm_v_1_0_archives\V1.5.4.2_RESTORE_KIT_20261215_1605\`（最终候选追加后更新） |

**兼容策略**：VERSION 前 3 字节保持 1.5.4，旧 PC/Android 仍可解码；新主机必须用 `VERSION` feature bit15 门控 SYS_DIAG，不得向 V1.5.3/旧固件盲发。V1.5.4.2 的 `VERSION` RUN features 目标为 `0xFF37`（历史 V1.5.4 为 `0x7F37`）。

## 3. 已完成的代码整改

1. **电源/ADC 资格策略**：新增 `Control/power_monitor.c/h`：启动 500 ms 有界等待；运行 20 ms 无效宽限；稳定 100 ms 恢复；严重越界即时 fault；显示 EMA 仅诊断，安全用未滤波值；恢复不自动 ARM、不需要 PE3。  
2. **恢复成功舵机链路与安全状态机**：PE2 实时联锁（释放自动回 STANDBY，不自动 ARM、无需 PE3）；PE3 仅保留给硬故障（IWDG/boot、10 s 断链、设备/自检等）；普通 STOP/上电/PE2 释放/电压恢复不需要 PE3；200 ms 非零 MOTION 死手、300 ms 舵机保持、500 ms/10 s 断链保持。  
3. **故障域分离**：新增 `FAULT_MOTOR`（bit15）局部故障；stall/encoder/电机驱动失败仅停电机/底盘，保留 session 与健康舵机授权；电源/急停/10 s 断链/主控完整性仍全局；STOP/ARM 清局部锁存。  
4. **首因与有界计数**：`first_fault/first_fault_ms` 只记录一次；同一持续故障不每 tick 增计数；`trip_count` 饱和；SYS_DIAG 输出首因/计数/当前故障。  
5. **NVM 现场保护**：schema `PARAM_STORE_VERSION=3`；v2/旧记录保留但不自动应用；无自动擦除/压缩；满扇区/脏槽只读/拒绝保存并上报；电压不再自动使用 NVM 标定，恢复名义 `gain=8864, offset=0`；旧/满状态需人工备份和维护。  
6. **ADC 诊断**：保持 PC4/PA5、固定 rank、分压与阈值不变；`board_analog_refresh` 增加 start/超时/OVR/EOS/rank 错误计数，失败不更新缓存、不伪造有效；新增 `BoardAdcDiag` 与 SYS_DIAG。  
7. **启动/异常可达性**：PWM 初始化失败不再阻止 LCD/PC/BLE/app 启动；自检失败进入 FAULT 且 ARM 拒绝；`board_panic` >3 次进入输出关闭、看门狗受控的明确 park，避免无限重启/永久关中断 WFI；栈增大（control 1024 / comm 640 / telemetry 512 / diag 512 words）。  
8. **PC/Android 适配**：V1.5.4.2 版本、SYS_DIAG 解码/显示、bit15 门控、策略提示区分实时 PE2/电源与硬故障 PE3；保留旧固件降级路径。  
9. **测试**：主机 BENCH/RUN、SIM 契约、fake-BSP/FreeRTOS APP 集成（启动等待、ADC 单次/持续无效/计数、慢降、PE2/PE3、电机隔离、PC/BLE、500 ms/10 s 断链、看门狗/初始化失败、诊断降级、队列/STOP、参数保存不预切）；PC 75 项；Android JVM 协议/策略。

## 4. 构建与测试（真实结果摘要，详见 `V1.5.4.2_TEST_REPORT.md`）

- `python Tools\build.py host`：BENCH/RUN/SIM + fake-BSP APP 集成全部通过。  
- `python Tools\build.py arm --profile all`：SIM/BENCH/RUN 通过，0 警告。  
- Keil RUN：`0 Error(s), 0 Warning(s)`；Code 70,748 / RO 10,928 / RW 204 / ZI 29,260（最终以当前日志为准）。  
- PC `python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive`：75 项通过（旧 V1.5.4 基线 72 + SYS_DIAG）。  
- Android JVM：协议向量、V1.5.4.2 SYS_DIAG、BLE 策略通过；APK code 15 / versionName 1.5.4.2 构建并签名（debug key）。  
- 未执行：真实电池/电源测量、ST-Link、实物 ARM、舵机/电机、烧录现场 Flash、30 min 运行、温升/电流、真实 IWDG/HardFault、任务高水位、MSP 栈。

## 5. 仍未闭合的风险（按优先级）

- **P0 现场**：电池/电源路径/ADC raw 的独立测量；主板 5 V/3.3 V/NRST/SWD/ST-Link；LCD 背光/供电；真实供电是否导致缓降。  
- **P0 软件交付**：最终 HEX/PC/APK/恢复包/归档哈希与 Git 同步；Codex 只读审查；不能宣称根因全部闭合。  
- **P1 电机**：PB4/PB5/PB6/PB7、PC13–15、编码器输出类型/掉电、TB6612 端子顺序、V3.2 硬件阻断项；无动力逐针检查前不做电机带载。  
- **P2 电机专项**：开环多档、编码器/RPM 标定、闭环（默认仍关闭）、堵转/温升/电流/30 min；电流传感器不存在，不得虚构电流或精确堵转。  
- **文档**：旧 V1.5.4/V1.5.3 文档保留历史；V1.5.4.2 以本文、INCIDENT、RECOVERY_OPERATIONS、RELEASE_MANIFEST、TEST_REPORT 为准。

## 6. 安全边界（再次强调）

本候选**保留硬件急停/停止/断链/限幅/过欠压/看门狗保护**；未硬编码正常电压，未把 ADC 无效标成有效，未扩大危险电压窗口，未删除急停，未取消停止/断链/限幅，未伪造反馈或强制 ARM。真实动作只能由负责人在确认供电、动力隔离、独立测量并明确批准后执行。  
