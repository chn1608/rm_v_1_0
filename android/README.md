# 安卓遥控 V1.5.4.2 回归整改候选（基于 V1.5.3M1a 兼容基线）

源码：`android/src/com/chenbot/remote/`（`MainActivity`、`BleLink`、`Protocol`、`BleSessionPolicy`）
测试：`android/test/com/chenbot/remote/`（`ProtocolVectorTest`、`ProtocolV154Test`、`BleSessionPolicyTest`）

| 版本 | 文件 | versionName / code | 状态 |
|---|---|---|---|
| 成功基线（保留） | `android/chen_bot_v1.5.3.apk` | 1.5.3 / 10 | 不改；可回退安装 |
| M1a 冻结基线（保留） | `android/chen_bot_v1.5.3m1a.apk` | 1.5.3M1a / 12 | 不改；BLE 控制/舵机冻结版，可回退 |
| 历史故障候选（保留） | `android/chen_bot_v1.5.4.apk`（若本地归档中存在） | 1.5.4 / 13 | 不复用为恢复源 |
| **V1.5.4.2 候选** | `android/chen_bot_v1.5.4.2.apk` | **1.5.4.2 / 15** | 2026-12-15；增加只读 SYS_DIAG/bit15/回归策略提示；同 debug 签名；**未真机验证** |
| 固件候选 | `chen_bot_v_1_0/MDK-ARM/chen_bot_v1.5.4.2.hex` | 1.5.4.2 / RUN | 完整串 1.5.4.2；最终哈希见 MANIFEST；本目录未改固件 |

> **V1.5.4.2 安卓改动**：在 V1.5.3M1a 的 BLE 保持会话/接管/生命周期与启动兼容性基础上，保留 V1.5.4 的只读 `MOTOR_DIAG`、
> `BUILD_INFO` 与 `STATUS` 显示，新增只读 `SYS_DIAG`（feature bit15）并显示 raw/年龄/错误计数/NVM/首因/电源状态。
> 成功基线 V1.5.3/V1.5.4 按功能位降级，不盲发新查询。**策略提示已对齐 V1.5.4.2**：PE2/电源是实时条件，PE3 只清硬故障
> （IWDG/boot、10 s 断链、设备/自检），不把上电/普通 STOP/PE2 释放误报为必须 PE3。
> **未在真机上验证启动、BLE、布局或诊断显示**；本机无 adb/设备。
> 原 `chen_bot_v1.5.3.apk`、`chen_bot_v1.5.3m1a.apk` 均未覆盖；新包使用同一 debug 证书，可直接覆盖安装。
>
> **冻结记录（2026-12-15）**：舵机控制冻结 tag `servo-release-20261215` → `0949ca7`（冻结文档提交 `6511747`）；
> 冻结组合为固件 1.5.3 + PC 1.5.3M1 + Android 1.5.3M1a（code 12）。V1.5.4 未合并 `main`；M1/M1a 历史见 §6。

## 1. V1.5.4 改动

### 1.1 版本与签名

- `AndroidManifest.xml`：`versionCode="13"`、`versionName="1.5.4"`；应用标签仍为 `chen_bot 遥控`，**未加 Manifest 主题**。
- `MainActivity.APP_VERSION = "V1.5.4"`；启动日志为 `安卓 App V1.5.4（BLE 保持会话 + 边到边适配 + 只读诊断）`。
- `build.ps1` 默认参数：`-VersionCode 13 -VersionName 1.5.4 -Out "chen_bot_v1.5.4.apk"`；脚本仍以 **UTF-8 BOM** 保存（PowerShell 5.1 中文兼容）。
- 新 APK：`chen_bot_v1.5.4.apk`，**37,267 字节**，SHA-256
  `5E7C75911650FDDBBFF8ADCCEB3CA9FF4B5A89FC0D39288BDF6BEB446AF4F7DC`（重建版，含 V1.5.4 UI 联锁提示修正）。
  首次构建的 `8BED7F98…DA6B` 因 UI 仍按“≥1.5.2 放宽”显示而被替代，**已作废**，不要分发。
- 签名证书 SHA-256：`4a22a956c9bd746090ddb2d437730129f3559037d55112f138cd5fc1e9989c3a`（与 M1a/1.5.3 相同，`CN=chen_bot debug`）。
- 旧 APK 未动：`chen_bot_v1.5.3.apk`（29,075 B，SHA `48EEDA09…BE986681`）、`chen_bot_v1.5.3m1a.apk`（33,171 B，SHA `B1C23512…14E1631C`）。

### 1.2 协议（`Protocol.java`）

- 保留 `VERSION=0x10`、`STATUS` 48 B（layout 2，兼容 36 B layout 1）、12 B `VERSION_REPLY` 与全部旧命令/应答 ID。
- 新增命令/应答：`MSG_MOTOR_DIAG=0x0F` / `MSG_MOTOR_DIAG_REPLY=0x8F`、`MSG_BUILD_INFO=0x12` / `MSG_BUILD_INFO_REPLY=0x92`；请求载荷为空，应答为内联回包。
- 新增 `VERSION` 功能位：`FEATURE_MOTOR_DIAG=0x2000`（bit13）、`FEATURE_BUILD_INFO=0x4000`（bit14）；V1.5.4 RUN 预期 `features=0x007F37`，V1.5.3 为 `0x001F37`。
- 新增纯 JVM 解码器（`Protocol` 内部静态类，供安卓 UI 与桌面测试共用）：
  - `Protocol.MotorDiag.decode(byte[64])`：严格校验 64 B、layout=1；**偏移 42/44 的 left/right_setpoint_rpm 按合同勘误为有符号 i16**；
    `left/right_loop_integral` 为 i32；`flags`/`flags3` 各位提供布尔访问器；长度不符或 layout 不符抛 `IllegalArgumentException`。
  - `Protocol.BuildInfo.decode(byte[16])`：严格校验 16 B、layout=1、版本串长度 0..12、可打印 ASCII；忽略 NUL 填充与保留字节；长度不符抛异常。
  - `Protocol.Status.decode(byte[])`：支持 48 B layout 2 与旧 36 B layout 1；layout 2 字段在 36 B 时按 0/不存在处理；`<36 B` 拒绝。
- 新增 `Protocol.versionFeatures(byte[])` 与 `Protocol.hasFeature(long,int)` 做功能位提取/门控（12 B 以下 VERSION 返回 0）。

### 1.3 界面与只读遥测

- **顶部版本区**：在原有 `固件 V1.5.4 · RUN · 协议 0x10` 与功能位图后增加功能名（动力/编码器/看门狗/电机诊断/构建信息）及
  `构建版本 1.5.4`（来自 `BUILD_INFO`，未来如 `1.5.4.1` 原样显示）；旧固件显示 `构建版本 --（固件未提供）`。
  `BUILD_INFO` 到达时日志打印一行 `固件构建版本 <full>（BUILD_INFO）`。
- **遥测区**（在 M1a 原有显示上增量）：
  - `指令 左 %d‰ 右 %d‰`：STATUS 偏移 4/6 的左右轮指令；
  - 原输出行保留为 `输出 左 %d‰ 右 %d‰ · 运行 %d s`（偏移 8/10）；
  - layout 2 下转速行增加 `堵转计时 %d ms`（偏移 44）；
  - layout 2 下动力/急停行增加 `编码器 就绪/未就绪`（flags2.2）与 `速度闭环 启用/关闭`（flags2.6）；
  - 原有状态、控制权、电池、舵机、K1/K2、故障名、接管/会话提示全部保留。
- **只读“电机诊断”区**：仅当 `VERSION.features` 含 bit13 时每秒查询一次 `MOTOR_DIAG`；显示
  PWM CCR（左右）、方向、STBY、保护（guard_tripped）、左右堵转/共享预算、编码器就绪、左右 RPM 有效、编码器累计、转速、
  速度闭环、目标 RPM、控制端与最近拒绝原因；日志在状态变化时打印一行摘要（不按 1 Hz 刷屏）。
- 旧固件（V1.5.3，无 bit13/14）：**不发送** `MOTOR_DIAG`/`BUILD_INFO`；版本区显示“构建版本 --（固件未提供）”，诊断区显示“当前固件不支持（需 V1.5.4+）”。
  若固件声称支持却回 `NAK`（如旧固件/异常镜像），自动停止对应查询并降级显示，不影响 ARM/操控。
- 新查询不改变控制权、ARM/DISARM/STOP、MOTION 心跳（100 ms）、STATUS 轮询（200 ms）、接管和前后台释放逻辑；
  `MOTOR_DIAG` 为只读查询，不需要也不改变 ARM 状态。`BUILD_INFO` 每个固件版本查询一次；未收到应答时 3 s 后重试
  （会话/版本变化时重置）。旧固件不置位 bit14 时完全不发。

### 1.4 保留的 M1a 启动/UI 兼容修复

- 不引用 API 29/30 类/方法：`WindowInsetsController`、`WindowInsets$Type`、`android/graphics/Insets`、
  `setDecorFitsSystemWindows`、`setStatusBarColor`、`setNavigationBarColor` 等（`dexdump` 计数均为 0）。
- 不设 Manifest 主题；`onCreate` 保留 `requestWindowFeature(Window.FEATURE_NO_TITLE)`（try/catch）；
  仅 Android 15+ 使用 API 23 已有的旧版 `WindowInsets` getter 加安全区；旧版走系统默认 fit。
- 应用标签保持 `chen_bot 遥控`；BLE 服务/特征/绑定、写入串行化、状态栏颜色与 M1a 行为均未改。

### 1.5 PE2 / PE3 提示与流程（V1.5.4 已对齐固件）

- `relaxedPolicy` 只对固件 **1.5.2/1.5.3** 生效（当年台架放宽：急停仅显示、PE3 不要求 ARM）；**V1.5.4 使用严格模式**：
  遥测显示“急停 触发（联锁）”；`NAK 7` 日志提示“需要先按车上【再使能】按钮，再 ARM”，遥测区显示
  “等待现场确认：排除硬故障并按 PE3 清除后重新 ARM”。旧 1.5.3 才走“硬故障锁存/PE3 清除”的放宽文案。
  首次构建的 APK 仍按 ≥1.5.2 放宽显示，已修正并重建（哈希见 §1.1）。
- V1.5.4 固件规则：上电/复位、硬故障、急停释放、长断链/链路恢复后需 PE3；普通 STOP 与软故障（超时/堵转/编码器）后可直接 ARM；
  PE3 在活动态被拒绝，PE2 仍打开时不能清除。App 的 ARM 流程仍由固件状态/NAK 驱动：先 ARM；若 `NAK 7`，按提示按 PE3 后再 ARM。
- 旧固件 1.5.3 仍显示旧的放宽提示（历史行为）；不要把旧提示用于 V1.5.4 固件。

## 2. 界面与操作（V1.5.4）

**顶部状态栏**：整条背景随状态变色；显示当前 BLE 阶段（未连接/扫描中/连接中/发现服务/已就绪/错误）、对端地址、TX/RX/错误计数、
固件版本/功能位/构建版本。**控件门控**：未到“已就绪”时方向键、ARM/DISARM、舵机滑块全部禁用。

**遥测区**：状态、控制权、电池、舵机、转速/堵转计时、K1/K2、指令/输出、动力/急停、编码器/速度闭环、故障名、控制权/会话提示。
**电机诊断区**：只读诊断摘要（旧固件自动降级）。

| 操作 | 效果 |
|---|---|
| 扫描设备 | 列出全部 BLE 设备（不按名字过滤），显示名称/地址/RSSI/绑定状态 |
| 点设备 / 长按 | 直连；长按可选 AUTO 连接/手动重连 |
| ↑ ↓ ← → | 按下立即发当前方向；ARM 后每 100 ms 心跳重发当前方向（300‰）；松手/取消立即归零并继续心跳 |
| ARM | 无冲突直接 ARM；PC/本地占用时弹窗“释放并接管”（先 DISARM，等 STANDBY 后自动 ARM）；`NAK 7` 时先按车上 PE3 再 ARM（首启/硬故障/急停/长断链/链路恢复） |
| DISARM / STOP | 任意端可发；固件收到即 ACK、控制任务下一拍停止并释放/清动力请求；停止心跳；V1.5.4 固件中二者同义 |
| 舵机滑块 | 500–2500 µs，松手发 `SERVO`（未 ARM 时固件 NAK not-armed） |
| PING | 链路连通性检查 |
| 自动只读查询 | 仅按 VERSION 功能位发送 `BUILD_INFO`（每版本一次，未应答 3 s 重试）与 `MOTOR_DIAG`（1 Hz）；不影响操控 |

- 离开前台（`onPause`）：若蓝牙自己拥有会话则发送 DISARM 并停轮询/心跳/诊断查询；仅监视 PC/本地时不动其他端。
- 回前台（`onResume`）：恢复 STATUS 轮询、VERSION 与（若支持）诊断查询；已释放的会话需重新 ARM，连接断开需重连。
- 同一时刻只有一个控制端；PC 占用时不会在后台抢控制。V1.5.4 固件中 `NAK 7` 表示需 PE3（首启/硬故障/急停/长断链/链路恢复），
  普通 STOP/软故障后可直接 ARM；V1.5.3 旧固件的放宽行为不适用于 V1.5.4。

## 3. BLE 兼容性（V1.4.1–M1a 成果保留）

- 扫描不做名称过滤：模块可能叫 `ATK-BLE02`、`MW579` 或只有 MAC。
- 连接后优先官方服务 `9ECADC24-…-A3B50100406E`；找不到则枚举服务/特征，按 notify + write 配对；无法唯一确定时弹窗选择。
- 写入串行化（`writeQueue` 上限 16）；GATT 状态 5/15 自动发起系统绑定（配对码 `000000`）；连接代次隔离旧回调。
- 通知订阅失败 → “仅发送”，控件保持禁用；状态读取正常说明当前 CCCD 成功。
- 会话节奏：固件 V1.5.3/V1.5.4 默认且最小 `link_timeout_ms=500 ms`；App 用 200 ms 状态轮询 + 100 ms 已 ARM 心跳；
  `MOTOR_DIAG` 仅 1 Hz 附加只读帧，不改变既有心跳/轮询节奏；策略由 `BleSessionPolicy` 与 JVM 测试锁定。

## 4. 构建与测试

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0\android
powershell -ExecutionPolicy Bypass -File .\build.ps1
# 默认输出 chen_bot_v1.5.4.apk（versionCode 13 / versionName 1.5.4）；旧 APK 不覆盖
```

流程：`aapt2 link`（写入 versionCode/versionName/targetSdk）→ `javac -encoding UTF-8` → `d8 --min-api 23` →
合并 `classes.dex` → `zipalign -p 4` → `apksigner sign/verify`。SDK 需 `build-tools 34.0.0` + `platforms/android-35`；
密钥为本地 `debug.keystore`（非发布密钥）。脚本会先清 `build/classes`、`build/dex` 临时目录，避免旧内部类残留进入 dex。

本轮已执行（2026-12-15，工作目录 `android/`）：

```powershell
# 纯 JVM 编译：协议 + 策略 + 3 个测试
javac -encoding UTF-8 -d build\javatest src\com\chenbot\remote\Protocol.java src\com\chenbot\remote\BleSessionPolicy.java `
      test\com\chenbot\remote\ProtocolVectorTest.java test\com\chenbot\remote\ProtocolV154Test.java test\com\chenbot\remote\BleSessionPolicyTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest ..\pc_host\vectors.txt
java -cp build\javatest com.chenbot.remote.ProtocolV154Test
java -cp build\javatest com.chenbot.remote.BleSessionPolicyTest
```

结果：

- `ProtocolVectorTest`：**通过**，读取共享 `pc_host/vectors.txt` **当前 7 条向量**（含 root/PC 端追加的 `0f 1234 - …` 与 `12 5678 - …`；
  本目录未改 `vectors.txt`；测试按任意行数读取，后续追加向量不需改测试）。
- `ProtocolV154Test`：**通过**（64 B `MOTOR_DIAG` 全字段/有符号 setpoint/i32/标志位、16 B `BUILD_INFO`（`1.5.4`/`1.5.4.1`/12 字符/空串/填充忽略）、
  错误长度/layout/非 ASCII 拒绝、功能位 0x2000/0x4000 与 V1.5.3/V1.5.4 门控、STATUS 36 B/48 B（偏移 4/6、44、46、36/38）、新旧命令 ID 与 0x0F/0x12 帧编解码）。
- `BleSessionPolicyTest`：**通过**（500 ms 窗口、200 ms 轮询、100 ms 心跳、owner 判定）。
- `build.ps1`：**成功**（仅 javac 旧 `WindowInsets` getter 的 deprecated 提示，无错误）；`apksigner verify` 通过（v1/v2/v3），
  证书 SHA-256 与 M1a 相同。
- `aapt2 dump badging/xmltree`：`package=com.chenbot.remote`、`versionCode=13`、`versionName=1.5.4`、`minSdk=23`、`targetSdk=35`、
  `application label='chen_bot 遥控'`、`launchable-activity=com.chenbot.remote.MainActivity`；Manifest 无 `theme`。
- `dexdump`（从新 APK 提取 `classes.dex`）：`WindowInsetsController`、`WindowInsets$Type`、`android/graphics/Insets`、
  `setDecorFitsSystemWindows`、`setStatusBarColor`、`setNavigationBarColor`、`WindowInsetsAnimation` 引用数均为 **0**；
  `getSystemWindowInsetTop=1`、`requestWindowFeature=1`；`Protocol$MotorDiag`/`Protocol$BuildInfo`/`Protocol$Status` 已进入 dex。
- 旧 APK 未动：`chen_bot_v1.5.3.apk` SHA-256 `48EEDA09AC1A3DAEA98996AEF29C0FD58559CAE80B808E4F9372B53BBE986681`、
  `chen_bot_v1.5.3m1a.apk` SHA-256 `B1C23512FDD32EBDFBE1E9963163463A1140210CD59E16971AC5B30814E1631C` 与改动前一致。
- **UI 联锁提示重建**：首次构建（`8BED7F98…DA6B`）仍按“≥1.5.2 放宽”显示“急停不拦截/无需 PE3”，与 V1.5.4 固件矛盾；
  已改为仅 1.5.2/1.5.3 使用 `relaxedPolicy`，V1.5.4 显示“急停 触发（联锁）”并重建。当前 APK 哈希
  `5E7C75911650FDDBBFF8ADCCEB3CA9FF4B5A89FC0D39288BDF6BEB446AF4F7DC`（37,267 B）；JVM 测试（7 向量/V154/BLE）仍全部通过。
  PC 同类修正后 72 项测试通过。
- **未执行真机启动/BLE/UI/新诊断显示测试**（本机无 adb/设备）；需负责人安装 `chen_bot_v1.5.4.apk` 复测，
  并对照 [`../docs/ANDROID.md`](../docs/ANDROID.md) §6 的排障/复测提示。

## 5. 排障

| 现象 | 先查 |
|---|---|
| 点开 App 即退出 | 确认装的是 V1.5.4（code 13）或 M1a（code 12），不是已撤回的 M1（code 11）；仍闪退请提供手机型号/Android 版本/logcat |
| 顶部被遮挡/仍有标题条 | 是否装了旧 1.5.3/10；新包应为 `chen_bot 遥控`、版本 1.5.4/13；仍异常请提供截图/机型/系统版本 |
| 版本区显示“构建版本 --（固件未提供）”、诊断区“当前固件不支持” | 固件是 V1.5.3 或未含 bit13/14；属预期降级，不影响 ARM/操控；需 V1.5.4 固件才有电机诊断/构建版本 |
| 能看到电机诊断但没有数据 | 确认固件 V1.5.4 `VERSION` 的 `features` bit13=1（预期 `0x007F37`）；看日志是否有 `NAK MOTOR_DIAG` 或异常载荷提示 |
| 遥测显示“急停 触发（联锁）”，ARM 被拒 | V1.5.4 PE2 联锁生效：旋出急停（PE2 闭合）→ 按 PE3 → ARM；不要短接绕过 |
| 首启/硬故障后 ARM 报 `NAK 7` | 正常：先排除故障/确认 PE2 闭合，再按车上 PE3，然后 ARM；普通 STOP/软故障（超时/堵转/编码器）后不需要 PE3 |
| 不能 ARM/操控 | 看遥测控制权：PC/LOCAL 占用时按 ARM 选择“释放并接管”，或先 DISARM；普通 ARM 成功后才可 MOTION/SERVO；NAK 5=未 ARM、6=状态/占用、7=需 PE3 |
| 仍见 `NAK 7`（普通 STOP 之后） | 实际可能是硬故障/急停/长断链/链路恢复，或板上仍是旧固件；看故障/状态与版本，按 [`../docs/DEBUG_GUIDE.md`](../docs/DEBUG_GUIDE.md) §5.1 处理 |
| PC 日志仍闪断 | 确认 App 在前台；应持续 200 ms 状态 + 100 ms 心跳；切后台后 BLE link 变化是预期；V1.5.4 的 1 Hz MOTOR_DIAG 不替代心跳 |
| 扫描不到/连上就断/卡发现服务 | 系统蓝牙/权限；模块 AT 模式；系统“忘记设备”后重连；长按选手动通道 |
| 安装失败 | 新包与旧包同 debug 签名，可直接覆盖 versionCode 10/12；不同签名需先卸载旧包 |

## 6. 回滚与 M1 / M1a 历史（冻结）

- 安卓回滚：覆盖安装 `android/chen_bot_v1.5.3m1a.apk`（1.5.3M1a / code 12，冻结 BLE/舵机版）或 `android/chen_bot_v1.5.3.apk`（1.5.3 / code 10）。
  回滚到 M1a 时若板上仍是 V1.5.4 固件，协议/操控基本兼容，但旧 App 的 PE2/PE3 提示仍按放宽策略显示，**不可据此理解 V1.5.4 安全行为**；
  完整回滚到冻结组合应同时重新烧 `chen_bot_v1.5.3.hex`（旧 HEX 保留）。
- V1.5.4 App + V1.5.3 固件：按功能位门控设计，新查询自动关闭，基本监测/控制可用；但该组合**未真机复测**，且 PE2/PE3 按 V1.5.3 台架行为。
- 旧 APK 均保留未覆盖；冻结 tag/旧产物/旧图不移动、不覆盖；V1.5.4 未合并 `main`，合并前需完成硬件阻断、PE2/PE3 现场、
  舵机回归、PC/Android 真机与台架门禁。
- **M1/M1a 历史（V1.5.3M1a 冻结前）**：2026-12-14 反馈安卓 BLE 只能读状态/不能稳定操控、PC 日志“蓝牙已连接/未连接”循环、
  顶部被系统条遮挡。根因：旧 App 500 ms 轮询恰在固件 500 ms 链路监督边界且无 ARM 后心跳；单 owner 只报 NAK 6 无接管入口；
  `onPause` 无 `onResume` 恢复；Manifest 无 NoActionBar、标签乱码、targetSdk 35 边到边；M1（code 11）又引入 API 29/30 类引用
  与主题覆盖，真机点开即退出。M1a（code 12）改 200 ms 轮询 + 100 ms 心跳、控制权提示/释放并接管、生命周期修复、
  恢复默认主题 + `requestWindowFeature`、仅 Android 15+ 用旧 `WindowInsets` getter 加安全区并移除 API 29/30 引用；
  原 APK 保留、同 debug 签名。M1a 构建/5 向量/策略测试通过，真机启动/BLE/布局由负责人复测并用于舵机冻结（无独立日志）。
- 冻结组合：固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a（code 12）；tag `servo-release-20261215` → `0949ca7`（文档提交 `6511747`）。

相关：[`../docs/ANDROID.md`](../docs/ANDROID.md)、[`../docs/PROTOCOL.md`](../docs/PROTOCOL.md)、
[`../docs/TEST_REPORT.md`](../docs/TEST_REPORT.md) §10、[`../docs/V1.5.4_MOTOR_AUDIT.md`](../docs/V1.5.4_MOTOR_AUDIT.md)、
[`../docs/CURRENT_STATE.md`](../docs/CURRENT_STATE.md)。
