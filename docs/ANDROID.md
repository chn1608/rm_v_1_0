# 安卓遥控 V1.5.3 / V1.5.3M1a 维护

> **V1.5.4.4 增补（2026-12-16）**：Android 源码/APK 未改、未重编；协议向量 5 条 + BLE 策略本轮通过，未真机。  
> **首轮固件策略**：V1.5.4.4 对 `OWNER_BLE` 的非零 `MOTION` 返回 `ACK_DENIED`（BLE ARM/SERVO/STOP/零目标保留），因为 R05 停止队列/R10 代次整改延期。旧 M1a 的舵机与 STOP 功能保留；**BLE 电机动力不批准**。  
> 首轮电机控制端为 PC 有线 `pc_motor_debug`（R20）；不得把 Android 舵机历史成功外推为电机安全通过。

> **V1.5.4.3 增补（2026-12-15）**：Android 代码/APK 未改；旧 M1a（code 12）与 V1.5.4.3 固件协议兼容；顶部固件显示三段 1.5.4。
> 本轮仅 JVM 协议向量/BLE 策略回归通过；未重编 APK、未真机；不重新分发已撤回的 M1 code 11。

源码：`android/src/com/chenbot/remote/`（`MainActivity`、`BleLink`、`Protocol`、`BleSessionPolicy`）
产物：

| 版本 | 文件 | versionName / code | 说明 |
|---|---|---|---|
| 成功基线（保留） | `android/chen_bot_v1.5.3.apk` | 1.5.3 / 10 | 不改；可回退安装 |
| M1 维护（已撤回） | —（仅历史 tag `v1.5.3m1-candidate2`） | 1.5.3M1 / 11 | 真机点开即退出；已由 M1a 替换，不再分发 |
| M1a 维护候选 | `android/chen_bot_v1.5.3m1a.apk` | 1.5.3M1a / 12 | 2026-12-14；BLE 控制/UI + 启动兼容性修复；同 debug 签名 |
| 固件 | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.3.hex` | 1.5.3 / RUN | **未改；无需重烧** |

> M1/M1a 只维护 PC 与安卓；固件/HEX/协议/接线/安全保护/参数不变。原成功 APK 保留，新 M1a APK 使用同一 debug 证书
> （SHA-256 `4a22a956c9bd746090ddb2d437730129f3559037d55112f138cd5fc1e9989c3a`），可直接覆盖旧版；安装后应用标签为
> `chen_bot 遥控`，版本为 1.5.3M1a（code 12）。**真机启动、BLE 控制与 UI 布局尚未在本次验证**，需负责人安装复测。

## 1. 2026-12-14 反馈与根因

负责人反馈：PC M1 正常、延迟明显下降；但安卓 BLE 只能读状态、无法稳定操控，且 PC 日志长期出现“蓝牙已连接/蓝牙未连接”循环；
安卓顶部内容被系统条遮挡。

已确认/修正的根因：

1. **BLE 链路监督边界**：固件 V1.5.3 用最近有效应用帧判断 BLE owner 是否在线，默认 **500 ms**（`link_timeout_ms` 默认且最小 500 ms）。
   旧 App 的 `statusPoll` 恰好每 **500 ms** 发一次 STATUS，且 ARM 后没有任何心跳；轮询到达稍晚就 `ble_link=false`，
   固件进入链路降级并 `disarm_motion`，会话反复丢失。状态查询本身能刷新链路，所以表现为“能读状态但不能操控”和 1 Hz 左右闪断。
2. **单 owner**：截图中 PC 已 ARM 并持有控制权；旧 App 只显示 `NAK code 6`，没有解释同一时刻只能一个 owner，也没有释放/接管入口。
3. **生命周期**：旧 `onPause` 只发 `(0,0)` 并 `removeCallbacksAndMessages(null)`，没有 `onResume` 恢复轮询/心跳；
   长时间后台会触发 10 s link-loss 硬故障，回前台后无法自动恢复。
4. **UI 遮挡**：Manifest 未指定 NoActionBar，应用标签是乱码 `chen_bot 閬ユ帶`（UTF-8 被错误解码）；targetSdk 35 强制边到边，
   内容直接画在系统状态栏/刘海下，旧标题条与内容重叠。用户所说“安卓自带的文件名称显示条”即这类顶部系统/标题条。
5. **M1 code 11 启动闪退**：M1 首次修复引入了 API 29/30 类/方法（`android.graphics.Insets`、`WindowInsets.Type`、
   `WindowInsetsController`、`setDecorFitsSystemWindows`、状态栏/导航栏颜色）并修改 Manifest 主题；负责人真机点开即退出。
   M1a 撤回该构建，移除全部上述引用与主题覆盖，恢复平台默认主题 + `requestWindowFeature` 去旧标题条，
   所有新 UI 调用加 try/catch；仅 Android 15+ 用 API 23 已有的旧 `WindowInsets` getter。

## 2. M1 / M1a 行为改动

### 2.1 BLE 会话与链路

- 状态轮询：`500 ms → 200 ms`；链路心跳/轮询均在固件 500 ms 窗口内。
- ARM 成功（解析到 ACK ARM）后：**立即发一次 MOTION(0,0)**，随后每 **100 ms** 发当前运动状态（方向或 0,0），与 PC M1 一致；
  方向键不再各自 `postDelayed(100)`，统一由心跳驱动；松手/取消立即发 (0,0)。
- ACK/NAK：记录序号→命令类型，日志显示 `ACK ARM / NAK MOTION: ...`；成功后 `MOTION_REPLY(0x88)` 静默，不再刷屏。
- 离开前台：**仅当蓝牙自己拥有会话时**发送 `DISARM`，然后停止轮询/心跳/清空待定命令；若只是监视 PC/本地会话则不发 DISARM，
  避免误断其他控制端。回前台恢复 VERSION/STATUS 轮询。ARM 期间保持亮屏，避免息屏触发 pause。
- 控制权提示与接管：遥测显示 owner 与“蓝牙控制中 / 控制权在 PC / 本地 / 未占用”提示；PC/本地占用时按 ARM 弹出
  “释放并接管”确认框，先 DISARM，待状态回 STANDBY/owner NONE 后自动 ARM。手动 DISARM/STOP 仍随时可用。
- 控制权规则不变：一个时刻只有一个 owner；普通 ARM 成功才可 MOTION/SERVO；NAK 7 仍为硬故障锁存，需 PE3 清除。

### 2.2 UI（M1a 当前实现）

- 恢复平台默认主题（不改 Manifest `theme`），在 `onCreate` 中 `requestWindowFeature(FEATURE_NO_TITLE)` 去掉旧标题条（带 try/catch）；
  标签仍为 `chen_bot 遥控`（UTF-8）。
- 不再引用任何 API 29/30 类/方法；M1 code 11 的 NoActionBar 主题、`setDecorFitsSystemWindows`、`WindowInsets.Type/Controller`、
  `android.graphics.Insets`、状态栏/导航栏颜色设置全部移除。
- 仅 **Android 15+（API 35，系统强制边到边）**：`ScrollView` 通过 `OnApplyWindowInsetsListener` 用旧版
  `getSystemWindowInsetLeft/Top/Right/Bottom` 加顶部/底部安全区；旧版（API 23–34）保持系统默认 fit。
  设置浅色状态/导航栏图标（旧 flags，API 35 上尽力而为）；所有新调用有异常保护。
- 根布局/滚动视图白底；启动日志打印 `安卓 App V1.5.3M1a`。
- **真机是否修复启动/遮挡仍待负责人确认**；如仍闪退，需要手机型号、Android 版本与 logcat。

### 2.3 测试与构建

- 协议向量：`Protocol.java` 通过共享 `pc_host/vectors.txt` 的 5 条向量（编码、逐字节解析、CRC 拒绝）。
- BLE 策略：新增 `BleSessionPolicy`（`STATUS_POLL_MS=200`、`KEEPALIVE_MS=100`、固件默认/最小窗口 500 ms、owner 判定）
  与纯 JVM 测试 `BleSessionPolicyTest`；断言 200*2 ≤ 500、100 < 500、owner BLE+REMOTE 才算 armed 等。
- 构建：`build.ps1` 增加 `-Out/-VersionCode/-VersionName` 参数，默认输出 `chen_bot_v1.5.3m1a.apk`（12 / 1.5.3M1a）；
  保留原 `chen_bot_v1.5.3.apk` 不覆盖。`aapt2 link → javac → d8 → zipalign → apksigner` 通过；
  本次仅出现旧 `WindowInsets` getter 的 deprecated 警告；无错误。
- `aapt2 dump badging/xmltree` 核对：包名 `com.chenbot.remote`、versionCode 12、versionName 1.5.3M1a、
  label `chen_bot 遥控`，无自定义 Manifest 主题。
- `dexdump` 核对 M1a dex：`WindowInsetsController`、`WindowInsets$Type`、`android/graphics/Insets`、`setDecorFitsSystemWindows`、
  `setStatusBarColor`、`setNavigationBarColor` 引用数均为 **0**；`getSystemWindowInsetTop`/`requestWindowFeature` 存在。
- **未执行真机启动/BLE/UI 测试**：本机没有 adb/设备。下面的复测清单必须由负责人完成，不能以构建/静态测试代替。

## 3. 界面

**顶部状态栏**（整条背景随状态变色；M1a 通过去标题条 + Android 15 安全区避免遮挡）：

| 显示 | 颜色 | 含义 |
|---|---|---|
| ● 未连接 | 灰 | 空闲 / 已断开 |
| ● 扫描中… | 橙 | 正在扫描 |
| ● 正在连接 `xx:xx…` | 橙 | GATT 建链中 |
| ● 已连接，发现服务… | 橙 | 服务发现中 |
| ● 已就绪（…） | 绿 | 通道可用；若是"仅发送"则橙色、控件保持禁用 |
| ● 错误：… | 红 | 权限 / 扫描 / 连接失败 |

第二行：对端设备名或地址；第三行：TX/RX/错误计数；第四行：固件身份（VERSION 应答）。
启动日志含 App 版本。

**控件门控**：未到“已就绪”时方向键、ARM/DISARM、舵机滑块禁用（深度遍历置灰）。
**遥测区**：状态、控制权、电池、舵机脉宽、左右输出、左右转速、K1/K2 后电压、运行时间、动力/急停、故障名、
控制权/会话提示（见 §2.1）。

## 4. 操作

| 操作 | 效果 |
|---|---|
| 扫描设备 | 全部 BLE 设备（不按名字过滤），显示名称/地址/RSSI/绑定状态 |
| 点设备 / 长按 | 直连；长按可选直连/AUTO/手动重连 |
| ↑ ↓ ← → | 按下立即发当前方向；ARM 后 100 ms 心跳重发；松手/取消立即归零并继续心跳 |
| ARM | 无冲突直接 ARM；PC/本地占用时弹窗“释放并接管”（DISARM→等 STANDBY→ARM） |
| DISARM / STOP | 任意端可发；立即停止并释放；清心跳 |
| 舵机滑块 | 500–2500 µs，松手发 SERVO；未 ARM 会 NAK |
| PING | 连通性检查 |

切后台（`onPause`）：蓝牙自己拥有会话时发送 DISARM，停止轮询/心跳；监视 PC/本地时不发 DISARM。回前台恢复轮询，
会话已释放则重新 ARM；无需 PE3。连接断开后需重新选择设备连接。

## 5. BLE 兼容性（V1.4.1 成果保留）

- 扫描不做名称过滤：模块可能叫 `ATK-BLE02`、`MW579` 或只有 MAC。
- 优先官方服务 `9ECADC24-…-A3B50100406E`；找不到则枚举服务/特征，按 notify + write 配对；无法唯一确定时弹窗选择。
- `writeQueue` 上限 16，串行写入；GATT 状态 5/15 自动发起系统绑定（配对码 `000000`）；连接代次隔离旧回调。
- 通知订阅失败显示“仅发送”，控件保持禁用。
- M1/M1a 新增的只是上层会话节奏/控制权提示；GATT 服务、UUID、写入类型和绑定流程未改。

## 6. 构建

```powershell
cd android
powershell -ExecutionPolicy Bypass -File .\build.ps1
# 默认输出 chen_bot_v1.5.3m1a.apk（versionCode 12 / versionName 1.5.3M1a）
```

`build.ps1` 参数：`-Sdk`、`-Out`、`-VersionCode`、`-VersionName`；默认保留原 `chen_bot_v1.5.3.apk`。
流程：`aapt2 link` → `javac -encoding UTF-8` → `d8 --min-api 23` → 合并 `classes.dex` → `zipalign -p 4` →
`apksigner sign/verify`。SDK 需 `build-tools 34.0.0` + `platforms/android-35`；密钥为本地 `debug.keystore`（非发布密钥）。
`build.ps1` 以 UTF-8 BOM 保存（Windows PowerShell 5.1 中文兼容）。

## 7. 排障

| 现象 | 先查 |
|---|---|
| 点开 App 即退出 | M1 code 11 已知启动闪退（API 29/30 引用 + 主题覆盖）；请安装 M1a `chen_bot_v1.5.3m1a.apk`（code 12）。M1a 已移除这些引用；若仍闪退，请提供手机型号/Android 版本/logcat |
| 仍被顶部条遮挡 | 是否安装了旧 1.5.3/10；新包应显示 `chen_bot 遥控`、版本 1.5.3M1a/12。仍异常时记录手机型号/Android 版本/截图 |
| 仍不能 ARM/操控 | 看遥测控制权：PC/LOCAL 占用时按 ARM 选择“释放并接管”，或先 DISARM；普通 ARM 成功后才可 MOTION/SERVO |
| PC 日志仍闪断 | 确认安装 M1a APK 且 App 在前台；应持续 200 ms 状态 + 100 ms 心跳；切后台后 BLE link 变 false 是预期。仍有异常保存 PC 事件日志/手机型号 |
| 方向/舵机无动作 | 看 NAK：5=未 ARM，6=状态/owner 不允许，7=硬故障锁存；确认控制权 BLE、状态 REMOTE |
| 切后台后要重新 ARM | 有意行为：蓝牙自己拥有会话时 DISARM；回前台重新 ARM，无需 PE3 |
| 扫描不到/连上就断/卡发现服务 | 系统蓝牙/权限；模块 AT 模式；系统“忘记设备”后重连；长按选手动通道 |
| 安装失败 | 新包与旧包同 debug 签名，可直接覆盖；不同签名需先卸载旧包 |
| 仍见 `NAK 7` | 硬故障锁存；排除后按车上 PE3 清除，再 ARM |
| 旧版 `chen_bot 閬ユ帶` 标签 | 这是旧 APK 的乱码标签；安装 M1a 新包后应为 `chen_bot 遥控` |

相关：根目录 [`../README.md`](../README.md)、[`TEST_REPORT.md`](TEST_REPORT.md)、[`CURRENT_STATE.md`](CURRENT_STATE.md)、
[`OPEN_QUESTIONS.md`](OPEN_QUESTIONS.md)。
