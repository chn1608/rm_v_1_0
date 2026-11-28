> **当前进度（2026-11-28）**：工程状态以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为准。
> 本文若与它冲突（引脚、构建统计、链路状态），以 CURRENT_STATE 为准。

# chen_bot_v_1_0 Android 遥控端

按《电控硬件选型与架构方案 V2.0》与固件当前状态实现：BLE 透传 + V1.0 帧协议。

## 功能

| 功能 | 说明 |
|---|---|
| BLE 扫描 / 连接 | 运行时发现服务：可写特征值发、可通知特征值收；若后续确认 ATK-BLE02 的 UUID 会自动优先使用 |
| 方向控制 | 按住方向键发 `MSG_MOTION`（±300‰），松手立刻发 0 |
| 急停/停止 | `MSG_STOP` |
| 使能 | `MSG_ARM` / `MSG_DISARM`（是否允许由固件安全状态机决定） |
| 舵机 | 滑动条 500–2500 µs，松手发 `MSG_SERVO` |
| 遥测 | 解析 36 字节 `MSG_STATUS_REPLY`：状态、控制权、电池、舵机、左右输出、故障码、运行时间 |
| 日志 | 收发记录（TX/RX/ACK/NAK） |

## 协议一致性

与 `docs/PROTOCOL.md` 完全一致：

```
A5 5A | 0x10 | type | len | seq(LE) | payload | CRC16-LE
CRC-16/CCITT-FALSE：poly 0x1021，init 0xFFFF，无反射、无末异或
```

`MSG_MOTION` 载荷 = 左 int16 LE + 右 int16 LE（千分比）；
`MSG_SERVO` 载荷 = uint16 LE（微秒）。

## 构建

无 Gradle，直接用 SDK 命令行工具，脚本 `build.ps1`：

```powershell
# 依赖：JDK 17 + Android SDK（build-tools 34.x、platforms/android-35）
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

流程：`aapt2 link → javac → d8 → zip 合并 dex → zipalign → apksigner`。
产物：`android\chen_bot_v1_0.apk`（用本机 debug key 签名，仅自用，不可上架）。

## 安装

```powershell
adb install -r chen_bot_v1_0.apk
```

或把 apk 拷到手机点击安装（需允许“安装未知来源”）。

## 使用

1. 手机蓝牙打开，进入 App，授予附近设备/定位权限；
2. 点「扫描」，在列表里点 `ATK-BLE02`（或你的模块名）连接；
3. 状态栏显示「就绪：可收发」后，用方向键/STOP/ARM/舵机滑动条操作；
4. 遥测区显示固件回报的状态与电压。

## 已知限制

- BLE 模块型号/供电/LINK 极性仍未实物确认（V2.0 §7.2），UUID 采用运行时发现；
- 固件默认 `CHEN_FEATURE_ACTUATION=0`，ARM 会被安全状态机拒绝，属预期；
- 本 App 只做遥控与遥测，不做参数写入（`MSG_PARAM_SET` 未接 UI）。
