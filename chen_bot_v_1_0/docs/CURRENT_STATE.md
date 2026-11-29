# 当前进度（唯一权威状态）

更新：2026-11-29　版本：**V1.4.0**　链路：UART 上位机 + BLE 遥控（CAN 已移除）

> 本文件是工程状态的唯一入口，其它文档冲突时以本文为准。

## 1. 版本

| 项 | 值 |
|---|---|
| 固件 | **1.4.0**（`Firmware/Config/version.h` 唯一来源） |
| Keil 工程 | Define `CHEN_FW_VERSION_STR="1.4.0"` |
| LCD | V1.40 |
| Android | versionName 1.4.0 / versionCode 4 / targetSdk 35 |
| 协议 | V1.0（帧版本字节 `0x10`，未变） |

## 2. 链路

```text
Android 15 ──BLE GATT──> ATK-BLE02/MW579 ──UART7(PE8/PE7)──> STM32H723
Windows PC ──USB-UART──> ──USART1(PA9/PA10)──> STM32H723
```

| 链路 | 参数 |
|---|---|
| PC | USART1 PA9(TX)/PA10(RX)，115200 8N1，3.3 V TTL（已实机验证） |
| BLE | UART7 PE8(TX)/PE7(RX)，115200 8N1；LINK=PD14（低=已连接），STA=PD15 |

## 3. 蓝牙官方资料结论（ATK-MW579 手册 V1.3 / BLE02 旧资料）

| 项 | 结论 |
|---|---|
| 模块 | ATK-BLE02（V1.3 PCB），新资料对应 ATK-MW579 芯片 |
| 供电 | 3.3–5 V（底板）；IO 电平 **3.3 V**，接 5 V 需电平转换 |
| 串口 | 默认 **115200** 8N1，可 1200–230400 |
| GATT 服务 | `9ECADC24-0EE5-A9E0-93F3-A3B50100406E` |
| TX（模块→手机，通知） | `9ECADC24-0EE5-A9E0-93F3-A3B50300406E` |
| RX（手机→模块，写） | `9ECADC24-0EE5-A9E0-93F3-A3B50200406E` |
| LINK | **低电平 = 已连接**，高 = 断开 |
| 分包 | 默认 20 字节/包，可 `AT+UARTTIM` 调打包时间 |
| AT 模式 | `AT+ENTM` 进入透传 |

固件按 LINK 低电平判定连接；安卓端只绑定官方服务，找不到即报错，不再猜测 UUID。

## 4. 固件状态

| 项 | 状态 |
|---|---|
| 编译 | Keil 0 错误 0 警告，**Code 50652 / RO 10484 / RW 100 / ZI 22572** |
| 串口驱动 | 中断收发 + 256 B 环形缓冲（V3.0 基线，未改动） |
| 舵机有效期 | 独立 `last_servo_ms`/`servo_valid`（`CHEN_SERVO_TIMEOUT_MS=300`），不再延长底盘心跳 |
| 底盘超时 | `CHEN_MOTION_TIMEOUT_MS=200`，仅由 MOTION 刷新 |
| BLE 判联 | UART 就绪 + LINK 低 + 应用层收帧在 `CHEN_LINK_TIMEOUT_MS` 内 |
| 断链 | 所有者是 BLE 且链路失效 → `FAULT_LINK` → 停机 |
| 动力 | `CHEN_FEATURE_ACTUATION=0`（未启用） |

## 5. 交付物

| 内容 | 路径 | SHA-256 |
|---|---|---|
| HEX | `MDK-ARM/chen_bot_v_1_0.hex` | `B3AEE1CA36F193BFE99089F9C4AAD6D12F2CD8F794758C15924ED209F7940EF5` |
| APK | `android/chen_bot_v1_0.apk` | `41C825D111EBAA9C39CA73CAB9B6E1EF4E56E066C59468702042873B98F0F031` |

## 6. 测试

| 项 | 结果 |
|---|---|
| Keil 编译 | 0/0 |
| 主机 C 用例 | 通过 |
| PC 协议用例 | 7/7 通过（帧向量、CRC、解析、单位） |
| APK 构建 | 通过（versionCode 4 / targetSdk 35） |
| 实机 UART | 已通（2026-11-29 18:22，19 帧 0 错） |
| BLE 实机 | **未验证**（模块未接） |

## 7. 未闭合（需硬件）

编码器电平/引脚/轮径、TB6612 堵转保护、急停与再使能实物接线、触点粘连切断、
BLE 实物型号与供电、PC4/PA4/PA6 两点标定。

## 8. 规则

AI 不烧录；每次改动同步版本号与 MDK-ARM 最新 hex；不新增测试/探针代码。
