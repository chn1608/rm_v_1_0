# 安卓遥控 chen_bot_v_1_0（V1.5.3）

BLE 透传遥控端。源码三个文件：`MainActivity`（界面与状态栏）、`BleLink`（连接/服务发现/写入队列）、
`Protocol`（帧编解码与常量）。安装包 `chen_bot_v1.5.3.apk`（versionName 1.5.3 / versionCode 10）。

> **V1.5.3M1 未改安卓**：APK、源码、版本 1.5.3/versionCode 10 保持成功基线不变；M1 只维护 PC 工具/文档，
> 不需要重新安装 APK，也不存在 M1 APK。

## 功能

| 功能 | 说明 |
|---|---|
| 状态栏 | 六态（未连接/扫描/连接中/发现服务/已就绪/错误）+ 颜色 + 对端地址 + TX/RX/错误计数 |
| 固件身份 | 连接后自动查询版本，显示 `固件 V1.5.3 · RUN · 协议 0x10` 与功能位图 |
| 扫描 | 不按名字过滤，显示名称/地址/RSSI/绑定状态 |
| 连接 | 优先官方 GATT 服务；失败时枚举全部服务让操作者选（长按菜单：直连 / AUTO / 手动重连） |
| 控件门控 | 未就绪时方向键、ARM、舵机全部禁用 |
| 遥控 | 方向键按住连续发 MOTION，松手归零；STOP、ARM/DISARM、舵机滑块 500–2500 µs |
| 遥测 | 状态、控制权、电池、转速、K1/K2 后电压（0xFFFF 显示“未装配”）、动力/急停（V1.5.3 标“仅显示”）、故障名 |
| 配对 | GATT 5/15 时主动发起系统绑定，配对码 `000000` |

## 构建（不需要 Gradle）

```powershell
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

流程：`aapt2 link` → `javac -encoding UTF-8` → `d8 --min-api 23` → 合并 `classes.dex` →
`zipalign -p 4` → `apksigner sign/verify`。需要 Android SDK（build-tools 34.0.0、platforms/android-35）
与 JDK 17；签名用本地 `debug.keystore`（非发布密钥）。

## 安装与使用

1. 安装 `chen_bot_v1.5.3.apk`，授予蓝牙权限。
2. 打开 App：顶部显示"● 未连接"。
3. 点"扫描设备"→ 选设备 → 状态栏依次走到"已就绪"。
4. V1.5.3 可直接点 `ARM`（无需 PE3）；硬故障锁存时才需按车上绿色【再使能】。出现转速/动力变化后即可遥控。
5. 异常时把状态栏那一行文字与事件日志一起反馈，比看后台日志更快定位。

## 常见问题

| 现象 | 处理 |
|---|---|
| 扫描不到 | 检查系统蓝牙与权限；模块在 AT 配置模式时会拒绝连接（串口发 `AT+ENTM` 退出） |
| 连上即断 | 系统里"忘记设备"后重试（手机 BLE MAC 变化会让旧绑定失效） |
| ARM 返回 `NAK 7` | 硬故障锁存；排除后按车上 PE3 清除。V1.5.3 普通 ARM 不再要求 PE3 |
| 显示"仅发送" | 通知订阅失败；换通道或重连 |

文档：[`../docs/ANDROID.md`](../docs/ANDROID.md)　协议：[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)
