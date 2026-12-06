# 测试报告 V1.5.0

日期：2026-12-06　｜　版本：1.5.0　｜　环境：本机 Windows，Keil V5.06 update 5，GCC 8.1.0，Python 3.14

**规则**：本报告只记录**实际执行过**的结果。需要实物才能判定的项目列在 §5，未打勾。

## 1. 构建

| 项目 | 命令 | 结果 |
|---|---|---|
| Keil 全量重建 | `UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0` | **0 Error(s), 0 Warning(s)** |
| 镜像尺寸 | — | Code 63,116 / RO-data 11,180 / RW-data 200 / ZI-data 25,168 |
| ARM SIM | `python Tools\build.py arm --profile SIM` | 通过，无警告 |
| ARM BENCH | `python Tools\build.py arm --profile BENCH` | 通过，无警告 |
| ARM RUN | `python Tools\build.py arm --profile RUN` | 通过，无警告 |
| 安卓 APK | `powershell -File android\build.ps1` | 通过；`aapt2` 报告 versionCode 7 / versionName 1.5.0 / targetSdk 35 |
| 清理后复现 | 删除历史工程目录后重跑上述全部 | 通过（无失效引用） |

## 2. 主机单元测试（GCC，`python Tools\build.py host`）

15 组用例 + SIM 契约检查，全部通过：

| 组 | 覆盖内容 |
|---|---|
| protocol | 编码/CRC、逐字节重组、前导噪声、损坏 CRC 拒绝、连续两帧 + 半帧过期 |
| params | 默认值、越界拒绝、类别停机约束、舵机耦合限位、命名查找、CRC 检测 |
| param_store | 记录编解码往返、单比特翻转拒绝、CRC 合法但越界拒绝、无 Flash 时如实返回失败 |
| safety_arm | ARM 需要再使能、PC 不可 ARM、会话号递增、序列号严格递增、越界拒绝、软故障清除 |
| safety_link | 500 ms 降级（保动力）、10 s 断电锁存、恢复后需再使能、会话号前进 |
| safety_estop | 急停锁存、旋出不自动恢复、再使能后单次授权 |
| safety_servo | 300 ms 舵机超时不影响底盘、保持最后脉宽、越界拒绝 |
| chassis | 斜坡、转向分配、换向经过零点、无权限归零 |
| stall_guard | 满占空 500 ms 触发、释放后复位、低占空长时间不触发 |
| servo | 中位、速率限制、限位夹紧、非法标定拒绝 |
| pid | 比例输出、饱和与抗积分饱和、非法参数拒绝 |
| speed_loop | 关闭时直通、无测量退化开环、单位增益输出、零命令复位 |
| keys | 官方窗口判定、间隙不误触发、消抖与释放回弹 |
| snapshot | 48 字节 layout 2 各字段、flags/flags2、20 字节健康帧 |
| debug | 只读/状态变更分流、版本 12 字节与功能位图、PC 权限、`NAK 7` 语义、运动中拒存参数 |
| SIM 契约（独立可执行文件，`-DCHEN_PROFILE=1`） | `CHEN_REAL_OUTPUTS==0`；再使能后仍无法 ARM；MOTION/SERVO 被拒；`want_power` 恒 false |

## 3. PC 端协议测试（`python -m unittest test_protocol test_vectors`）

13 项通过：4 个字节级向量（STATUS/MOTION/SERVO/PARAM_SAVE）、CRC 参考值、
解码环回、损坏 CRC 拒绝、48 字节单位换算、36 字节兼容、故障名、版本应答、NAK 原因码、
共享 `vectors.txt` 逐字节比对。

## 3.1 安卓端协议向量（`javac` + `java`，桌面 JVM）

`android/test/com/chenbot/remote/ProtocolVectorTest.java` 直接编译 `Protocol.java`（无 Android 依赖），
读取同一份 `pc_host/vectors.txt`，逐条校验编码、逐字节解析、CRC 翻转拒绝与 48/36 字节常量。
结果：`android protocol vectors ok (5 vectors)`——三端一致性从"约定"变成"执行过的检查"。

## 4. 构建产物校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `chen_bot_v1.5.0.hex` | 209,588 B | `A224DEE4ED3E51333196759F4A414C30C6DCD3BF44BE1E8A80A83D912C9D48AD` |
| `chen_bot_v1.5.0.apk` | 29,075 B | `9AD06CCA0E8495E708DDCEE2CE12AB41C2E186D2E6572DDA94DBF7386B07A0A1` |

APK 的 dex 已确认包含新增界面字符串（"再使能"、"固件 V"、"K1 后"、"堵转"）与
`MSG_PARAM_SAVE` 常量；`aapt2 dump badging` 确认包名 `com.chenbot.remote`、版本 1.5.0、minSdk 23。

## 5. 实物验证（未执行，需负责人完成）

| # | 项目 | 判据 | 状态 |
|---|---|---|---|
| H1 | 烧录后版本 | LCD `V1.5.0`；VERSION 应答 1/5/0，配置 RUN，功能位图含 IWDG | 未执行 |
| H2 | USART1 链路 | PC 工具收到状态帧，无 CRC 错误 | V1.4.2 曾实测 19 帧 0 错；V1.5.0 未复测 |
| H3 | BLE 连接 | App 状态栏走到"已就绪"，RX 计数增长 | 未执行 |
| H4 | 急停 | 按下后电机/舵机失电，主控仍在，状态帧"急停=触发" | 未执行 |
| H5 | 再使能 | 未按时 `NAK 7`；按下后 ARM 成功 | 未执行 |
| H6 | 断链两段 | 500 ms 停、10 s 断电锁存 | 未执行 |
| H7 | 堵转限时 | 满占空 2 s 归零并报 stall | 未执行 |
| H8 | 电压标定 | 两点标定误差 <2% | 未执行 |
| H9 | 30 min 连续 | 无复位、无热关断 | 未执行 |
| H10 | 看门狗复位 | 人为制造任务卡死 → 复位 + `FAULT_WATCHDOG` | 未执行 |

## 6. 局限

- 编码器 4680 计数/圈只用器件参数换算，**未在实车核对**；轮径 65 mm 未实测，因此不输出 m/s。
- 速度闭环默认关闭，PID 与 `motor_max_rpm` 都是未标定的占位值。
- Flash 参数区的追加写与启动整理只在主机侧验证了记录编解码，**未做掉电中断测试**。
- 看门狗只在代码层面成立，实际复位行为未验证。
- 安卓端只做了构建与静态校验，未在真机上完成一次完整遥控。
