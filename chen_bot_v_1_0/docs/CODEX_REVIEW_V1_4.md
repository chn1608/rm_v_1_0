# CODEX 独立工程审查｜V1.4.0

审查日期为 2026-11-30（中国标准时间）。**最终结论为 FAIL。** 交付固件和 APK 可以复建，通用帧格式在三端一致。急停与人工再使能门禁、故障时的实际输出许可、SIM 的编译隔离以及 BLE 停止和重连仍存在 P0/P1 问题。当前交付 Keil 配置为 BENCH 且动力门禁为 0。下文把默认镜像上可见的问题与启用动力后才可触发的问题分别标明。V1.4.0 是软件审查阶段，V1.5X 才进行整机联调及实测。

## 1. 基准、工作区和版本

| 项目 | 本次核对 |
|---|---|
| 仓库与范围 | 正式固件为 `chen_bot_v_1_0/`，Android 源码为 `android/`，正式 PC 客户端位于 `soft1/development/PC_Debug/`。旧 SIM 只用于核对兼容入口。 |
| Git | 本地分支 `development/v1.2`，HEAD 和指定基准均为 `2472f2e97555cde2553cc58ed458a9aefdae521b`。本地 `origin/main`、`origin/development/v1.2` 跟踪引用也指向该 SHA，GitHub 上已核查该提交。HEAD 对指定基准无提交差异。 |
| 工作区 | 开始时仅 `chen_bot_v_1_0/MDK-ARM/chen_bot_v_1_0.uvprojx` 存在未暂存改动，暂存区为空。XML 语义比较只发现 `ListingPath` 多向上两层，其余为格式。原工程位置的清单路径会落到用户目录下的 `build`，而目标产物路径仍在仓库。两份 XML 均隔离构建。 |
| 固件 | 发布字符串 `1.4.0`。LCD 显示固定 `V1.40`。主机执行正式 C 服务得到 VERSION 应答前三字节 `00 04 00`，所以线上版本实际为 **0.4.0**。帧协议版本独立为 `0x10`。未读取实物 MCU。 |
| Android | 检查已提交 APK 和隔离重编 APK，均为 `com.chenbot.remote`，versionName 1.4.0、versionCode 4、compileSdk/targetSdk 35、minSdk 23。APK 安装与 Android 15 运行未测试。 |
| 环境 | Windows 11 10.0.26200，Keil µVision/MDK 5.24、Arm Compiler 5.06 update 5 build 528、MinGW GCC 8.1.0、Python 3.14.6、PySerial 3.5、Temurin JDK 17.0.21.1、Android Platform 35、Build Tools 34.0.0。外部 HAL/CMSIS/FreeRTOS 来自本地 MC02 参考目录。 |

[GitHub V1.4.0 基准提交](https://github.com/chn1608/rm_v_1_0/commit/2472f2e97555cde2553cc58ed458a9aefdae521b)

原工程只读。构建、回归脚本及日志位于 Codex 工作区隔离目录 `work/review-v14-20261130/` 和 Android 隔离目录 `work/v14-android-a5c8584b/`。未安装 APK、烧录、打开实际 COM、启动真实动力或推送。以下代码路径以仓库根目录为基准。已确认缺陷可由代码、构建或模拟证明。潜在风险指触发还依赖调度、连接状态或配置。电平、物理接线和真实链路列入 V1.5X。

## 2. 各模块审查结果

| 模块 | 已核查结果 | 边界 |
|---|---|---|
| STM32 分层与实时性 | HAL/FreeRTOS 可构建。APP、Control、Service、Device、BSP 职责有基本边界，APP 仍直接编排 BSP 采样和输出，安全对象也被通信任务直接改写。静态任务为控制 5 ms/prio 5/512 words、通信 5 ms/4/512、HMI 20 ms/1/1024、遥测默认 50 ms/2/384、诊断 1000 ms/1/384。TIM6 承担 HAL 1 ms 时基，SysTick 承担 RTOS。按 24 MHz HSE 和配置分频，TIM5 PWM 20 kHz、TIM1 PWM 50 Hz。 | 未发现需要相互持锁的路径，不能用此排除高优先级 ADC 阻塞、低优先级任务饥饿或共享状态抢占。栈余量、实际抖动与执行时限待测。见 `chen_bot_v_1_0/Firmware/Config/profile.h:22–56`、`chen_bot_v_1_0/Firmware/BSP/timebase.c:12–45`、`chen_bot_v_1_0/Firmware/BSP/board.c:80–105、137–190`。 |
| DMA 与 D-Cache | 当前 UART 为字节中断，ADC 和 LCD SPI 走轮询。Keil 编入 HAL DMA 驱动，生产路径未见 DMA 启动、缓冲区所有权交接或 D-Cache 维护，RW/ZI 布置在 DTCM。 | 当前没有活跃 DMA 传输需验一致性。将来启用时须按具体 DMA 主设备核对其访问域、DMA 缓冲区段、缓存行对齐与维护时机。见 `chen_bot_v_1_0/Firmware/BSP/uart_link.c:1–10、35–53`、`chen_bot_v_1_0/Firmware/BSP/layout.sct:1–10`。 |
| BLE 与 PC | PE8/PE7 UART7 AF7 115200 8N1，PD14 低表示连接，PD15 配为输入但没有进入判定。PC 为 USART1 PA9/PA10、115200 8N1、PySerial。正式固件源列表、Keil 目标、ARM 路径和 PC 运行路径均未发现 FDCAN 运行入口。CAN 仍见于历史文档和 USB2CAN 设备名称。 | GATT 连接、订阅成功、应用层获得有效应答、实物端到端是四级证据。当前验证覆盖源码和软件模拟，GATT 实际回调与跨空口分包未执行。见 `chen_bot_v_1_0/Firmware/BSP/uart_link.c:150–225`。 |
| Android | 固定厂商服务和特征 UUID，CCCD 回调及写队列已存在。Manifest 区分 Android 12+ 蓝牙权限与旧版定位权限，UI 消息切回主线程。 | 入队、GATT 写完成和 MCU 接受是独立状态。代次、暂停、过期队列、错误回调及 Android 15 布局仍有问题。 |
| 协议 | 通用头 `A5 5A`、版本 `0x10`、载荷 ≤64 B、序列和 CRC 字段小端、CRC-16/CCITT-FALSE。共同向量涵盖空载荷、序列端值、最大载荷等编解码；实际 C 的 36 B STATUS、9 B VERSION、5 B ACK/NAK 经 Java/Python 解析。舵机角度原始单位为 0.01°。 | 按消息规定校验长度、回复来源、会话、定时和序列仍不完整。旧 35 B 状态也占用 `0x10/0x82`。 |
| 安全 | 较早审查发现的 GPIO 掩码误选 PE0/PE1、致命路径等待时基以及继电器正常过渡即报错，在当前代码中已修正。底盘与舵机时间戳已分开，PING/STATUS 不改命令时效。 | 失效输入和输出许可仍未完全打通。见 `chen_bot_v_1_0/Firmware/BSP/board.c:59–69、235–286`。 |

厂商手册核对使用本地原厂《ATK-MW579 模块用户手册 V1.3》PDF 第 4–7、11、22–23 页和《ATK-BLE02 蓝牙串口模块用户手册 V1》PDF 第 6–8、11、14 页。MW579 手册的服务、模块通知、模块接收 UUID 末段分别为 `0100406E`、`0300406E`、`0200406E`，与 `android/src/com/chenbot/remote/BleLink.java:41–47、292–314` 的方向匹配。115200 8N1、LINK 低有效及默认 20 字节分包有资料依据。默认 20 B 分包与 73 B 应用协议最大帧需要分别验证。当前应用的常用控制请求短于 20 B，发送路径直接写整帧，长载荷和实际协商 MTU 的兼容性仍待验证。MW579S 裸模块与 MW579D 带稳压底板供电范围不同，两个版本不得混用规格。PCB 版号、模块实际工作模式、LINK/STA 线束、模块端到端分包留待 V1.5X。Android 15 的布局和 GATT 回调行为按官方资料检查。 [正点原子 BLE02 资料入口](https://www.openedv.com/docs/industry/iot/ble02.html) · [Android GATT API](https://developer.android.com/reference/android/bluetooth/BluetoothGatt) · [Android 15 目标平台行为](https://developer.android.com/about/versions/15/behavior-changes-15) · [ST RM0468 内存与 DMA](https://www.st.com/resource/en/reference_manual/rm0468-stm32h723733-stm32h725735-and-stm32h730-value-line-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)

## 3. 问题清单

P0 为可能造成失控或硬件损坏的严重缺陷。P1 为主要功能、通信或稳定性缺陷。P2 为普通缺陷和维护问题。P3 为可选改进。表中“已确认”表示已有可判定的源码或软件运行证据，标有条件时以所列配置为触发前提。

| 编号与等级 | 触发条件、发现与实际证据 | 影响范围 | 修改建议与验证方法 |
|---|---|---|---|
| **P0-01** 已确认，动力开放前阻断 | 进入动力授权，而互锁未装、供电反馈缺失、未标定或过期时。APP 默认 `interlocks_valid=true` 和 `power_ok=true`，电压取上一份快照。调试服务再次构造恒真的供电和互锁，将来源或配置当作人工确认。PE3 读取函数无正式调用，故障清除也无正式入口。证据 `chen_bot_v_1_0/Firmware/APP/app.c:158–176、181–216、441–453`、`chen_bot_v_1_0/Firmware/Debug/debug_service.c:127–182`、`chen_bot_v_1_0/Firmware/BSP/board.c:266–286`。 | 缺失或不可信的安全条件可能被视为可用。当前默认动力门禁关闭。 | 由安全状态唯一所有者统一判定急停健康、可用电压/互锁和新鲜人工边沿。缺失、断线、过期失效时禁能。模拟 PE2 打开、PE3 按住/重复、ADC 无值或旧值、故障清除和重新授权。V1.5X 再验证独立硬件断能。 |
| **P0-02** 已确认，动力开放前阻断 | 先在开放动力的模型中保持非零命令，再使底盘超时、急停、失去 BLE 或进入故障。APP 用目标零和 `permit=true` 继续普通斜坡，BSP 在输出非零时仍使能 STBY。ARM 后电机/舵机调用也先于继电器阶段就绪判定。`board_power_ready()` 只读命令阶段，触点反馈尚不可用。证据 `chen_bot_v_1_0/Firmware/APP/app.c:215–265`、`chen_bot_v_1_0/Firmware/Control/chassis.c:97–114`、`chen_bot_v_1_0/Firmware/BSP/board.c:194–263、289–296`。 | 软件故障下可保留残余 PWM，普通斜坡理论上约 125 ms。报告中的就绪位不足以证明物理断能。 | 分离正常减速与安全关断，在执行器边界使用当前授权及可确认的电源状态。以假设备记录输出调用顺序和首个失效 tick，覆盖每个继电器阶段取消、回落、异常和重新接入。 |
| **P0-03** 已确认，冲突配置下触发 | `features.h` 先于 `profile.h` 时比较未定义的 `CHEN_SIM`。对实际 `safety.c` 做 3×2 预处理，SIM 加冲突的动力宏后仍保留 ARM 分支。APP 与 BSP 也存在不自足的 include 路径。证据 `chen_bot_v_1_0/Firmware/Config/features.h:51–57`、`chen_bot_v_1_0/Firmware/Config/profile.h:11–19`、`chen_bot_v_1_0/Firmware/Control/safety.c:1–4、75–96`、`chen_bot_v_1_0/Firmware/main.c:59–77`。 | SIM 隔离的编译保证失效。交付 BENCH 门禁为 0。SIM 运行时选择 Mock，预处理结果不能证明物理设备会得电。 | 使 Profile 宏之间的依赖自足，冲突编译时拒绝。在 CI 验证 3×2 矩阵与不同 include 顺序，检查 SIM 产物不保留真实动力调用路径。 |
| **P1-01** 已确认 | 保持底盘租约，发一次大幅舵机指令后到 300 ms。状态机清 `servo_valid`，APP 从未读取它，仍步进旧目标。反之只发舵机时，全局 ARM 在底盘 200 ms 后可能先丢失。`disarm` 也未清 `servo_valid`。证据 `chen_bot_v_1_0/Firmware/Control/safety.c:6–13、46–61、135–146`、`chen_bot_v_1_0/Firmware/APP/app.c:229–240`。 | 300 ms 到期不会按文档冻结当时输出。以 8 μs/5 ms 步进估算，1500→2500 μs 可持续约 625 ms。 | 定义超时后的保持/回中/禁止策略和独立舵机使用方式，在应用输出边界消费有效位。用假输出记录 299/300 ms、跨计数回绕、STOP 和同时命令时的实际脉宽序列。 |
| **P1-02** 已确认与竞态风险 | BLE LINK 快速高低跳变、串口有残帧或重连时。APP 每周期仍收 BLE，未按 LINK 边沿清 RX、parser 或旧时间戳，判联可继承约 1 s 内的活动。控制协议线上无 session，服务把本机当前 session 传回校验，SERVO 无序列检查，命令时间使用上一份快照。证据 `chen_bot_v_1_0/Firmware/APP/app.c:91–176、291–299`、`chen_bot_v_1_0/Firmware/Debug/debug_service.c:127–163`、`chen_bot_v_1_0/Firmware/Control/safety.c:110–146`。 | 快速重连可能恢复链路健康但未证明新会话。当控制权重新建立，旧线级指令缺乏明确拒绝依据。 | 物理断边令接收代次和旧命令失效，恢复后仅接受新会话、新鲜合法指令。验证短于轮询的断续、半帧断开、重复/乱序、回绕及重新 ARM 后旧会话命令。 |
| **P1-03** 已确认 | PC 或其他非所有者发 STOP/DISARM，或请求载荷不合规。服务可能回 NAK，APP 随后仍调用 `safety_stop`。STOP/DISARM 的长度未由统一授权判定。PC 工具当前只发送 VERSION 和 STATUS。证据 `chen_bot_v_1_0/Firmware/APP/app.c:117–136`、`chen_bot_v_1_0/Firmware/Debug/debug_service.c:185–219`、`soft1/development/PC_Debug/gui.py:82–88`。 | PC 没有获得 ARM/MOTION/SERVO 权限，但能通过该分支改变控制权，且应答与实际状态不一致。 | 明确访客停止策略和所有者撤销策略，校验载荷并只执行一处决策。验证 PC/BLE/本地与非所有者、无效帧和停止 ACK 的完整矩阵。 |
| **P1-04** 已确认，调度触发 | 通信任务在共享 Safety/快照的处理中被高优先级控制任务抢占。诊断和 TX 计数还绕过统一快照发布。控制任务在安全判定前进行 ADC 轮询和 HAL 停止，诊断只记毫秒量化的耗时，20 ms 健康阈值大于 5 ms 周期。IWDG 未启用。证据 `chen_bot_v_1_0/Firmware/APP/app.c:74–107、117–153、181–216、278–299、329–332、401–412、441–445`、`chen_bot_v_1_0/Firmware/BSP/board.c:379–400`。 | 控制状态与 ACK 可能不同步，无证据保证错误叠加时的硬实时停止和恢复。 | 稳定为控制任务独占安全状态、有限队列与原子发布，把有阻塞上界的工作隔离。验证并发时序、连续 ADC 超时、串口高负载和 HMI 同时工作。获批台架测量栈高水位、抖动、IWDG 复位及复位后禁能。 |
| **P1-05** 已确认，假 HAL 已复现 | UART 完成回调 rearm 失败只置 lost，错误回调再失败会清 ready。应用在初始化复制 ready，生产路径无后台重新启用。软件模拟中 100 次轮询没有再武装。证据 `chen_bot_v_1_0/Firmware/BSP/uart_link.c:61–100、150–157`、`chen_bot_v_1_0/Firmware/APP/app.c:139–153、441–444`。 | UART7 与 USART1 可持续无数据或一直离线。普通出错且 rearm 成功时能够恢复。 | 提供可观测的收帧状态、限次重新初始化和 parser 重置策略。覆盖 FE/NE/ORE 回调顺序、rearm 失败、环满和第一个后续合法帧。V1.5X 核实际 HAL 与线路。 |
| **P1-06** 已确认，假 HAL 与 PC 替身支持 | USART1 遥测和应答共用单槽 TX，忙返回不可用，通信任务也能抢占遥测的检查和复制。GUI 同时发 VERSION、STATUS，第一条回复可能被广播挤掉，第二条也可因首条仍在发送被丢。证据 `chen_bot_v_1_0/Firmware/BSP/uart_link.c:103–109`、`chen_bot_v_1_0/Firmware/APP/app.c:100–107、129–131、380–397`、`soft1/development/PC_Debug/gui.py:82–107`。 | PC 查询超时或读不到版本。BLE 连续回复也会遇到单槽限制。 | 单路收发各有明确所有者，整帧入有界队列，优先响应和安全消息，统计 busy 与失败。模拟连续请求、50 ms 遥测、队列满及恢复，检查每条请求的序列号和完整帧。 |
| **P1-07** 已确认 | GATT 设备 A 的回调晚于换连 B，`generation` 只递增不校验，旧断开或发现回调可清/写新连接全局特征，旧写回调可推进队列。就绪判断仅检查写特征，订阅或写失败缺少完整超时及状态处理。证据 `android/src/com/chenbot/remote/BleLink.java:63–71、129–195、233–314`。 | 可误判连接就绪、显示旧数据或丢失新连接的写队列。 | 发送、回调及关闭在同一执行上下文中按 GATT 对象与代次隔离。区分连接、订阅、应用应答。假 GATT 延迟 A 的四类回调，验证 B 状态、队列与订阅失败可恢复。 |
| **P1-08** 已确认，尚未做实物停止时限 | 快速操作、队列满、返回主页或掉线。方向键独立重复；STOP、换设备和被动断开不统一清零。非零命令、读状态和停止共用 16 项 FIFO，旧运动可先发，停止也可被后来队列挤出。暂停后 polling 标志可阻止恢复，关闭时只尝试入队。证据 `android/src/com/chenbot/remote/MainActivity.java:51–88、195–227、268–289`、`android/src/com/chenbot/remote/BleLink.java:148–195`。 | 松手/退出的停止命令可能未送达或迟到，离线重复还可能跨到新会话。独立 MCU 超时仍是必要保护。 | 使用单一有效按压状态，所有退出路径作废旧动作。按截止时限丢弃非零项，停止最高优先，明确观察提交、写回调和 MCU 应答。测试满队列、多点、Home/锁屏、断开/重连和关闭时序。 |
| **P1-09** 已确认，JVM 已复现 | Android 收到截断长帧，空等 150 ms 后收到合法帧，0 帧被输出。解析器无单调时间和 reset。STATUS 只检查最小长度，ACK/NAK 在零长度时仍访问首字节。证据 `android/src/com/chenbot/remote/Protocol.java:124–162`、`android/src/com/chenbot/remote/MainActivity.java:294–330`。 | 延时恢复与三端契约不同，状态可陈旧或被异常回复中断。 | 每连接独立 parser，100 ms 超时、精确长度/布局校验及序列关联。用长残帧、空回复、连续帧及会话重置测试。 |
| **P1-10** 已确认，软件替身已复现 | PC GUI 可把任意 STATUS 当本次响应并用固定 0 时间喂解析器，CLI 首请求 seq=0 可被广播满足。同一次读取中，首个 STATUS 后的 break 还可截断后续 VERSION_REPLY。断线后旧状态/版本还留在界面，过往会话的队列工件可覆盖新状态。日志和事件缓存缺上限。证据 `soft1/development/PC_Debug/gui.py:82–110、145–148、277–365、385–390`、`soft1/development/PC_Debug/monitor.py:24–42`。 | 假在线、假版本新鲜度，以及长跑时内存增长。 | 明确订阅数据和请求应答，使用单调时间、会话代次、新鲜度与有界去重日志。模拟 seq500 广播、抓包截断、长跑、掉线和换端口。 |
| **P1-11** 已确认，软件运行复现 | 根目录/旧 SIM 示例经现行 PC 协议读取同号 35 B 旧 STATUS，被 36 B 解码拒绝。实跑 `monitor.py --sim --samples 1` 得到 `invalid status response`，清理等待子进程，需终止本次启动的 SIM 子进程后才退出。证据 `soft1/development/Firmware/Debug/service.c:20–32`、`soft1/development/PC_Debug/protocol.py:80–89`、`soft1/development/PC_Debug/monitor.py:81–124`。 | 软件联调入口不可复现，脚本可挂起。 | 明确版本或兼容解码，错误路径关闭输入、限时有界回收子进程。复测旧 SIM、现行布局以及异常退出均能结束。 |
| **P1-12** 已确认，C 实际输出已复现 | 客户端查询 VERSION。主版本宏为 0，版本字符串和交付文档写 1.4.0，LCD 又硬编码 V1.40。C 回复 `0x8B` 解得 0.4.0。证据 `chen_bot_v_1_0/Firmware/Config/version.h:12–22`、`chen_bot_v_1_0/Firmware/Debug/debug_service.c:32–41、67–80`、`chen_bot_v_1_0/Firmware/APP/app.c:329–331`、`android/src/com/chenbot/remote/MainActivity.java:268–330`。 | PC/Android 诊断时的版本识别、日志归档和兼容判断不可靠。Android 协议常量有 VERSION ID，但生产界面未查询或显示固件版本。 | 由一个版本源同步数值、字符串、LCD 和构建；三端测试实际应答、APK 元数据及当前交付 SHA。 |
| **P1-13** 已确认配置路径，电平待测 | 默认 BENCH 或 SIM 启动，`main()` 无条件调用 PWM 初始化，PE9 的 TIM1 以 1500 μs 启动。PC13–PC15 只写输出锁存值，继电器引脚的初始化先切输出模式后写低。PWM/ADC 初始化返回值未纳入完整自检。证据 `chen_bot_v_1_0/Firmware/main.c:49–81`、`chen_bot_v_1_0/Firmware/BSP/board.c:28–56、137–190`、`chen_bot_v_1_0/Firmware/APP/app.c:441–453`。 | 软件已有物理引脚输出路径，是否产生动作取决于接线和供电。自检不能证明必要外设初始化成功。 | 定义各配置的允许引脚状态和初始化失败处理。先测隔离夹具、启动/复位/异常波形，记录 PE9、STBY、PC13–PC15 与 K1/K2，没有批准时不接负载。 |
| **P2-01** 已确认数据契约缺口 | 将 PA4/PA6 读数用于支路反馈。ADC 固定序列未采 PA4，PA6 仍沿用旧急停名，Device 电压通道与硬件支路口径未闭合。快照与显示未充分区分命令、未标定与已测。证据 `chen_bot_v_1_0/Firmware/BSP/board.c:329–366、418–429`、`chen_bot_v_1_0/Firmware/Device/Real/real_devices.c:60–79`、`chen_bot_v_1_0/Firmware/APP/app.c:309–332`。 | 查错和验收可将软件请求或未标定值视为实物反馈。 | 固化通道、单位、来源和时效。用假 ADC 验证失效标示，V1.5X 对 PC4/PA4/PA6 做两点正式标定并核各支路有效性。 |
| **P2-02** 已确认 | 使用 Android 遥控 UI 进行量程调整、回中或离线演示，界面固定方向量、使用脉宽条且缺独立模拟后端。target 35 屏幕边缘未应用系统栏 insets。证据 `android/src/com/chenbot/remote/MainActivity.java:35–37、69–70、91–95、136–166`、`V_1.2.md:856–888`。 | Android 15 安装元数据正确，场景兼容和 UI 可用性仍待证。 | 标明命令脉宽与实际反馈，补明确回中、幅值和独立假传输。用模拟器覆盖手势条、放大字体、权限拒绝/恢复及无设备演示。 |
| **P2-03** 已确认 | PC 软件运行日志和 CSV。GUI 只绘一条电压曲线，演示电压标为 measured，CSV 由 CLI 导出且缺少接收时间。证据 `soft1/development/PC_Debug/gui.py:114–126、352–383`、`soft1/development/PC_Debug/monitor.py:55–64、112–120`。 | 演示与实际数据易混，跨端事件难以对齐。 | 将 simulated、估算、缺失和实测显示为不同来源，导出捕获时间、版本及端口会话信息。测试缺测、重连与 CSV 重放。 |
| **P2-04** 已确认 | 从本地工作区 Keil 或文档提供的命令构建。预存 `ListingPath` 改动越出工程目录。现行状态入口记录部分历史证据但未分清当前镜像物理测试。证据 `chen_bot_v_1_0/MDK-ARM/chen_bot_v_1_0.uvprojx:51–58`、`chen_bot_v_1_0/docs/CURRENT_STATE.md:57–80`、`chen_bot_v_1_0/docs/TEST_REPORT.md:70–81`。 | 构建清单留在意外位置，容易采错工件或将历史结果用于新版本。 | 发布命令固定清单输出，文档按版本与产物哈希给出证据，冷启动从干净副本检查可复现。保留这次发现的用户原改动，由负责人处理。 |
| **P2-05** 已确认 | 按旧文档选线束或安装依赖时，README、资源表、Android 指南及历史状态仍呈现 CAN 或不同的供电与引脚。证据及触发入口见第 6 节。 | 上位机准备和候选接线可能选错，版本归属不清。 | 从 CURRENT_STATE 链接单一现行硬件图，历史表加显著的适用范围。通过同一版本的接线、构建及依赖清单逐链接验收。 |
| **P3-01** 可选改进 | 需要定位间歇丢字节时，APP 读失败递增的字段名是 `crc_errors`，而环满、UART 错误与解析失败是不同事件。证据 `chen_bot_v_1_0/Firmware/APP/app.c:139–150`、`chen_bot_v_1_0/Firmware/Service/snapshot.c:44–52`。 | 故障分类和现场排查成本偏高。 | 将帧 CRC、线路错误、环满和 TX busy 计数分别导出。用同一故障注入观测恰当计数仅增加一次。 |

## 4. 编译与软件测试证据

下面均为本轮实际执行。各配置的固件只编译，未运行在 MCU 上。主机安全模型使用仓库既有主测口径在纯 C 进程中运行，无板级访问。模拟结果保留其失败项。

| 验证项 | 隔离命令或方法 | 实际结果 |
|---|---|---|
| Keil 提交版与工作区版 | 对两份 XML 分别执行 `UV4.exe -r <项目.uvprojx> -t CHEN_BOT -o <keil.log>` | 两次退出码 0，均 0 错误、0 警告。**Code 50652 / RO 10484 / RW 100 / ZI 22572** 字节。两次生成 HEX 的 SHA-256 与交付件一致。 |
| STM32 三配置 | `python -B chen_bot_v_1_0/Tools/build.py arm --profile all --arm-bin D:/keil5/ARM/ARMCC/bin` | SIM、BENCH、RUN 共 3/3 链接成功，命令退出 0，输出未出现错误或警告。资源统计见下表。 |
| C 现有单测 | `python -B chen_bot_v_1_0/Tools/build.py host` | 9/9 组通过，使用 `-Wall -Wextra -Werror -pedantic`。覆盖协议、参数、安全、底盘、舵机、PID、按键、快照、调试服务。既有目标强制主机 BENCH 模型，未覆盖生产 APP/RTOS/BSP。 |
| PC 现有测试 | 在 `soft1/development/PC_Debug` 运行 `python -B -m unittest discover -v` | 8/8，通过协议与共享向量测试。内存替身另复现 GUI 接受 seq500 状态、CLI 首次请求接受 seq0 广播。旧 SIM 负向测试报告 35/36 字节不匹配并卡在进程清理。未打开 COM。 |
| Android APK | 隔离副本执行 `powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Sdk C:\Android\sdk -Out audit-v1.4.0.apk`，另用 aapt2 与 apksigner 验证产物。 | 退出 0，BleLink 有弃用 API 提示。APK 20883 字节，已提交与重编的 Manifest、resources.arsc、classes.dex 逐项一致。提交包 v1/v2/v3 签名校验通过，为调试签名。隔离重编用独立调试密钥，整包哈希不同。 |
| 三端协议 | 仓库 `soft1/development/Protocol/vectors.txt`，隔离的 `vectors14.c`、`Vectors14.java`、`vectors14.py` 调用实际生产编解码。 | C、Java、Python 各 5/5 编码与解码通过。Java、Python 各 4/4 解析实际 C 输出的 STATUS、VERSION、ACK、NAK，确认现行 VERSION 为 0.4.0。 |
| Android 独立协议回归 | 独立 JVM harness 另用 5 条仓库与 3 条文档向量。 | 41 条断言通过，包括 CRC、分片和错帧。1 条负向要求未通过，等待 150 ms 后残帧吞掉后续好帧。该测试未覆盖 Android UI、框架 GATT 和真实模块。 |
| 安全时效与重连 | C 隔离 `vectors14.exe`，真实 `safety.c` 与 `debug_service.c` 用纯模型触发。 | 5/5 场景确认底盘 199/200 ms、舵机 299/300 ms、时钟回绕、心跳/状态不续底盘、模拟断链锁存和显式旧 session 被拒。线上并未传入该 session，见 P1-02。 |
| UART 与 LINK 回调 | 隔离 `uart14.c` 编译实际 `uart_link.c`，使用假 HAL 和假 PD14。 | 3 项预期行为通过，包含 LINK 极性、错误后重启成功和环满后恢复。另复现 3 项观察结果，包含两条 rearm 失败路径、第二次 TX 忙被拒。未验证芯片的实际 IRQ、FE/NE/ORE 时序。 |
| 配置隔离检查 | GCC 对实际 `safety.c` 只做三配置、两种宏值的预处理。 | 6 个组合检查完成。默认门禁 0 的三种配置均无 ARM 成功分支。冲突的 SIM 宏组合保留 ARM 分支，隔离要求失败。未生成冲突配置的 MCU 镜像。 |

三配置资源来自 ARM 链接 MAP 的 Grand Totals，Code 栏含 MAP 中单独标示的嵌入数据。它与 Keil 工程的优化设置和链接方式不同。

| 配置 | Code | RO | RW | ZI |
|---|---:|---:|---:|---:|
| SIM | 38668 | 10460 | 100 | 22596 |
| BENCH | 38856 | 10484 | 100 | 22572 |
| RUN | 38860 | 10484 | 100 | 22572 |

交付 HEX SHA-256 为 `B3AEE1CA36F193BFE99089F9C4AAD6D12F2CD8F794758C15924ED209F7940EF5`。交付 APK SHA-256 为 `41C825D111EBAA9C39CA73CAB9B6E1EF4E56E066C59468702042873B98F0F031`。重编 Keil MAP 的 `USART1_IRQHandler`、`UART7_IRQHandler` 来自 `uart_link.o`，FDCAN 对应启动文件中仅保留默认弱向量，未链接 `HAL_FDCAN` 或 CAN 链路对象。参见隔离目录内 `baseline/keil.log`、`working/keil.log`、`arm-profiles.log`、`host.log`、`vectors-*.log`、`uart.log`。

## 5. V1.4 功能回归结论

| 验收条件 | 结论与证据 |
|---|---|
| 底盘指令 200 ms | 状态机模拟在 199 ms 仍有效，200 ms 锁存超时。APP 实际输出绕行普通斜坡，故端到端安全时限未通过，见 P0-02。 |
| 舵机指令 300 ms | 位标志模拟 299 ms 有效、300 ms 清除，底盘可在自己租约内保持。APP 仍追逐旧舵机目标，输出层未通过，见 P1-01。 |
| 底盘、舵机互不续期 | 状态机的独立时间戳通过交叉场景。两路在全局故障/撤权后同时失去许可，舵机独用的策略仍需定义。 |
| 心跳和状态不续运动 | 实际 C 调试服务的 PING/STATUS 未更新 `last_motion_ms`。它们可保持链路活动，底盘模型仍在 200 ms 超时。 |
| 脱链、重新连接与旧指令 | 传入 BLE 不在线后模型锁存，恢复链路不自动 ARM。线上缺会话字段及接收代次，Android 队列也有旧动作路径，端到端不能判通过。 |
| PC 监测权限与 CAN 移除 | 未发现运行时 CAN，PC 工具只发状态、版本，固件拒绝 PC ARM、MOTION、SERVO。STOP/DISARM 有独立权限缺陷。 |
| BLE GATT 与 Android 15 | 已确认实际 APK 为 target 35、源码 UUID 对应厂家默认。取得连接或写入排队不能证明应用协议可用。GATT→UART7→STM32 整链未测。 |

## 6. 文档一致性

继续以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为唯一权威工程状态入口。建议把已弃用的设计保留为带日期、版本和适用范围的历史记录。

| 文件 | 核对结果与修订意见 |
|---|---|
| `chen_bot_v_1_0/docs/CURRENT_STATE.md:7–15、26–27、57–80` | 当前 HEX/APK 哈希正确。区分发布字符串和线上 0.4.0。18:22 的 UART 历史记录对应 18:23 归档提交 `16ec8e8`，V1.4 提交为 22:49。19 帧/0 错按历史证据保留，V1.4 交付 HEX 未上板。 |
| `chen_bot_v_1_0/docs/DEVELOPMENT_STATUS.md:53–74、106–107`、`docs/DEVELOPMENT_STATUS.md:10–20` | 旧 CAN、阶段和 APK 条目仍在正文。收口当前链路到状态入口，保留历史日期和对应 SHA，给 `diag_photo/wiring_v1.4.0.pdf` 标注 UART 适用范围。 |
| `chen_bot_v_1_0/docs/TEST_REPORT.md:47–56、70–81`、`docs/TEST_REPORT.md:19–34` | 附录为 V1.4 构建/软件验证，历史 SIM、LCD、串口需分别绑定镜像和测试层。移除“缺手册”的现行含义，保留 BLE 无实机的状态。 |
| `chen_bot_v_1_0/docs/ANDROID.md:12、46、62、67–90`、`android/README.md:61` | 正文中的自动发现、旧 targetSdk 和 CAN 依赖矩阵与现行代码冲突。统一官方 UUID、API 35、PC USART1 依赖，修正已实现重连隔离的表述。 |
| `chen_bot_v_1_0/docs/PROTOCOL.md:54–74、83–106`、`docs/PROTOCOL.md:31–49` | 新文档的 0.01° 正确，85 行附近的通用超时表述与 200/300 ms 细则需统一。旧 35 B 与新 36 B 应有明确兼容指引。VER、STOP/DISARM、ACK 和旧会话语义须和实际实现同步。 |
| `docs/HARDWARE_INTERFACE.md:6–21` | 明确 V1.2 的旧图、候选支路及端子表用途，从现行入口链接 V3 接线图。端子排号和通断证据必须按实物板版记录。 |
| `chen_bot_v_1_0/docs/HARDWARE_V2.md:16–21、35–43、68–77` | TIM2/CAN 历史资源与下文 UART 生效项冲突。PD0/PD1 停止由固件使用，但仍需考虑板载收发器电气连接。区分独立急停设计、采样代码和已签认状态。 |
| `docs/GPIO_MAP.md:10–38、46–60` | 旧 TIM2/引脚候选与 V2 更改分段呈现仍易混淆。建立单张当前表，按 MCU GPIO、端子、IO 电平、板载保留、已签认逐项对应。 |
| `chen_bot_v_1_0/docs/RESOURCE_MAP.md:23–46、62–106`、`docs/RESOURCE_MAP.md:9–18` | 当前表仍残留 PA1/PB0/PA3、TIM2、CAN 占用，且旧候选与新表冲突。统一 TIM5、UART7、USART1、安全脚、禁用功能及 DMA 状态，并刷新资源统计。 |
| `README.md:8–29、40–62`、`chen_bot_v_1_0/README.md:88–113` | 根 README 同时将整个旧目录归档且引用其中的正式 PC，编译数字过时，CAN 待配置残留。正式 README 旧 CAN 状态及 12 V 降压建议与当前 5 V 候选支路冲突。以当前签认图为发布路径，老图只作历史追溯。 |

## 7. 下一阶段与最终判定

1. **V1.4.0 软件整改顺序。** 先关闭 P0-01 至 P0-03，再修正 300 ms 输出行为、会话与 STOP 处理、UART 丢帧恢复、GATT 队列和 PC 版本/应答。将本轮的边界与失败用例接入项目批准的测试入口，绑定修订提交和产物，再独立复审。
2. **V1.5X 待现场实测。** 由负责人组织按板版核验全部接线、供电、电气安全、BLE 全链路和串口当前镜像，验证 LCD/五向键、电机及舵机输出、编码器和传感器标定、急停与再使能、故障/复位、整机长跑和赛事验收。保留量化的波形、日志、失效测试和镜像 SHA。
3. **接续点。** 本轮版本基准、原工作区状态、P0/P1 触发条件、隔离脚本和实跑日志均已记录。隔离底稿为 `work/review-v14-20261130/audit-draft.md`。下次从指定提交及本清单复核，不把历史 UART、软件模拟或本轮成功构建提升为 V1.5X 实物结果。

**最终判定为 FAIL。** 构建可复现和帧格式一致是已取得的软件证据。当前 P0/P1 阻断正式软件审查通过，动力使用及 V1.5X 实物验收仍待独立验证。
