# 测试报告 V1.5.1

日期：2026-12-14　｜　版本：1.5.1　｜　环境：本机 Windows，Keil V5.06 update 5，GCC 8.1.0，
Python 3.14，JDK 17，Android build-tools 34.0.0 / android-35

**规则**：本报告只记录**实际执行过**的结果。需要实物才能判定的项目列在 §5，未打勾。

## 1. 构建

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error(s), 0 Warning(s)** |
| 镜像尺寸 | — | Code 63,360 / RO-data 10,896 / RW-data 164 / ZI-data 25,140 |
| ARM SIM | `python Tools\build.py arm --profile SIM` | 通过，无警告 |
| ARM BENCH | `python Tools\build.py arm --profile BENCH` | 通过，无警告 |
| ARM RUN | `python Tools\build.py arm --profile RUN` | 通过，无警告 |
| 安卓 APK | `powershell -File android\build.ps1` | 通过；`aapt2` 报告 `com.chenbot.remote` versionCode 8 / versionName 1.5.1 / targetSdk 35 |

## 2. 主机单元测试（GCC，`python Tools\build.py host`）

16 组用例 + SIM 契约检查，全部通过：

| 组 | 覆盖内容 |
|---|---|
| protocol | 编码/CRC、逐字节重组、前导噪声、损坏 CRC 拒绝、连续两帧 + 半帧过期 |
| params | 22 项默认值、越界拒绝、类别停机约束、舵机耦合限位、命名查找、无 K1/K2 参数 |
| param_store | 记录版本 2、版本 1 记录被拒、编解码往返、单比特翻转拒绝、CRC 合法但越界拒绝、无 Flash 时如实返回失败 |
| safety_arm | ARM 需要再使能、BLE/PC 两种 owner、会话号递增、序列号严格递增、越界拒绝、软故障清除 |
| safety_link | 500 ms 降级（保动力）、10 s 断电锁存、恢复后需再使能、会话号前进 |
| safety_pc_link | **PC 会话按 PC 链路监督**；BLE 死链不影响 PC 会话 |
| safety_estop | 急停锁存、旋出不自动恢复、再使能后单次授权 |
| safety_servo | 300 ms 舵机超时不影响底盘、保持最后脉宽、越界拒绝 |
| chassis | 斜坡、转向分配、换向经过零点、无权限归零 |
| stall_guard | 满占空 500 ms 触发、释放后复位、低占空长时间不触发 |
| servo | 中位、速率限制、限位夹紧、非法标定拒绝 |
| pid | 比例输出、饱和与抗积分饱和、非法参数拒绝 |
| speed_loop | 关闭时直通、无测量退化开环、单位增益输出、零命令复位 |
| keys | 官方窗口判定、间隙不误触发、消抖与释放回弹 |
| snapshot | 48 字节 layout 2、40/42 发送 `0xFFFF`、flags/flags2、20 字节健康帧 |
| debug | 只读/状态变更分流、版本 12 字节与功能位图（RELAY 位为 0）、PC 作为 owner 的 ARM/MOTION、任意来源 STOP、`NAK 7`、运动中拒存参数 |
| SIM 契约（独立可执行文件，`-DCHEN_PROFILE=1`） | `CHEN_REAL_OUTPUTS==0`；再使能后仍无法 ARM；MOTION/SERVO 被拒；`want_power` 恒 false |

## 3. PC 与安卓

| 项目 | 命令 | 结果 |
|---|---|---|
| PC 协议用例 | `python -m unittest test_protocol test_vectors` | **14 项通过**（含 0xFFFF 未装配哨兵） |
| 安卓协议向量 | `javac` + `java com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt` | `android protocol vectors ok (5 vectors)` |

## 4. 构建产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1.5.1.hex` | 209,384 B | `CEAEDB0A4EF8223A1BF2ACEC0863F08E2EA79F31C5C5C8C3D5AD1D442AAB7CC3` |
| `chen_bot_v1.5.1.apk` | 29,075 B | `84791CD8FAEDD1133BD6EC257F16B58FC62C8A18AFF6FB43B49B6EDC4511FCCC` |
| `wiring_v1.5.1.png` | 443,580 B | `FFABF9105BA33E63959ED58BFE5FE4E9F2BBCB9F47CF0AEDE480E4F083BCF0FE` |
| `power_distribution_v1.5.1.png` | 303,872 B | `A2D3F11583077EA0DD7FDB64215C9844F6F4422BFD0DB4D12CA773596255A79B` |

`aapt2 dump badging` 确认包名 `com.chenbot.remote`、versionCode 8、versionName 1.5.1、minSdk 23。

## 5. 实物验证（未执行，需负责人完成）

| # | 项目 | 判据 | 状态 |
|---|---|---|---|
| H1 | 烧录后版本 | LCD `V1.5.1`；VERSION 应答 1/5/1，配置 RUN；功能位 relay-fb 为 0 | 未执行 |
| H2 | 急停 | 按下后电机/舵机失电，主控仍在；LCD 故障码 `0x20`；旋出后按 PE3 清掉 | 未执行 |
| H3 | PC 有线遥控 | 连接 COM；PE3 后 ARM 成功；方向键/舵机/STOP 生效；ACK/NAK 正确 | 未执行 |
| H4 | PC 断链 | 拔 USB-UART：500 ms 停运动，10 s 断电锁存 | 未执行 |
| H5 | BLE 回归 | 安卓 1.5.1 扫描/连接/ARM/方向/舵机/STOP 全部可用 | 未执行 |
| H6 | 无继电器回读 | LCD K1/K2 显示 N/A、继电器反馈 N/A；STATUS 40/42 = 0xFFFF | 未执行 |
| H7 | IMU | LCD IMU 行显示正常；`0x0E` 原始计数随姿态变化 | 未执行 |
| H8 | 再使能 | 未按时 `NAK 7`；按下后 ARM 成功 | 未执行 |
| H9 | 断链两段（BLE） | 500 ms 停、10 s 断电锁存 | 未执行 |
| H10 | 堵转限时 | 满占空 2 s 归零并报 stall | 未执行 |
| H11 | 电压标定 | PC4 两点标定误差 <2% | 未执行 |
| H12 | 30 min 连续 | 无复位、无热关断 | 未执行 |
| H13 | 看门狗复位 | 人为制造任务卡死 → 复位 + `FAULT_WATCHDOG` | 未执行 |
| H14 | 急停/再使能实物接线 | NC2→PE2-GND、NO→PE3-GND 逐针复核 | 未执行 |

## 6. 局限

- 编码器 4680 计数/圈只用器件参数换算，**未在实车核对**；轮径 65 mm 未实测，因此不输出 m/s。
- 速度闭环默认关闭，PID 与 `motor_max_rpm` 都是未标定的占位值。
- Flash 参数区的追加写与启动整理只在主机侧验证了记录编解码，**未做掉电中断测试**。
- 看门狗只在代码层面成立，实际复位行为未验证。
- 安卓端只做了构建与静态校验，未在真机上完成一次完整遥控。
- **PC 有线遥控与 IMU 初始化修正都还没有上电验证**：它们是本版本的改动，需要按 §5 实测。
- 本次没有做"清空历史工程后从头克隆"的复现（V1.5.0 做过）；本次从同一工作区重建。
