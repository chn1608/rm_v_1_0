# 开发状态 V1.5.0

本文记录 V1.5.0 这一轮按 V1.5.MD §14 的九个阶段各自做了什么、证据在哪、还剩什么。
**当前状态以 [`CURRENT_STATE.md`](CURRENT_STATE.md) 为准**，本文只补充"怎么走到这一步"。

## 1. 阶段完成情况

| 阶段 | 任务 | 完成内容 | 证据 |
|---:|---|---|---|
| 0 | Git 同步、V1.4.2 审查、V3.0 分析 | 核对远程/本地状态；通读 V3.0 全文（701 行）；确认构建入口与依赖 | `git log`、V3.0 §0–§12 |
| 1 | 历史工程清理、硬件资源确认 | 删除 soft1/development、tools/usb2can、两套重复 docs；Keil 模板改为工程内 `Tools/template`；编码器/K1/K2 引脚落到 `board_config.h` | 清理后四类构建全部复跑通过；`docs/GPIO_MAP.md` |
| 2 | BSP、驱动、硬件功能适配 | 编码器 TIM3/TIM4、四路 ADC、继电器推断、IWDG、BMI088(SPI2)、SPI/串口保持 | `Firmware/BSP/board.c`、`Firmware/BSP/imu.c`、`Tests/test_core.c` |
| 3 | 功能锁解除、安全状态机、动力控制 | ACTUATION/ENCODER/ESTOP/RELAY/NVM 全开；再使能纪律；两段断链；堵转限时 | `features.h`、`safety.c`、单元测试 `safety_*`/`stall_guard` |
| 4 | FreeRTOS、中断、看门狗、可靠性 | 请求/应答环单一所有者、健康掩码喂狗、DWT 实时测量、异常安全化、参数 Flash 追加写 | `app.c`、`timebase.c`、`param_store.c` |
| 5 | Android、PC、LCD 集成 | APK 1.5.0（状态栏/固件身份/NAK 7）、PC 1.5.0（新字段/13 项用例）、LCD 新增 K1/K2/WDG/RST 行 | `android/`、`pc_host/`、`hmi.c` |
| 6 | 编译、软件测试、回归 | Keil 0 错 0 警；SIM/BENCH/RUN 三配置；主机 16 组；PC 13 项；安卓向量 5 条 | `docs/TEST_REPORT.md` §1–§3 |
| 7 | 接线与配电资料 | `wiring_v1.5.0`、`power_distribution_v1.5.0` 重新生成 | `diag_photo/` |
| 8 | V1.5.0 版本统一与交付 | version.h / Keil Define / LCD / APK / PC / 文件名全部 1.5.0，记录 SHA-256 | `docs/CURRENT_STATE.md` §3 |
| 9 | MD 同步与 GitHub | 文档合并为 `docs/` 一套；四个提交推送 main 与 development/v1.2 | `git log`、远程引用 |

## 2. 本轮发现并修掉的问题

| # | 问题 | 影响 | 处置 |
|---:|---|---|---|
| 1 | `features.h` 在 `profile.h` 之前被包含时 `CHEN_PROFILE` 未定义 → `CHEN_REAL_OUTPUTS` 恒 0 | **即使解锁 ACTUATION 也无法 ARM** | `features.h` 自己包含 `profile.h`；测试断言功能位图 |
| 2 | 参数保存原设计为"擦 128 KB 扇区" | 阻塞 1–2 s，500 ms 看门狗必复位 | 改为扇区 7 追加式记录（约 1 ms），扇区满时启动阶段整理 |
| 3 | 过压门槛按 V3.0 取 16.8 V | 未标定时满电电池可能被读成 17.4 V，满电误断 | 暂定 17.5 V，文档写明标定后收紧 |
| 4 | Flash 编程源缓冲是自动变量 | armcc 无法保证 32 字节对齐 | 改为文件级静态对齐数组 |
| 5 | comm/HMI 任务直接改安全状态 | V1.5 §7.2 禁止 | 请求/应答环，只有 control 任务改状态 |
| 6 | 舵机超时曾会拖累底盘心跳 | V3.0 R4 不允许 | 独立 `last_servo_ms`，超时只置 `servo_valid=false` |

## 3. 本轮明确不做的事（附理由）

| 项 | 理由 | 重新启用的条件 |
|---|---|---|
| ~~BMI088 IMU 驱动~~ | 本轮已实现（spi2 + WHO_AM_I 自检 + `MSG_IMU`），仅缺实物确认 | — |
| 速度闭环默认开启 | 轮径、最高转速、PID 增益无实测数据 | 完成 `DEBUG_GUIDE.md §4.3` 标定 |
| 电流采样 / 舵机位置反馈 | 硬件不存在 | 增加分流或 INA、换带位置反馈的舵机 |
| 重新引入 CAN | V3.0 明确删除；TIM2 仍保留不复用 | 需求变更 |

## 4. 剩余工作

全部剩余项都依赖实物，已列在 [`TEST_REPORT.md`](TEST_REPORT.md) §5（H1–H10）与
[`HARDWARE_TODO.md`](HARDWARE_TODO.md)。软件侧没有已知未完成项；
若实物验证发现问题，按 `docs/DEBUG_GUIDE.md` §5 的故障判读表定位。

## 5. 提交记录（本轮）

| 提交 | 内容 |
|---|---|
| `da1eea2` | V1.5.0 主体：功能锁、可靠性、协议、安卓、上位机、清理 |
| `ec5a278` | 过压门槛按未标定误差放宽到 17.5 V，同步哈希 |
| `051d1b1` | 参数记录静态对齐缓冲，去掉多余看门狗持有 |
| `00828ce` | 文档补充构建依赖位置 |
| 本轮后续提交 | HARDWARE_INTERFACE / DEVELOPMENT_STATUS、SIM 契约测试、安卓协议向量测试 |
