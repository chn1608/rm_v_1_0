# 安卓遥控 V1.5.3 / V1.5.3M1a 维护

**V1.5.4.3 电机专项沿用本 Android 源码/APK 未改**：协议/命令/STATUS 布局不变，旧 M1a（code 12）可连接并控制舵机/发送
MOTION；VERSION 三段显示仍为 `1.5.4`，完整 `1.5.4.3` 见 LCD/HEX 名/构建清单。本轮仅运行协议向量/BLE 策略回归，
**未重编 APK、未真机**；不重新分发已撤回的 M1 code 11。

源码：`android/src/com/chenbot/remote/`（`MainActivity`、`BleLink`、`Protocol`、`BleSessionPolicy`）
成功基线 APK：`android/chen_bot_v1.5.3.apk`（versionName 1.5.3 / versionCode 10，保留不覆盖）
维护 APK：`android/chen_bot_v1.5.3m1a.apk`（versionName 1.5.3M1a / versionCode 12，2026-12-14）
固件：**V1.5.3（未改）**；M1/M1a 不需要重新烧录固件。

> **V1.5.3M1a 安卓维护（2026-12-14）**：修复 BLE 只能读状态不能稳定操控、PC 日志出现连接/断联循环，
> 以及 Android 15 边到边 + 旧标题条导致顶部内容被遮挡。**初版 M1（code 11）真机点开即退出，已撤回**；
> M1a（code 12）移除 API 29/30 类/方法引用与主题覆盖，恢复默认主题 + `requestWindowFeature` 去旧标题条。
> 原成功版 APK 保留；M1a 使用同一 debug 签名，可覆盖安装。**真机启动/BLE/布局仍需负责人复测**。

## 1. 本次修复的根因与行为

| 问题 | 根因 | M1a 处理 |
|---|---|---|
| BLE 读状态正常但不能操控，PC 日志反复“蓝牙已连接/未连接” | 固件按 **500 ms**（`link_timeout_ms` 默认且最小 500 ms）判断 BLE 链路；旧 App 状态轮询恰好每 **500 ms**，还**没有** ARM 后心跳。轮询稍晚就 `ble_link=false`，固件降级并 disarm，会话反复丢失 | 状态轮询改 **200 ms**；ARM ACK 后每 **100 ms** 发 `MOTION`（方向/0,0，和 PC M1 一致）；方向键不再单独重复，改为同一心跳驱动；链路在 500 ms 窗口内持续刷新 |
| PC 已 ARM 时 Android 无法 ARM | 固件同一时刻只允许一个 owner；旧 App 只报 `NAK ... code 6` | 遥测区直接显示控制权与原因；当 PC/本地占用时按 ARM 弹窗“释放并接管”：先 DISARM，等状态回 STANDBY 后自动 ARM；也可手动 DISARM 再 ARM |
| 切后台后无法恢复/误伤 PC | 旧 `onPause` 只发一次 `(0,0)` 并清空所有定时器，无 `onResume` 恢复；且任何端 STOP/DISARM 都生效 | 离开前台时只释放**蓝牙自己拥有的**会话（发送 DISARM）并停表；若只是监视 PC/本地会话则不动它。`onResume` 恢复轮询/VERSION；ARM 期间保持亮屏，避免超时息屏触发 pause |
| UI 顶部被 Android 自带条遮挡 | 旧 Manifest 未去 ActionBar、应用标签还是乱码；targetSdk 35 强制边到边，内容绘制到系统状态栏/刘海下。M1 用 NoActionBar 主题 + API 30 类修复，但真机启动闪退 | M1a 恢复默认主题 + `requestWindowFeature(FEATURE_NO_TITLE)` 去旧标题条、标签改 `chen_bot 遥控`；仅 Android 15+ 用旧版 `WindowInsets` getter 加安全区；所有新调用 try/catch |
| ACK/NAK 难读、心跳刷日志 | 旧 ACK 只打印 code；MOTION 的 0x88 回复默认打印；方向键独立 100 ms 重复 | ACK/NAK 映射序号到 ARM/DISARM/STOP/MOTION/SERVO/PING；`0x88` 静默；NAK 带命令名和当前控制权提示 |

**不改**：固件/HEX、BLE 模块 AT 配置、GATT 服务/特征、协议帧、安全/链路监督参数、PC 工具、接线。
**不改**：原 `chen_bot_v1.5.3.apk`（仍可回退安装）。

## 2. 界面

**顶部状态栏**（整条背景随状态变色，是判断 BLE 到底走到哪一步的入口；现在位于系统状态栏下方）：

| 显示 | 颜色 | 含义 |
|---|---|---|
| ● 未连接 | 灰 | 空闲 / 已断开 |
| ● 扫描中… | 橙 | 正在扫描 |
| ● 正在连接 `xx:xx…` | 橙 | GATT 建链中 |
| ● 已连接，发现服务… | 橙 | 服务发现中 |
| ● 已就绪（…） | 绿 | 通道可用；若是"仅发送"则橙色且控件保持禁用 |
| ● 错误：… | 红 | 权限 / 扫描 / 连接失败 |

第二行：对端设备名或地址。第三行：`TX / RX / 错误` 实时计数。第四行：固件身份（`固件 V1.5.3 · RUN · 协议 0x10` + 功能位图）。
启动日志会打印 `安卓 App V1.5.3M1a`，APK 名字/安装信息也带 1.5.3M1a/12，便于确认装的是新包。

**控件门控**：未到“已就绪”时方向键、ARM/DISARM、舵机滑块全部禁用。

**遥测区**：状态、控制权、电池、舵机脉宽、左右输出、左右转速、K1/K2 后电压（未装配）、运行时间、动力/急停、故障名；
M1 额外显示一行**控制权与 BLE 会话提示**：
- `蓝牙控制中：每 100 ms 自动保持会话`
- `控制权在 PC：蓝牙暂不能操控；先按 DISARM（PC 或本页）释放，再 ARM`
- `控制权在本地：…` / `未占用控制权：ARM 后由蓝牙接管`
- 故障/急停：提示先排除并按 PE3 清除。

**布局**：通过 `requestWindowFeature` 去掉旧标题条；仅 Android 15+ 下内容按系统栏/刘海 insets 下移；旧版使用系统默认 fit。
**若点开即退出，说明仍在运行已撤回的 M1 code 11；请安装 M1a code 12，并把手机型号/Android 版本/弹窗发给负责人。**

## 3. 操作

| 操作 | 效果 |
|---|---|
| 扫描设备 | 列出全部 BLE 设备（不按名字过滤），显示名称/地址/RSSI/绑定状态 |
| 点设备 | 直连（默认）；失败时长按可选 AUTO 连接/手动重连 |
| ↑ ↓ ← → | 按下立即发方向，ARM 后 100 ms 自动重发当前方向（300‰）；松手/取消立即发 (0,0) 并继续 100 ms 心跳 |
| ARM | 无冲突时发 ARM；成功后起 100 ms 心跳。**若当前控制权在 PC/本地**，弹窗可“释放并接管”（先 DISARM 再自动 ARM） |
| DISARM / STOP | 明确释放/停止；任意端可用；停止心跳 |
| 舵机滑块 | 500–2500 µs，松手发 `SERVO`（未 ARM 时固件会 NAK not-armed） |
| PING | 链路连通性检查 |

- ARM 后每 100 ms 发 MOTION，空闲为 `(0,0)`；方向按住时发当前方向；松开回 `(0,0)`。
- 离开前台（Home/切应用/锁屏）：若蓝牙自己拥有会话，发 DISARM 并停轮询，避免后台 10 s link-loss 硬故障；只是监视 PC/本地时不发 DISARM。
- 回前台：恢复 VERSION/STATUS 轮询。若之前会话已释放，重新 ARM；若连接已断，重新连接。
- 同一时刻只有一个控制端；PC 占用时不会在后台偷偷抢控制。

## 4. BLE 兼容性

- 扫描不做名称过滤：模块可能叫 `ATK-BLE02`、`MW579` 或只有 MAC。
- 连接后优先官方服务 `9ECADC24-…-A3B50100406E`；找不到则枚举服务/特征，按 notify + write 配对；无法唯一确定时弹窗选择。
- 写入串行化（`writeQueue` 上限 16）；GATT 状态 5/15 自动发起系统绑定（配对码 000000）；连接代次隔离旧回调。
- 通知订阅失败 → “仅发送”，控件保持禁用；状态读取正常说明当前 CCCD 成功。
- **链路节奏**：固件 V1.5.3 用最近有效应用帧判断 BLE owner 是否在线，默认且最小 500 ms。M1/M1a App 用 200 ms 状态轮询 + 100 ms 已 ARM 心跳；
  策略由 `BleSessionPolicy` 和 JVM 测试锁定（`STATUS_POLL_MS=200`、`KEEPALIVE_MS=100`、窗口 500 ms）。
- 若现场实际 `link_timeout_ms` 被改大，该节奏仍安全；若未来固件缩短最小窗口，必须重新评估。

## 5. 构建与测试

```powershell
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1     # 输出 chen_bot_v1.5.3m1a.apk (code 12 / 1.5.3M1a)
# 原 chen_bot_v1.5.3.apk 保留；build.ps1 默认不再覆盖它
```

流程：`aapt2 link`（写入 versionCode/versionName/targetSdk）→ `javac -encoding UTF-8` → `d8 --min-api 23` →
合并 `classes.dex` → `zipalign -p 4` → `apksigner sign/verify`。SDK 需 `build-tools 34.0.0` + `platforms/android-35`；
密钥为本地 `debug.keystore`（非发布密钥）。

本轮已执行：

```powershell
# 协议 5 条共享向量
javac -encoding UTF-8 -d build\javatest android\src\com\chenbot\remote\Protocol.java android\test\com\chenbot\remote\ProtocolVectorTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest pc_host\vectors.txt
# BLE 时序/所有权策略测试（纯 JVM）
javac -encoding UTF-8 -d build\androidtest android\src\com\chenbot\remote\Protocol.java android\src\com\chenbot\remote\BleSessionPolicy.java android\test\com\chenbot\remote\BleSessionPolicyTest.java
java -cp build\androidtest com.chenbot.remote.BleSessionPolicyTest
```

结果：协议向量通过；BLE 策略测试通过；`build.ps1` 构建成功并签名校验通过；APK 清单元数据核对为
`versionCode=12`、`versionName=1.5.3M1a`、label=`chen_bot 遥控`、无自定义 Manifest 主题；`dexdump` 确认
`WindowInsetsController`/`WindowInsets$Type`/`android/graphics/Insets`/`setDecorFitsSystemWindows`/状态栏颜色设置引用为 0。
**未在真机上验证启动、BLE 控制与 UI 布局**（本机没有 adb/设备）；这些仍需负责人安装 M1a 复测。

## 6. 排障

| 现象 | 先查 |
|---|---|
| 点开 App 即退出 | M1 code 11 已知启动闪退（API 29/30 引用 + 主题覆盖）；请安装 M1a `chen_bot_v1.5.3m1a.apk`（code 12）。M1a 已移除这些引用；若 M1a 仍退出，请提供手机型号/Android 版本/弹窗文字/logcat |
| 顶部仍被遮挡/仍有标题条 | 是否装了旧 1.5.3/10 APK；新包应为 `chen_bot 遥控`、版本 1.5.3M1a/12。仍异常时记录手机型号/Android 版本/截图 |
| 仍看不到控制权或不能 ARM | 遥测区看 owner：`PC`/`LOCAL` 时按 ARM 选择“释放并接管”，或先 DISARM；一个时刻只能一个 owner。旧 App 的不稳定性也可能让人误以为 PC 仍占用 |
| PC 日志仍反复蓝牙连接/断开 | 确认已安装新 APK 且 App 在前台；PC M1 的蓝牙事件来自固件 `ble_link`。新 App 应持续 200 ms 状态 + 100 ms 心跳；若日志在 App 切后台后出现断开是预期。仍有异常请保存 PC 事件日志与手机型号 |
| BLE 可以读状态但方向/舵机无动作 | 先 ARM 成功（控制权 BLE、状态 REMOTE）；确认没有被 PC 占用；看 NAK 原因（code 5=未 ARM，code 6=状态/owner 不允许，code 7=硬故障锁存） |
| App 切后台后要重新 ARM | M1/M1a 有意在蓝牙自己拥有会话时 DISARM 以保证安全；回前台重新 ARM 即可，无需 PE3 |
| 扫描不到/连上就断/卡在发现服务 | 系统蓝牙与权限；模块是否 AT 模式；系统里“忘记设备”后重连；长按设备选手动通道 |
| 安装失败 | 确认新包签名与旧包一致（同 debug.keystore）；同签名可直接覆盖 versionCode 10/11；不同签名需先卸载旧包（会丢本地日志/设置） |
| ARM 一直 `NAK 7` | 硬故障锁存；排除硬故障后按车上 PE3 清除，再 ARM。普通 ARM 不再要求 PE3 |
| 点系统设置里的设备没有"连接" | 这是 BLE，不是经典蓝牙；必须在 App 内连接 |

## 7. 回滚

- 回滚安卓：卸载/覆盖回 `android/chen_bot_v1.5.3.apk`（versionName 1.5.3 / versionCode 10）；**固件无需重烧**。
- 成功基线备份 `rm_v_1_0_V1.5.3_SERVO_PASS_20261214_220207` 仍含原 APK、HEX、PC 工具；不移动成功标签。
- M1a 人工复测前不合并主线、不打正式 `v1.5.3m1` 标签；候选标签见 `CURRENT_STATE.md`。

相关：[`../docs/ANDROID.md`](../docs/ANDROID.md)、[`../docs/OPEN_QUESTIONS.md`](../docs/OPEN_QUESTIONS.md)、
[`../docs/CURRENT_STATE.md`](../docs/CURRENT_STATE.md)。
