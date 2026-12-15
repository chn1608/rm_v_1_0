# 机甲杯机器人电控 V1.5.4 电机专项基础更新（冻结舵机基线 V1.5.3M1 / Android M1a）

STM32H723VGT6（达妙 MC02 / DM-MC-Board02）双轮底盘 + LD-220MG 转向舵机的完整电控工程：
固件、安卓遥控、PC 上位机、接线与配电资料、测试报告。

> **先看这里**：V1.5.4 是**电机专项基础审查与更新版**，已推送远程 `motor/v1.5.4` 分支，**未合并 `main`**。
> 它恢复了 V3.2 要求的 PE2 急停联锁、PE3 再使能、电压 fail-closed，并补上电机堵转/编码器/诊断/参数生效等基础；
> **没有做电机带载、编码器标定、闭环、温升或 30 min 实测**，且硬件引脚/供电仍有阻断项（见下）。
> 舵机成功基线保持冻结，不被本版覆盖。正式现场结论以 [`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md) 与
> [`docs/V1.5.4_MOTOR_AUDIT.md`](docs/V1.5.4_MOTOR_AUDIT.md) 为准。

## 当前版本与冻结记录

- **开发版本**：固件 `1.5.4`（VERSION 仍 3 字节 1/5/4，完整字符串由 `BUILD_INFO` 返回）；PC `V1.5.4`；Android `1.5.4` / versionCode 13。
- **开发分支**：`motor/v1.5.4`；后续迭代统一 `V1.5.4.1`、`V1.5.4.2`……。
- **舵机成功冻结（2026-12-15）**：tag `servo-release-20261215` → 源码 `0949ca7`；冻结文档提交 `6511747`，
  当前远程 `main` 与 `maintenance/v1.5.3m1` 指向 `6511747`（tag 本身仍 `0949ca7`）。冻结 tag、旧 HEX/APK、旧图不移动、不覆盖。
- **冻结组合**：固件 `1.5.3`（HEX `A9B82E...6E3A08`）+ PC `V1.5.3M1` + Android `1.5.3M1a`（code 12）；
  负责人报告 2026-12-14 完成 V1.5.3 舵机实物角度控制，随后 PC 有线与 Android BLE 远程舵机控制成功。
  现场为负责人报告，仓库无独立手机/PC 真机日志；板载镜像/已装 APK 与文件的一致性不能由软件证明。
- **本地完整归档**：`C:\Users\33515\Desktop\rm_v_1_0_archives\rm_v_1_0_V1.5.3M1_SERVO_RELEASE_20261215.zip`
  （4,425,899,653 B，SHA-256 `FB2C584B6BB28567336303788641339E8372ECFA8E7CB3850565028776FFB123`，4206 文件；不入 Git）。
  同目录有 `.bundle`、`FREEZE_MANIFEST`、`VERIFICATION_REPORT`、`SHA256SUMS`。
- **前序成功基线**：`v1.5.3-servo-pass-20261214`（`ead9f73`）；原 `chen_bot_v1.5.3.hex`、`chen_bot_v1.5.3.apk` 保留。
- **硬件依据**：[`硬件方案 V3.2`](机甲杯电控_硬件选型与架构方案_软件同学最终交付版V3.2.md)
  （SHA-256 `1C8358F3...5DBEA94`；V3.0 文件保留为历史）。V3.2 未改一字；差异/勘误见 `docs/V1.5.4_MOTOR_AUDIT.md`。
- **官方中期提交**：截止 **2026-12-20 23:59**；需视频、技术文档、代码与仓库地址；三方向至少两方向 B 级。AI 不自行评分。
- **工程规范**：[`V_1.2.md`](V_1.2.md)；当前状态：[`docs/CURRENT_STATE.md`](docs/CURRENT_STATE.md)。

## V1.5.4 实际更新（代码/测试层面，非实物验证）

1. **安全策略恢复**：RUN/BENCH PE2 急停联锁；上电/复位、硬故障、长断链/重连、急停释放后必须 PE3；
   普通 STOP 与软故障（超时/堵转/编码器）后可直接重新 ARM；电压无效/越界 fail-closed；PE3 在活动态被拒绝。
2. **请求/STOP 纪律**：入队抓 session/epoch/rx_ms；STOP/故障/失权清空队列并递增 epoch；旧 session/epoch/超时请求 NAK；
   每 tick 最多 8 条；本地 STOP 任意 owner 生效且不入环；本地按键不向 BLE 发应答；故障/失权同周期禁止新斜坡。
3. **电机保护**：按轮反馈堵转（输出 ≥200‰、200 ms 启动/换向宽限、默认 2000 ms 零速/无效反馈）＋
   共享高占空预算（700‰/10 s/5000 ms 双轮合计）；`stall_ms` 上限 2000、`reversal_ticks` 下限 1；
   速度斜坡只在 armed+power ready 时推进；STOP/故障先断 STBY 再清零；方向切换有 STBY/UG 防御。
4. **闭环**：默认关闭；使能后反馈无效返回 0 并报 `FAULT_ENCODER`，不再静默退回开环；编码器/方向/每圈计数仍未标定。
5. **编码器/NVM/参数**：自由运行 16 位差值；CKD=DIV4 + 滤波 15（≈4.27 µs，按 RM 计算）；NVM load 真正回写、
   脏槽追加、满扇区启动压缩；`motion_timeout` 接入；斜坡/舵机斜率/遥测窗口/停机参数重配；`PARAM_SAVE` 不再预切动力。
6. **诊断/兼容**：新增只读 `MOTOR_DIAG 0x0F→0x8F`（64B）与 `BUILD_INFO 0x12→0x92`（16B）；feature bit13/14；
   STATUS 48B/36B 与 VERSION 12B 不变；PC/Android 旧固件兼容；HMI 补方向/使能。
7. **测试/构建**：主机 BENCH+RUN+SIM；ARM 三 profile 0 警告；Keil RUN 0 Error/0 Warning（Code=68220）；
   PC 72 项；Android 构建/协议/BLE 策略；全部详见 `docs/TEST_REPORT.md` §10。

## 必须先看的阻断与未验项

- **硬件阻断（未关闭）**：PB5=CAN2_RX（U3 收发器）与左编码器 E1B 冲突；PB4 与 LCD SPI1_MISO 共用；
  PB6/PB7 与 CAN2/摄像头连接器未登记；PC13–15 可控 5V 与 BLE 供电路径未确认；编码器输出类型/掉电电平未测。
  **在负责人完成无动力测量前，不进行电机带载测试。**
- **电机未验**：K1/K2/VM/VCC/STBY、20 kHz 波形、方向、开环多档、堵转、断链/超时、编码器计数/RPM、闭环、
  温升/电流、30 min 连续运行全部**未执行**；V3.2 §10.4 G1–G5、§12.1 A-01–A-04 未关闭。
- **软件缺口**：没有 fake-BSP/FreeRTOS 的 APP 控制链集成测试；`board.c` 只做编译/代码审查；ADC/IMU 阻塞、
  MSP 栈高水位、IWDG/WFI 异常路径、伺服/限位参数热应用、`arm_require_local` 语义等仍待 V1.5.4.1。
- **舵机**：300 ms 行为保持冻结成功语义（不改为严格冻结当前脉宽）；PE9/TIM1/限位/速率/中心未改；无新硬件实测。

## 目录

| 路径 | 内容 |
|---|---|
| `chen_bot_v_1_0/` | 唯一正式固件工程（V1.5.4 工作区；Keil MDK-ARM + 源码 + 工具 + 主机测试） |
| `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.4.hex` | V1.5.4 RUN 构建产物（新文件；不覆盖 `chen_bot_v1.5.3.hex`） |
| `android/` | 安卓源码；V1.5.4 APK `chen_bot_v1.5.4.apk`（code 13）；旧 `chen_bot_v1.5.3*.apk` 保留 |
| `pc_host/` | PC 上位机 V1.5.4（Python + pyserial；主动遥测、电机诊断、完整版本、有线遥控） |
| `docs/` | 状态、协议、硬件接口、引脚、任务、验收、测试报告、V1.5.4 审计、PC/安卓说明 |
| `diag_photo/` | `wiring_v1.5.4.*`、`power_distribution_v1.5.4.*`（新图）；旧 `v1.5.3` 图保留历史 |
| `hard1/` | 原厂资料与厂商库（只读，不进 Git：HAL / CMSIS / FreeRTOS / 手册） |

## 构建与测试（真实命令）

```powershell
# 主机测试：BENCH + RUN + SIM（V1.5.4 新增 RUN 与反馈/诊断用例）
cd chen_bot_v_1_0
python Tools\build.py host

# ARM 三 profile 编译（SIM/BENCH/RUN）
python Tools\build.py arm --profile all

# Keil RUN 重建（0 Error/0 Warning；不烧录）
D:\keil5\UV4\UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0 -o C:\...\keil_v154.log

# PC（72 项）
cd ..\pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive -v

# Android
cd ..\android
powershell -ExecutionPolicy Bypass -File .\build.ps1   # chen_bot_v1.5.4.apk / code 13 / 1.5.4
# 协议向量/BLE 策略命令见 docs/ANDROID.md
```

> 构建依赖 `hard1/`（约 2.4 GB，未进 Git）；新克隆需放入原厂 `mc02_control`，见 `docs/DEBUG_GUIDE.md`。
> 固件不自动烧录、不带载；烧录/电机/手机/台架验证由负责人执行。

## 版本纪律与回滚

- 固件版本唯一来源：`chen_bot_v_1_0/Firmware/Config/version.h`（1.5.4）；Keil define 与 `keil_project.py` 已同步 1.5.4。
- V1.5.4 产物不覆盖冻结产物：`chen_bot_v1.5.4.hex`、`chen_bot_v1.5.4.apk` 为新文件；旧 `v1.5.3*` 保持原哈希。
- 冻结 tag `servo-release-20261215`、`v1.5.3-servo-pass-20261214` 不移动；`main`/`maintenance/v1.5.3m1` 保持冻结文档提交 `6511747`。
- V1.5.4 合并 `main` 前必须由负责人确认：硬件阻断、PE2/PE3 现场、舵机回归、PC/Android 真机与台架门禁。
- 回滚：固件/APK 用旧 V1.5.3 产物；PC 用冻结 tag 的 `pc_host`；图纸用 `diag_photo/*v1.5.3*`。

## V1.5.3M1 / M1a 冻结基线说明（历史，保留）

- **PC M1**：只改接收/显示与 UI；主动遥测、回退查询、最新快照/事件分离、度显示、目标/输出区分；
  100 ms keepalive、零/非零运动、STOP/DISARM、断线/关闭清理保留；40 项测试通过。
- **Android M1a**：BLE 会话/UI 维护 + code 11 启动闪退兼容性热修（移除 API 29/30 类引用和 Manifest 主题，恢复平台默认主题）；
  构建/协议向量/策略测试通过；**真机 BLE/启动仍需负责人复测**。
- **M1/M1a 不重烧固件**：固件仍 `1.5.3`；PC 标题 `V1.5.3M1`、Android `1.5.3M1a`（code 12）。
- **V1.5.3 台架策略（历史）**：PE2 仅显示、PE3 只清硬故障、无需 PE3 可 ARM；**该策略在 V1.5.4 已被替换，禁止当作实车安全设计**。
- 完整冻结/归档记录见 `docs/CURRENT_STATE.md` §0 与 `docs/TEST_REPORT.md` §9。

## 未闭合项入口

[`docs/V1.5.4_MOTOR_AUDIT.md`](docs/V1.5.4_MOTOR_AUDIT.md)、[`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、
[`docs/OPEN_QUESTIONS.md`](docs/OPEN_QUESTIONS.md)、[`docs/TEST_REPORT.md`](docs/TEST_REPORT.md) §10。

AI 不烧录、不带载、不伪造测试数据；所有现场数据与最终提交由负责人确认。
