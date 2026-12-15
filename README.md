# 机甲杯机器人电控 V1.5.4.2 严重回归修复与主控恢复候选

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：固件、安卓遥控、PC 上位机、接线/配电资料、测试与事故调查。  
**当前是软件整改候选，不是已恢复的实物系统。** 真实电池/电源、ADC raw、ST-Link、舵机/电机实物均待负责人按恢复清单验证。

> **先看这里**
> - 成功冻结基线（不可移动/覆盖）：`servo-release-20261215` → `0949ca7`；固件 V1.5.3、PC V1.5.3M1、Android V1.5.3M1a(code 12)。
> - 故障版本：`motor/v1.5.4` → `c4d1c52`；现场报告见 `docs/INCIDENT_V1.5.4_REGRESSION.md`。
> - 本轮分支：`motor/v1.5.4.2-recovery`（从冻结源码重建，逐项移植，未合并 `main`）。
> - 当前状态以 [`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)；事故调查 [`docs/INCIDENT_V1.5.4_REGRESSION.md`](docs/INCIDENT_V1.5.4_REGRESSION.md)；现场恢复步骤 [`docs/V1.5.4.2_RECOVERY_OPERATIONS.md`](docs/V1.5.4.2_RECOVERY_OPERATIONS.md)；交付清单 [`docs/V1.5.4.2_RELEASE_MANIFEST.md`](docs/V1.5.4.2_RELEASE_MANIFEST.md)。
> - 事故根因分层：软件上已确认“电压故障每 5 ms 重锁、启动/急停 PE3 强制、电机局部故障全局化、旧 NVM 自动应用/启动压缩、PWM 失败全机 panic”；**真实约 12 V→4 V 缓降、最终 LCD/SWD 失能、ST-Link 不能烧录没有被证实为纯软件原因**，必须先独立测电池/电源，不得反复带电试错。

## 一、版本身份与冻结记录（2026-12-15）

| 项目 | 版本/身份 | 说明 |
|---|---|---|
| 成功基线固件 | V1.5.3 | `chen_bot_v_1.5.3.hex` SHA-256 `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| 成功基线 PC | V1.5.3M1 | `pc_host/gui.py`（LF 内容 SHA-256 `388E54B95E372A2D960293D27BE9159DA38ED53385D88E98D0A97104B3340B1A`） |
| 成功基线 Android | 1.5.3M1a / code 12 | `android/chen_bot_v1.5.3m1a.apk` |
| 故障版本 | V1.5.4 / `c4d1c52` | 仅在 `motor/v1.5.4`、故障备份和归档中保留 |
| **本轮候选** | **固件 1.5.4.2 / PC V1.5.4.2 / Android 1.5.4.2(code 15)** | 新产物不覆盖旧成功产物 |
| 协议 | 0x10 | STATUS 48/36 B、MOTOR_DIAG、BUILD_INFO 保留；新增只读 SYS_DIAG 0x13→0x93 |
| 硬件依据 | V3.2 | SHA-256 `1C8358F3F74EC96053F60FC2D50E20E9F43141CD2B1DCF68883A23CFF5DBEA94`，未改 |

- `main` 基线（任务下达时）：`6511747ba389e76641ecdd7823b98f9ad4f508f9`；`motor/v1.5.4`：`c4d1c522c666163219fe57c288743977ff7df81c`；远程未见完整 V1.5.4.1。  
- **成功归档**：`C:\Users\33515\Desktop\rm_v_1_0_archives\rm_v_1_0_V1.5.3M1_SERVO_RELEASE_20261215.zip`（4,425,899,653 B，SHA-256 `FB2C584B6BB28567336303788641339E8372ECFA8E7CB3850565028776FFB123`，4206 文件；未改）。  
- **故障现场备份**：`...\V1.5.4_FAULT_SCENE_20261215_1605.zip`（5,664,550 B；SHA-256 `C3D51ADFCD6D77B2E42B11EC7FD80C268B7C1B59545BB58CA2176CA3371302E8`）；bundle 35,117,411 B（`2D79DC1A...CF74A73`）。  
- **独立恢复包**：`...\V1.5.4.2_RESTORE_KIT_20261215_1605\`（原成功 HEX/APK/PC M1 + README/SHA256；V1.5.4.2 候选追加后由 MANIFEST 最终记录）。

## 二、V1.5.4.2 核心整改（软件层）

1. **电源与 ADC 资格**：`PowerMonitor` 500 ms 有界启动等待、20 ms 无效宽限、100 ms 稳定恢复；严重越界即时 fault；不发布假有效；恢复不自动 ARM、不需要 PE3。  
2. **恢复成功舵机路径**：PE2 实时联锁（释放自动 STANDBY，不自动 ARM）；PE3 仅清 IWDG/boot、10 s 断链、设备/自检等硬故障；普通 STOP/上电/PE2 释放/电压恢复无需 PE3；200 ms 非零 MOTION 死手、300 ms 舵机保持、500 ms/10 s 断链保持。  
3. **故障域**：新增 `FAULT_MOTOR` 局部域；stall/encoder/电机驱动失败仅停电机/底盘，不撤健康舵机；电源/急停/10 s 断链/主控完整性仍全局。  
4. **NVM 现场保护**：schema v3；v2 历史记录保留但不自动应用；禁用自动擦除/压缩；满扇区只读/拒绝保存；电压恢复名义 `gain=8864/offset=0`；旧/满状态需人工备份与维护。  
5. **ADC 诊断**：保持 PC4/PA5、固定 rank、分压与阈值；增加 start/超时/OVR/EOS/rank 错误计数、raw、年龄、连续有效/无效计数；失败不更新缓存。  
6. **启动可达性**：PWM 失败不再全机 panic；LCD/PC/BLE/app 仍启动、ARM 拒绝；`board_panic` 超过 3 次进入安全 park；栈增大；保留硬件急停/停止/断链/限幅/看门狗。  
7. **诊断/兼容**：SYS_DIAG 64 B layout 1（feature bit15）；STATUS 48/36 B 与 VERSION 12 B 不变；PC/Android bit15 门控；PC/Android 策略提示区分 PE2/电源实时条件与硬故障 PE3。  
8. **测试**：主机 BENCH/RUN/SIM + fake-BSP APP 集成；PC 74 项；Android 协议/向量/BLE 策略；ARM 三 profile；Keil 0 Error/0 Warning（详见 `docs/V1.5.4.2_TEST_REPORT.md`）。

## 三、实际测试/构建命令

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0\chen_bot_v_1_0
python Tools\build.py host
python Tools\build.py arm --profile all
# Keil RUN（不烧录）：
D:\keil5\UV4\UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0 -o ..\..\build\keil_v1542_build.log

cd ..\pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive
cd ..\android
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

已实际通过：主机全量（含 `tests_app.exe`）、PC 74 项、Android V1.5.4.2 协议/向量/BLE 策略、Android APK 构建、ARM 三 profile、Keil RUN。  
**未执行**：真实电池/电源/ADC/SWD/LCD/急停/舵机/电机/带载/温升/30 min/真机 Android；不要把这些写成通过。

## 四、必须现场确认的阻断项（未关闭）

- **电源**：电池总压/单节、XT30、U4、保险、5 V/3.3 V、PC4 分压、VDDA/参考、实际电流/温度；4S 若被独立测为约 4 V 属严重过放，停用并交专业人员。  
- **调试**：NRST、SWD/NRST 连接、ST-Link 错误原文、目标电压、复位原因；LCD 背光/供电；不能把“LCD 不亮”都归为固件。  
- **硬件**：PB4/PB5（LCD SPI1_MISO/CAN2 冲突）、PB6/PB7 连接器、PC13–15 可控 5V/BLE 供电、编码器输出类型/掉电、TB6612 与 V3.2 端子顺序；无动力逐针确认前不做电机带载。  
- **控制**：真实 PE2/PE3、K1/K2 线圈/触点、舵机 5V/7.4V、TB6612 VM=5 V（4S 不得直连）、PWM 20 kHz/50 Hz、电流/温升/30 min。  
- **软件未验**：真实 IWDG/HardFault、任务/MSP 栈高水位、ADC/IMU 阻塞预算、真实编码器 4680 计数/圈、RPM、闭环（默认仍关闭）。  
- **合规**：电流传感器/舵机位置反馈不存在，不虚构电流或精确堵转；无单节采样不声称具备单节保护；未自动执行任何烧录/擦除/ARM/驱动。

## 五、目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（V1.5.4.2 分支工作区；Keil + 源码 + Tools + 主机/fake-BSP 测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.4.2.hex` | 本轮 RUN 候选（最终哈希/大小见 MANIFEST；不覆盖旧 HEX） |
| `pc_host/` | PC 上位机 V1.5.4.2（SYS_DIAG、MOTOR_DIAG、BUILD_INFO、有线遥控、只读工具） |
| `android/` | Android 1.5.4.2/code 15（debug 签名）；旧成功 APK 保留 |
| `docs/` | CURRENT_STATE、INCIDENT、RECOVERY_OPERATIONS、RELEASE_MANIFEST、TEST_REPORT、PROTOCOL、硬件/调试等 |
| `diag_photo/` | 既有 V1.5.4/V1.5.3 接线/配电图；本轮未改硬件/图纸 |
| `hard1/` | 原厂资料与厂商库（只读，不进 Git） |
| 归档目录 | `C:\Users\33515\Desktop\rm_v_1_0_archives\`（成功 ZIP、故障现场、恢复包、本轮包） |

## 六、后续顺序

**P0**：按 `V1.5.4.2_RECOVERY_OPERATIONS.md` 断电测电池/电源 → 只读 SWD/备份 → 恢复原 V1.5.3 + PC M1/Android M1a → 独立测量与只读诊断 → 再由负责人评估 V1.5.4.2 候选。  
**P1**：无动力逐针核验、真实中断/看门狗/任务高水位、恢复包/归档/Git 核对。  
**P2**：P0 复核通过后才进入电机速度专项、编码器/RPM、闭环、温升/30 min。  
