# 测试报告 V1.5.3

日期：2026-12-14　｜　版本：1.5.3　｜　环境：本机 Windows，Keil V5.06 update 5，GCC 8.1.0，
Python 3.14，JDK 17，Android build-tools 34.0.0 / android-35

**规则**：本报告只记录**实际执行过**的结果。需要实物才能判定的项目列在 §5，未打勾。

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

## 5. 实物验证（未执行，需负责人完成）

| # | 项目 | 判据 | 状态 |
|---|---|---|---|
| H1 | 烧录后版本 | LCD `V1.5.3`；VERSION 应答 1/5/3；配置 RUN；功能位 relay-fb = 0 | 未执行 |
| H2 | 急停仅显示 | **PE2 触发时 LCD/PC 显示“急停触发”，但状态不变、ARM 仍成功**；不产生故障码 `0x20` | 未执行 |
| H3 | PC 有线遥控 | 不按 PE3，直接 ARM 成功；方向/舵机/STOP 生效；ACK/NAK 带命令名 | 未执行 |
| H4 | PC 断链 | 拔 USB-UART：500 ms 停运动，10 s 断电锁存 | 未执行 |
| H5 | BLE 回归 | 安卓 1.5.3 扫描/连接/ARM/方向/舵机/STOP 全部可用 | 未执行 |
| H6 | 无继电器回读 | LCD K1/K2 显示 N/A、继电器反馈 N/A；STATUS 40/42 = 0xFFFF | 未执行 |
| H7 | IMU | LCD IMU 行显示正常；`0x0E` 原始计数随姿态变化 | 未执行 |
| H8 | PE3 硬故障清除 | 制造硬故障（如 10 s 断链）后 ARM 报 `NAK 7`；按 PE3 后可 ARM | 未执行 |
| H9 | 断链两段（BLE） | 500 ms 停、10 s 断电锁存 | 未执行 |
| H10 | 堵转限时 | 满占空 2 s 归零并报 stall | 未执行 |
| H11 | 电压标定 | PC4 两点标定误差 <2% | 未执行 |
| H12 | 30 min 连续 | 无复位、无热关断 | 未执行 |
| H13 | 看门狗复位 | 人为制造任务卡死 → 复位 + `FAULT_WATCHDOG` | 未执行 |
| H14 | 空闲 ARM 与保持 | ARM 后空闲/发出 (0,0) 后 >200 ms 不 timeout；只有非零运动中断才报 0x8；松开方向会话保持；STOP 后正常退出 | 未执行 |
| H15 | 现有接线兼容 | PE2/PE3 保持现有接线，急停 NC1（若保留）按下时 K1/K2 硬件释放 | 未执行 |

## 6. 局限

- 编码器 4680 计数/圈只用器件参数换算，**未在实车核对**；轮径 65 mm 未实测，因此不输出 m/s。
- 速度闭环默认关闭，PID 与 `motor_max_rpm` 都是未标定的占位值。
- Flash 参数区的追加写与启动整理只在主机侧验证了记录编解码，**未做掉电中断测试**。
- 看门狗只在代码层面成立，实际复位行为未验证。
- 安卓端只做了构建与静态校验，未在真机上完成一次完整遥控。
- V1.5.3 的急停/再使能放宽、待机 ARM、PC 会话保持**都还没有上电验证**；按 §5 实测。
- 本次没有做"清空历史工程后从头克隆"的复现；本次从同一工作区重建。
