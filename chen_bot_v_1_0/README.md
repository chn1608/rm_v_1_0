# 固件工程 chen_bot_v_1_0（V1.5.0）

STM32H723VGT6 / 达妙 MC02 的正式固件工程。分层结构、Keil MDK-ARM 工程、主机单元测试与
图纸生成脚本都在这里；工程文档统一放在仓库根目录的 [`../docs`](../docs)。

## 入口

| 内容 | 路径 |
|---|---|
| Keil 工程 | `MDK-ARM/chen_bot_v_1_0.uvprojx`（ST-Link V2 / 1 MB @ 0x08000000） |
| 正式镜像 | `MDK-ARM/chen_bot_v1.5.0.hex` |
| 版本唯一来源 | `Firmware/Config/version.h` |
| 引脚与常量 | `Firmware/Config/board_config.h` |
| 功能开关 | `Firmware/Config/features.h` |
| 任务与周期 | `Firmware/Config/profile.h` |
| 当前状态 | [`../docs/CURRENT_STATE.md`](../docs/CURRENT_STATE.md) |
| 协议 | [`../docs/PROTOCOL.md`](../docs/PROTOCOL.md) |

## 构建

```powershell
# Keil 命令行（或直接打开工程 F7）
D:\keil5\UV4\UV4.exe -r MDK-ARM\chen_bot_v_1_0.uvprojx -j0
# 产物：..\build\keil\chen_bot_v_1_0\chen_bot_v_1_0.hex

# 三配置（SIM/BENCH/RUN）用 armcc 直接构建
python Tools\build.py arm --profile all

# 主机单元测试（GCC）
python Tools\build.py host
```

Keil Define：`STM32H723xx, USE_HAL_DRIVER, HSE_VALUE=24000000UL, CHEN_PROFILE=3, CHEN_FW_VERSION_STR="1.5.0"`。

## 目录

```
Firmware/
  main.c              启动顺序：安全引脚 → 时钟 → 总线 → 设备表 → 应用
  APP/app.c           五任务、请求/应答环、控制步、快照
  Control/            safety / chassis / servo_ctrl / speed_loop / pid
  Service/            protocol / snapshot / param_store / faults
  Debug/              debug_service（只读应答 + 状态变更应用）
  Config/             version / features / profile / board_config / params
  Device/             devices.h + Real/ + Mock/ + keys
  BSP/                board / uart_link / lcd / timebase / layout.sct
  HMI/                页面渲染与字体（text.json → hmi_text.h）
Tests/test_core.c     主机单元测试（15 组）
Tools/                build.py / keil_project.py / 图纸脚本 / 模板
MDK-ARM/              Keil 工程与正式 hex
```

## 运行配置

| 配置 | 真实输出 | 急停输入 | 用途 |
|---|---|---|---|
| SIM | 禁止 | 不监控 | 主机/算法验证 |
| BENCH | 允许（需 ARM） | 监控但不强制 | 台架调试 |
| RUN | 允许（需 ARM） | **强制** | 整车交付 |

RUN 固件在未接急停时会锁存 `FAULT_ESTOP` 并拒绝 ARM——台架调试请把 PE2 短接到 GND。

## 安全约定

- 上电无动力，K1/K2 断开、STBY 低、PWM 0。
- 物理再使能（PE3）是唯一解除硬故障与授权 ARM 的途径，一次性、60 s 有效。
- 200 ms 运动超时、300 ms 舵机超时、500 ms/10 s 两段断链降级。
- 看门狗 500 ms，只在 5 个任务全部健康时喂狗；复位后不恢复运动。

**AI 不烧录、不带载、不伪造测试结果。**
