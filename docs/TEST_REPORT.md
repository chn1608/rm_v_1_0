# 测试报告 V1.5.3

日期：2026-12-14　｜　版本：1.5.3　｜　环境：本机 Windows，Keil V5.06 update 5，GCC 8.1.0，
Python 3.14，JDK 17，Android build-tools 34.0.0 / android-35

**规则**：本报告只记录**实际执行过**的结果。需要实物才能判定的项目列在 §5，未打勾。

成功基线：`v1.5.3-servo-pass-20261214`（`ead9f7333b5044529f66ca8c3a083e256b4d44bf`）。成功版固件/APK 与维护基线相同，详见 §5.1。

## 1. 构建

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error(s), 0 Warning(s)** |
| 镜像尺寸 | — | Code 63,304 / RO-data 10,896 / RW-data 164 / ZI-data 25,140 |
| ARM SIM | `python Tools\build.py arm --profile SIM` | 通过，无警告 |
| ARM BENCH | `python Tools\build.py arm --profile BENCH` | 通过，无警告 |
| ARM RUN | `python Tools\build.py arm --profile RUN` | 通过，无警告 |
| 安卓 APK | `powershell -File android\build.ps1` | 通过；`aapt2`：`com.chenbot.remote` versionCode 10 / versionName 1.5.3 / targetSdk 35 |

## 2. 主机单元测试（GCC，`python Tools\build.py host`）

17 组用例（`-DCHEN_PROFILE=2`）+ SIM 契约（`-DCHEN_PROFILE=1`），全部通过：

| 组 | 覆盖内容 |
|---|---|
| protocol | 编码/CRC、逐字节重组、前导噪声、损坏 CRC 拒绝、连续两帧 + 半帧过期 |
| params | 22 项默认值、越界拒绝、类别停机约束、舵机耦合限位、命名查找、无 K1/K2 参数 |
| param_store | 记录版本 2、版本 1 记录被拒、编解码往返、单比特翻转拒绝、CRC 合法但越界拒绝、无 Flash 时如实失败 |
| safety_arm | **V1.5.3：新鲜启动无需 PE3 即可 ARM；STOP 后无需 PE3 再 ARM**；BLE/PC 两种 owner；会话号递增；序列号严格递增；越界拒绝；软故障清除 |
| safety_link | 500 ms 降级（保动力）、10 s 断电锁存、恢复后需 PE3 清硬故障、会话号前进 |
| safety_pc_link | PC 会话按 PC 链路监督；BLE 死链不影响 PC 会话 |
| safety_estop | **V1.5.3：PE2 置为触发时状态仍为 STANDBY/REMOTE_ACTIVE；不产生 FAULT_ESTOP；ARM 仍成功** |
| safety_idle_arm | **V1.5.3：ARM 后未发 MOTION、或发出 `(0,0)` 后超过 200 ms 仍保持 active；只有非零 MOTION 后 200 ms 无刷新才退 STANDBY** |
| safety_servo | 300 ms 舵机超时不影响底盘、保持最后脉宽、越界拒绝 |
| chassis | 斜坡、转向分配、换向经过零点、无权限归零 |
| stall_guard | 满占空 500 ms 触发、释放后复位、低占空长时间不触发 |
| servo | 中位、速率限制、限位夹紧、非法标定拒绝 |
| pid | 比例输出、饱和与抗积分饱和、非法参数拒绝 |
| speed_loop | 关闭时直通、无测量退化开环、单位增益输出、零命令复位 |
| keys | 官方窗口判定、间隙不误触发、消抖与释放回弹 |
| snapshot | 48 字节 layout 2、40/42 发送 `0xFFFF`、flags/flags2、20 字节健康帧 |
| debug | 只读/状态变更分流、版本 12 字节与功能位图（RELAY 位 = 0）、PC owner ARM/MOTION、任意来源 STOP、**硬故障锁存时 ARM 返回 `NAK 7` 且 PE3 清除后成功**、运动中拒存参数 |
| SIM 契约（独立可执行文件，`-DCHEN_PROFILE=1`） | `CHEN_REAL_OUTPUTS==0`；ARM 仍被拒；MOTION/SERVO 被拒；`want_power` 恒 false |

## 3. PC、安卓与上位机冒烟

| 项目 | 命令 | 结果 |
|---|---|---|
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | **15 项通过**（含 0xFFFF 未装配哨兵、ACK sequence、负舵机角度） |
| 安卓协议向量 | `javac` + `java com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt` | `android protocol vectors ok (5 vectors)` |
| PC GUI 冒烟 | Tk 窗口 + 模拟串口链路（本地脚本，非仓库测试） | 状态/控制权中文显示；ARM 后自动发 100 ms MOTION；STOP 后停止保持；断线清状态；NAK 前缀，通过 |

本轮同时修复了上位机负舵机角度解码：`STATUS` 的舵机角度为有符号 16 位，旧 `decode_status`
把负值再按 `H` 无符号打包，导致轮询线程抛出 `'H' format requires 0 <= number <= 65535`；
GUI 的错误路径自动发 STOP 并断开。新实现直接使用有符号字段，`test_negative_servo_angle` 覆盖。

V1.5.3 进一步修复：200 ms 死手只在非零运动指令期间启用，`(0,0)` 清除，ARM 后空闲/松手不再出现
`0x00000008 (timeout)`；PC 事件区的 NAK 前缀改为 `NAK ...`，不再显示成 ACK。

## 4. 构建产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1.5.3.hex` | 209,220 B | `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| `chen_bot_v1.5.3.apk` | 29,075 B | `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681` |
| `wiring_v1.5.3.png` | 452,683 B | `9257BA16B8BB630DDEC47DEA556FC2D141BBF68F457B2509AB15781A832EB82B` |
| `power_distribution_v1.5.3.png` | 304,363 B | `2975748F071046A92273F7464804B40872B67959EC0276F1885D445E0068C18B` |

`aapt2 dump badging` 确认包名 `com.chenbot.remote`、versionCode 10、versionName 1.5.3、minSdk 23。

## 5. 实物验证

### 5.1 V1.5.3 舵机实物验证里程碑（2026-12-14，负责人回执）

**结论**：负责人明确报告 V1.5.3 舵机角度控制已在实物上成功：PC 上位机下发的 SERVO 指令使 LD-220MG
产生相应动作，固件 STATUS 中的舵机角度与脉宽能够回传并在 PC 上显示。该结论**仅覆盖 PC 有线、已验证
安全行程内的舵机指令响应**，不等同于全部动力设备、完整角度精度、舵机全行程或整车安全验收。

| 项目 | 实际记录 |
|---|---|
| 日期 / 来源 | 2026-12-14；负责人现场实测回执；现场截图本地留存，未上传公开仓库 |
| 固件 / 配置 | V1.5.3 RUN；PC 连接显示 `固件 1.5.3 · RUN`；COM10 / 115200 / 协议 0x10 |
| 成功基线 | `ead9f7333b5044529f66ca8c3a083e256b4d44bf`；标签 `v1.5.3-servo-pass-20261214`（已推送）；维护分支 `maintenance/v1.5.3m1` |
| 现场镜像 | `chen_bot_v1.5.3.hex`；209,220 B；SHA-256 `A9B82E41437A0A0D1154C58D5E890756E305C2C558C3FFA5FC9AB9D6AD6E3A08` |
| 实际 PC 工具 | `pc_host/gui.py` SHA-256 `E4059BAAF6622B53D8A621C37BF8BF1552661E6701203E8669A4B6DB94422D18`；`protocol.py` `31B6101075F02F741A8A47A577195C654720CB2A8097C71CC5061850A9F80B10`；`serial_link.py` `499037E4A81F7BC524F35D724A766403831DC89455CB095255520C64AE0058DC` |
| 现场截图数据 | 电池 14.62 V；遥测脉宽 1760 µs；指令角度 23400 m°（+23.4°）；左右轮输出 0‰、转速 0 rpm；有效帧 36029、错误帧 0；最大循环 120 µs；运行时间 1944 s；K1/K2 后电压未装配；远程 / PC 控制 / 动力已接通 |
| 实际动作 | 负责人确认舵机在 PC 指令后有相应运动；固件角度与脉宽回传并在 PC 显示 |
| 观察但未归因 | 滑块本地值 1610 µs 与该帧遥测 1760 µs 不同；历史事件区曾出现 code 5。截图只能证明当时状态，不能据此断言历史 NAK 已消失或滑块差异的唯一原因 |
| 反馈性质 | LD-220MG 无外部位置反馈；回传是指令角度及软件计算的输出脉宽，不是独立测量的机械位置；没有闭环位置精度结论 |
| 参数记录 | `servo_slew_us`、`telemetry_ms`、实际舵机限位等现场值未读取，**待负责人确认**；本轮未自动烧录、未读取或改写板上 Flash |
| 备份 | 本机桌面完整备份 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207`：3955 文件 / 4,652,009,474 B，含 `.git`；逐文件 SHA-256 比对 0 不匹配；快速恢复集 `_SUCCESS_RESTORE` |

**未测边界**：底盘电机、编码器、堵转、BLE 真机遥控、PC 有线方向/STOP、ARM 空闲保持与断链、
急停仅显示与 PE3 清硬故障、舵机全行程/机械中位/角度精度/负载、30 min 连续运行均未被本次回执覆盖。
本里程碑**不自行给中期考核任何项目记分**；详见 §5.2 与 §6。

### 5.2 其余实物验证项

| # | 项目 | 判据 | 状态 |
|---|---|---|---|
| H1 | 烧录后版本 | LCD `V1.5.3`；VERSION 应答 1/5/3；配置 RUN；功能位 relay-fb = 0 | 部分：PC 显示 V1.5.3 RUN（2026-12-14）；LCD/VERSION/功能位完整独立核对待做 |
| H2 | 急停仅显示 | **PE2 触发时 LCD/PC 显示“急停触发”，但状态不变、ARM 仍成功**；不产生故障码 `0x20` | 未执行 |
| H3 | PC 有线遥控 | 不按 PE3，直接 ARM 成功；方向/舵机/STOP 生效；ACK/NAK 带命令名 | 部分：PC 有线舵机控制已实测（§5.1）；方向/STOP、待机 ARM 保持、断链待验 |
| H4 | PC 断链 | 拔 USB-UART：500 ms 停运动，10 s 断电锁存 | 未执行 |
| H5 | BLE 回归 | 安卓 1.5.3 扫描/连接/ARM/方向/舵机/STOP 全部可用 | 未执行 |
| H6 | 无继电器回读 | LCD K1/K2 显示 N/A、继电器反馈 N/A；STATUS 40/42 = 0xFFFF | 部分：截图显示 K1/K2 后电压未装配；STATUS 40/42 = 0xFFFF 待协议核对 |
| H7 | IMU | LCD IMU 行显示正常；`0x0E` 原始计数随姿态变化 | 未执行 |
| H8 | PE3 硬故障清除 | 制造硬故障（如 10 s 断链）后 ARM 报 `NAK 7`；按 PE3 后可 ARM | 未执行 |
| H9 | 断链两段（BLE） | 500 ms 停、10 s 断电锁存 | 未执行 |
| H10 | 堵转限时 | 满占空 2 s 归零并报 stall | 未执行 |
| H11 | 电压标定 | PC4 两点标定误差 <2% | 未执行 |
| H12 | 30 min 连续 | 无复位、无热关断 | 未执行 |
| H13 | 看门狗复位 | 人为制造任务卡死 → 复位 + `FAULT_WATCHDOG` | 未执行 |
| H14 | 空闲 ARM 与保持 | ARM 后空闲/发出 (0,0) 后 >200 ms 不 timeout；只有非零运动中断才报 0x8；松开方向会话保持；STOP 后正常退出 | 未执行（截图中的 1944 s 运行时间不能替代受控空闲保持测试） |
| H15 | 现有接线兼容 | PE2/PE3 保持现有接线，急停 NC1（若保留）按下时 K1/K2 硬件释放 | 未执行 |

## 6. 局限

- 编码器 4680 计数/圈只用器件参数换算，**未在实车核对**；轮径 65 mm 未实测，因此不输出 m/s。
- 速度闭环默认关闭，PID 与 `motor_max_rpm` 都是未标定的占位值。
- Flash 参数区的追加写与启动整理只在主机侧验证了记录编解码，**未做掉电中断测试**。
- 看门狗只在代码层面成立，实际复位行为未验证。
- 安卓端只做了构建与静态校验，未在真机上完成一次完整遥控。
- 2026-12-14 已实际验证 PC 有线舵机角度控制子项（§5.1）；急停/再使能放宽、待机 ARM、PC 会话保持、
  底盘电机、编码器、BLE 真机遥控、PC 有线方向/STOP 等仍未验证。
- 舵机回传为目标/软件计算的指令角度与输出脉宽，不是独立机械位置测量；全行程、机械中位、角度精度、
  负载特性未验收。
- 本次没有做"清空历史工程后从头克隆"的复现；本次从同一工作区重建。
