# 待确认问题（Q-01…Q-29）V1.5.3M1 / Android M1a

> **V1.5.4.3 增补（2026-12-15）**：
> - **Q-30（已定位强候选机制，未实板确认）**：V1.5.4.2 的 `HAL_ADC_PollForConversion` 后 EOS 检查与实际 HAL 清除语义冲突
>   （两次成功 poll 后 EOS 已被清；见 `V1.5.4.3_MOTOR_AUDIT.md` §4）。本轮 V1.5.4.3 保持成功 ADC 原样；F06 的真实机理仍需现场证据。
> - **Q-31**：F05 12 V→4 V 缓降的真实原因未闭合；不能只归因于 ADC/显示。
> - **Q-32**：V1.5.4.1 独立源码/产物未在本地 Git ref/reflog/文件名中发现，待追溯。
> - **Q-33**：PE2 成功版显示策略与 V3.2 整车急停要求之间的最终方案；本轮只做电机局部门控/锁存，未改全局状态机。
> - **Q-34**：V3.2 硬件争用（PB5 CAN2_RX、PB4 LCD MISO、PB6/PB7、PC13–15、编码器电平/掉电、TB6612 H1.3/H1.4）仍阻断电机带载。
> - **Q-35**：编码器每圈 4680 计数/RPM 符号/低速、闭环 PID 参数和局部 stall/encoder 阈值需标定。
> - **Q-36（2026-12-15 23:13 新现场，F13）**：桌面新路径 V1.5.4.3 候选遥控使能/舵机角度成功，但**电机仍无法运动**。需 STATUS/FAULTS 区分权限/PE2/供电/局部 latch 与 PWM/方向/STBY/VM/TB6612/接线；**优先核对本轮新增的 PE2 motor gate 与 V1.5.3 仅显示策略的差异（NC2 是否实际闭合）**；此前旧根目录 V1.5.4.2 工程的失败反馈已撤回，不作为 Q-36 证据。
> 现行状态见 [`CURRENT_STATE.md`](CURRENT_STATE.md)；以下为 V1.5.3 历史问题。

更新：2026-12-14　｜　固件：**1.5.3（未改）**　｜　PC 工具：**V1.5.3M1**　｜　Android：原 **1.5.3/10** 保留，M1a **1.5.3M1a/12**

> 规则：由负责人本人烧录，AI 不执行烧录；固件更新才同步 `version.h`/HEX，M1 只维护 PC/Android，不改固件版本。

## Q-01 版本号与 VERSION 命令

`Firmware/Config/version.h` 为唯一来源（1.5.3）。`MSG_VERSION(0x0B)` 应答 **12 字节**：

| 偏移 | 含义 |
|---|---|
| 0–2 | major / minor / patch = 1 / 5 / 3 |
| 3 | `CHEN_PROFILE`（1 SIM / 2 BENCH / 3 RUN） |
| 4 | 协议版本 `0x10` |
| 5–8 | 参数表修订号 u32（LE） |
| 9–11 | 功能位图 u24（见 PROTOCOL.md §5） |

## Q-02 USB-UART 桥

任意 3.3 V USB-TTL：桥 `RX` ← PA9(TX)，桥 `TX` → PA10(RX)，`GND` 共地，**VCC 不接**。

## Q-03 编码器引脚

左 PB4/PB5（TIM3），右 PB6/PB7（TIM4），V1.5.0 已写入 `board_config.h` 并启用。

## Q-04 编码器 5 V 容忍

PB4–PB7 为 FT 引脚（绝对最大 5.5 V），已实测可容忍；仍建议串 100–330 Ω。

## Q-05 ATK-BLE02 / MW579

服务 `9ECADC24-…-A3B50100406E`；TX 通知 …0300406E；RX 写 …0200406E；LINK 低=已连接；
115200 8N1；3.3 V IO。待确认：实物芯片版次、STA 极性、20 字节分包配置。

## Q-06 LCD

ST7789V2，240×280，SPI1；显示与五向键已实测可用。

## Q-07 PE2 与 PA4/PA6

PE2 = 急停 2NC 干接点（闭合=健康），软件中 `estop` 只来自 PE2；**V1.5.3 该输入仅显示，不产生故障/不拦截 ARM**。
PA4/PA6 只在 24Pin 摄像头座（DCMI_HSYNC / DCMI_PIXCLK），V3.2 C01 确认不能做 K1/K2 回读；
V1.5.1 已删除这两个 ADC 通道，STATUS 40/42 发送 0xFFFF。

## Q-08 谁开动力

V1.5.3 起由 **ARM 会话**决定；ARM 不再要求 PE3，也不再要求 PE2 闭合。硬故障仍需 PE3 清除。
`CHEN_FEATURE_ACTUATION=1` 只表示驱动存在，不表示允许输出。

## Q-09 遥控口径

按 V2.0/V3.0 确认：BLE 透传即算遥控，使用安卓 APK，不用 SBUS/2.4G。

## Q-10 触点粘连的独立切断

硬件负责。V1.5.1 已无 K1/K2 回读；软件只能锁存故障、立即拉低 K1/K2/STBY，
不能替代物理切断。

## Q-11 配对码与链路匹配

配对码 `000000`；链路匹配默认关；数据加密默认关；APK 在 GATT 5/15 时主动发起绑定。

## Q-12 为什么不把 VERSION 应答做成 1.4.2 兼容

版本号变了就应如实报告。若需要旧工具兼容，请用 V1.4.2 的镜像，而不是让固件谎报版本。

## Q-13 速度环为什么默认关闭

轮径、最高转速、PID 增益都没有实测数据。开环参数错了是"跑得慢"，闭环参数错了是"抖到失控"。
标定流程见 `DEBUG_GUIDE.md §4.3`。

## Q-14 参数保存为什么不用擦除写

128 KB 扇区擦除会阻塞 1–2 s，远超 500 ms 看门狗；改为一扇区 1024 条追加记录，
正常保存约 1 ms，扇区满时在启动阶段整理。

## Q-15 为什么 PC 串口现在可以遥控

蓝牙在实际台架上不如有线稳定，V1.5.1 把 USART1 的 PC 端提升为与 BLE 同级的 remote owner：
ARM/DISARM/MOTION/SERVO/STOP/PING 走同一套帧与安全规则，200 ms 运动超时、300 ms 舵机超时
以及按 owner 的链路监督。BLE 原有功能全部保留，两者互斥，同一时刻只有一个 owner。
V1.5.3 进一步取消 PE3/PE2 对 ARM 的门限；PC 上位机在 ARM 后每 100 ms 发送 MOTION(0,0) 保持会话。

## Q-16 升级到 V1.5.3 后还能看到故障码 0x20 吗

V1.5.3 不再由 PE2 产生 `FAULT_ESTOP`：急停只显示在 LCD/STATUS 中，不再锁存故障、不阻止 ARM。
如果仍看到 0x20 或状态 ESTOP，说明烧的是 V1.5.1 或更旧的镜像，请核对 VERSION 应答 1/5/3。

## Q-17 为什么 ARM 后不再因 200 ms 没发 MOTION 而掉待机

V1.5.3 起，200 ms 死手只在非零运动指令期间运行。只点 ARM 或只发 (0,0) 都不会启动计时；
发出非零 MOTION 后，如果 200 ms 内没有新的帧才触发 timeout。PC 上位机保持 100 ms 心跳，
其中 (0,0) 会清除死手。

## Q-18 为什么 V1.5.3 取消急停/再使能门限

这是按台架实验需求做的放宽：台架不装急停/再使能时，之前的安全门限让 ARM 完全无法使用。
V1.5.3 保留采样与显示，但不再让 PE2/PE3 决定 ARM；硬件急停 NC1（若保留接线）仍会切断 13 V 线圈。
链路 10 s、电压窗口、堵转限时、看门狗、ARM 会话等保护仍在。**该策略只适用于台架，上实车前必须重新评估。**

## Q-19 为什么给舵机指令后上位机会断开

旧 V1.5.2 PC 的 `decode_status()` 曾把 STATUS 中的舵机角度（有符号 16 位）按 `H` 无符号重新打包（V1.5.3 已修）。
舵机指令低于中位（如 1100 us）时角度为负，抛出 `struct.error`，状态轮询线程退出；
GUI 的错误路径随之自动发送 STOP 并关闭串口。固件本身已 ACK 并执行 SERVO，随后因为 STOP 断电，
所以看起来像“舵机没动、按键/动力断开”。现已直接使用有符号字段，新增负角度回归测试；
断线时顶部状态也会清零。若更新上位机后连接保持但舵机仍不动，再查 K2 后 UBEC 7.4 V、
PE9 信号与舵机本体。

## Q-20 为什么 1.5.2 在 ARM 后空闲还会报 0x00000008 timeout

V1.5.2 把 200 ms 死手从第一次 MOTION 开始。PC 上位机的 `MOTION(0,0)` keepalive 本身也算一次
MOTION，所以 ARM 后即使没有按方向，死手也已经启动。只要 GUI 或串口有 >200 ms 的停顿，
状态轮询还在、运动帧没到，固件就产生软故障 `timeout` 并回到 STANDBY，中控屏与上位机同显。
V1.5.3 改为只有非零运动指令才启用死手，`(0,0)` 清除；空闲不会超时，非零驱动中断仍保留 200 ms 保护。

## Q-21 为什么日志曾经显示 ACK MOTION: 尚未 ARM

这是 1.5.2 PC 上位机的日志前缀 bug：NAK 也被统一写成 ACK。实际 `code 5` 是 not-armed，不是 ACK。
V1.5.3 已改为 `NAK MOTION`。

## Q-22 PC 延迟/旧帧积压问题处理到什么程度

基线 V1.5.3 PC 在 20 Hz 主动 STATUS 流下每轮只处理一条状态后 sleep，并持续发 STATUS 查询；同读块后续 ACK/NAK 被丢弃。
本机 `pc_host/bench_latency.py`（虚拟 MCU + 真实 Tk GUI/DataWorker，**非现场**）40 样本对比：
目标角度释放→UI 显示 P95 11.5 s → 68.7 ms；UI 接收→显示 P95 102.9 → 35.8 ms；刷新 9.95 → 20.0 Hz；
ACK 14/40 → 40/40；活动 STATUS 解码 233/703 → 701/701；后台 STATUS 查询 350 → 0。
M1 的做法：连续读/同批全解析、主动流优先、最新快照 + 独立事件队列、序号源隔离、30 ms 数值刷新、100 ms 曲线。
**现场 M1 A/B（真实 USB 桥、机械响应、实际参数）尚未做**，不能把上述模拟值当成现场延迟；现场复测要求见 `TEST_REPORT.md` §7.4。

## Q-23 为什么滑块显示 1610 µs，而遥测是 1760 µs

滑块显示的是**本地尚未发送的目标脉宽**，只有松开鼠标时才发 SERVO（M1 标签：“目标脉宽 N µs（松开发送）”）。
遥测来自最近一帧 STATUS 的指令角度/软件输出脉宽，可能对应上一次已发送的目标或正在保持/斜坡中的值。
两者不是同一时刻的同一个量；M1 已拆成“目标脉宽”“舵机指令角度 (°)”“舵机输出脉宽 (µs，软件计算)”。
如果松手后等待多个遥测周期仍长期不一致，再结合完整事件日志检查是否出现 NAK（例如 code 5）或链路问题。

## Q-24 V1.5.3M1 需要重新烧固件或安装新 APK 吗

**固件不需要重烧**；**PC 工具无需重装**（运行 `pc_host\gui.py`，标题 `V1.5.3M1`）；**Android 需要安装新 M1a APK**
`android\chen_bot_v1.5.3m1a.apk`（1.5.3M1a / versionCode 12），因为本轮修复了 BLE 会话与顶部遮挡；原成功版
`chen_bot_v1.5.3.apk`（1.5.3 / code 10）保留，可回退安装。新 APK 与旧 APK 同 debug 签名，可覆盖安装。
**M1 code 11 已确认真机启动闪退并撤回**，请使用 M1a（code 12）；旧 M1 APK 不再分发。
固件 HEX 仍为 `chen_bot_v1.5.3.hex`；连接后固件行仍显示 `1.5.3 · RUN`（不伪造 M1 固件）。
人工复测前不要合并主线或打正式 `v1.5.3m1` 标签。

## Q-25 事件日志里以前的 NAK/code 5 会消失吗

M1 不会过滤或隐藏 NAK；历史记录仍保留。`code 5`（not-armed）至少说明有一次 MOTION/SERVO 在会话已结束时被拒，
会话可能因 STOP、断链或硬故障结束。本次截图只能证明当时显示状态，不能证明历史 NAK 已完全消失。
现场复测请保存完整事件日志；M1 重点验证的是主动流延迟/ACK 对应关系和显示单位，不是掩盖旧错误。

## Q-26 为什么蓝牙能读状态，却不能操控，PC 还反复显示蓝牙连接/断开

旧安卓 App 每 500 ms 才查询一次 STATUS，而且 ARM 后没有心跳；固件 V1.5.3 用最近有效应用帧判断 BLE owner 在线，
`link_timeout_ms` 默认且最小 500 ms。轮询稍晚就 `ble_link=false`，固件降级并 disarm，所以状态查询仍能偶尔成功，
会话却反复丢失；PC 的“蓝牙已连接/未连接”就是固件 `ble_link` 字段在边界抖动（不是 PC BLE 模块驱动问题）。
另外，现场截图中 PC 已成为 owner 并 ARM；同一时刻只允许一个 owner，PC 占用时 BLE 的 ARM/MOTION 会被 NAK（code 6）。
M1/M1a App 已改：状态轮询 200 ms；ARM 后每 100 ms 发 MOTION（方向/0,0）；PC/本地占用时按 ARM 提供“释放并接管”。
**真机蓝牙链路仍需负责人用新 APK 复测确认。**

## Q-27 安卓 ARM 报 NAK code 6 / 无法接管怎么办

看安卓遥测区的控制权：`控制权在 PC` 或 `本地` 时蓝牙不能直接操控，这是固件的单 owner 规则。M1/M1a 会在按 ARM 时弹窗
“释放并接管”：确认后先 DISARM，等状态回 STANDBY/owner NONE 再由蓝牙 ARM；也可以在 PC 或安卓按 DISARM 释放后重按 ARM。
若仍是 NAK 6，检查是否有其他端在同时保持/重新 ARM，并保存事件日志。ARM 失败 code 7 表示硬故障锁存，需排除后按 PE3 清除。

## Q-28 安卓顶部被“文件名称显示条”遮挡，M1a 怎么改

旧 Manifest 没有去 ActionBar，应用标签还是乱码 `chen_bot 閬ユ帶`；targetSdk 35 又强制边到边，`ScrollView` 没有处理
系统栏/刘海 inset，顶部内容被覆盖。M1 曾用 NoActionBar 主题 + API 30 类处理，但真机启动闪退；
M1a 改为：恢复平台默认主题 + `requestWindowFeature(FEATURE_NO_TITLE)` 去掉旧标题条（try/catch），标签 `chen_bot 遥控`；
仅 Android 15+ 用 API 23 已有的旧 `WindowInsets` getter 加顶部/底部安全区，旧版使用系统默认 fit；所有新调用有异常保护。
安装 `chen_bot_v1.5.3m1a.apk`（code 12）后复测；若仍遮挡，记录手机型号/Android 版本并截图给负责人复现。

## Q-29 为什么 M1（code 11）点开就退出？M1a 怎么处理

M1 code 11 首次修复引入了 API 29/30 类/方法（`android.graphics.Insets`、`WindowInsets.Type`、`WindowInsetsController`、
`setDecorFitsSystemWindows`、状态栏/导航栏颜色）并覆盖了 Manifest 主题；在真机上点开即退出。M1a（code 12）撤回并移除
这些引用与主题覆盖，恢复平台默认主题 + `requestWindowFeature` 去标题条，且所有新 UI 调用加 try/catch；APK 已确认为
`versionName=1.5.3M1a`、`versionCode=12`，dex 中上述 API 引用计数为 0。**M1a 是否在真机正常启动仍需负责人验证**；
若仍闪退，请提供手机型号/Android 版本、系统弹窗文字，以及可用时的 `adb logcat -d -s AndroidRuntime:E`。
