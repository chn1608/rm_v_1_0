> **当前进度（2026-11-28）**：工程状态以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为准。
> 本文若与它冲突（引脚、构建统计、链路状态），以 CURRENT_STATE 为准。

# Android 遥控端

源码：仓库 `android/`；安装包：`android/chen_bot_v1_0.apk`（本机 debug key 签名，自用）。

## 与固件的对应关系

| 项 | 固件 | App |
|---|---|---|
| 链路 | UART7（PE7/PE8）+ ATK-BLE02 透传 | BLE GATT，运行时发现可写/可通知特征值 |
| 帧格式 | `A5 5A 10 type len seq CRC16` | `Protocol.java` 逐字节一致 |
| CRC | CRC-16/CCITT-FALSE（poly 0x1021, init 0xFFFF） | 同算法 |
| 运动 | `MSG_MOTION`：左 int16 LE + 右 int16 LE（‰） | 按住方向键发 ±300‰，松手发 0 |
| 舵机 | `MSG_SERVO`：uint16 LE（µs） | 滑条 500–2500 µs |
| 停止/使能 | `MSG_STOP` / `MSG_ARM` / `MSG_DISARM` | 对应按钮 |
| 遥测 | `MSG_STATUS_REPLY` 36 字节 | 解析状态/控制权/电池/舵机/左右/故障/运行时间 |

一致性验证（本机 JVM 与 Python 参考实现逐字节比对）：

```
STATUS a55a10020000003ef8
MOTION a55a10080407007800b0ff9a9b
SERVO  a55a1009020300dc05e751
```

## 构建

不依赖 Gradle/Android Studio，使用 SDK 命令行工具链：

```
aapt2 link → javac → d8 → zip 合并 classes.dex → zipalign → apksigner
```

```powershell
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

依赖：JDK 17（Temurin）、Android SDK `build-tools 34.0.0` 与 `platforms/android-35`。
脚本自动定位 `C:\Android\sdk` 与 `C:\Program Files\Eclipse Adoptium`。

产物：`android/chen_bot_v1_0.apk`
- package `com.chenbot.remote`
- minSdk 23 / targetSdk 33
- 启动 Activity `MainActivity`，标签「chen_bot 遥控」
- 签名证书：`CN=chen_bot debug`（调试用，不可上架）

## 使用

1. 手机开启蓝牙 → 安装 APK → 授予「附近设备 / 定位」权限；
2. 点「扫描」，列表中点模块名连接；
3. 状态栏显示「就绪：可收发」后即可操作；
4. 方向键按住发送、松手归零；STOP 立即停；ARM/DISARM 由固件安全状态机裁决；
5. 遥测区显示固件回报数据。

## 已知限制（与 V2.0 待确认项一致）

| 项 | 说明 |
|---|---|
| BLE UUID | ATK-BLE02 的 service/characteristic UUID 未在现有资料中确认，App 采用运行时发现（优先尝试 FFF0 / Nordic UART / FFE0） |
| 型号与极性 | BLE 型号、供电、LINK/STA 极性仍待实物核对，确认前不接模块 |
| ARM 被拒 | 固件 `CHEN_FEATURE_ACTUATION=0`，ARM 会被安全状态机拒绝，属预期 |
| 参数写入 | `MSG_PARAM_SET` 未接 UI，仅遥控与遥测 |

## 依赖矩阵（按运行模式）

| 模式 | 需要 | 不需要 |
|---|---|---|
| Android APK | 无（纯 Android SDK 构建产物） | PC 端任何库 |
| PC 图形监控（`gui.py`） | `pyserial`（USB2CAN 后端） | `python-can` |
| PC 命令行 `--usb2can` | `pyserial` | `python-can` |
| PC `--can`（SLCAN/gs_usb） | `python-can` + 驱动 | `pyserial` |
| 仿真 / 回放 | 无 | 两者都不需要 |

## V1.4 官方 GATT 与可靠性

| 项 | 值 |
|---|---|
| 服务 | `9ECADC24-0EE5-A9E0-93F3-A3B50100406E` |
| TX（通知） | `9ECADC24-0EE5-A9E0-93F3-A3B50300406E` |
| RX（写） | `9ECADC24-0EE5-A9E0-93F3-A3B50200406E` |
| 目标平台 | Android 15（targetSdk 35），minSdk 23 |

- 只绑定官方服务；服务缺失时明确报错，不猜测其它可写特征；
- 写入串行化队列（一次一个 outstanding write，队列上限 16，超限丢最旧）；
- 每次连接递增 generation 并清空队列与解析器，旧回调被忽略；
- `onPause` 立即发送零速 + STOP，重连不恢复历史指令；
- 版本 1.4.0（versionCode 4）。

## V1.4.1 最大兼容性

| 模式 | 行为 |
|---|---|
| 直连 | 默认，不要求先配对 |
| AUTO | 直连失败（133）后长按设备选择，后台持续重试 |
| 手动重连 | 释放旧 GATT 后重建 |

- 扫描不按名称/服务过滤，未命名设备也列出（名称、地址、RSSI、配对状态）；
- GATT：官方服务优先 → 否则枚举全部服务，自动选写+通知，并弹窗允许手动改选；
- 写入自适应 Write / Write-No-Response；CCCD 订阅确认后才报"就绪"；
- 认证错误（5/15）时主动 `createBond()`，配对码 000000；
- 每次连接递增 generation、清队列与解析器；
- 版本 1.4.1（versionCode 5）。

## V1.4.2 界面状态栏

| 状态 | 颜色 | 含义 |
|---|---|---|
| ● 未连接 | 灰 | 空闲/已断开 |
| ● 扫描中… | 橙 | 正在扫描 |
| ● 正在连接 xx | 橙 | GATT 建链中 |
| ● 已连接，发现服务… | 橙 | 服务发现中 |
| ● 已就绪（可收发） | 绿 | 通道可用，控件解锁 |
| ● 错误：… | 红 | 权限/扫描/连接失败 |

状态栏同时显示对端地址与 TX/RX/错误计数；未就绪时控制按钮禁用。
