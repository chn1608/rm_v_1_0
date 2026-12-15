# 安卓遥控 V1.5.4 维护（基于 V1.5.3M1a 兼容基线；M1/M1a 历史保留）

源码：`android/src/com/chenbot/remote/`（`MainActivity`、`BleLink`、`Protocol`、`BleSessionPolicy`）
测试：`android/test/com/chenbot/remote/`（`ProtocolVectorTest`、`ProtocolV154Test`、`BleSessionPolicyTest`）
产物与身份：

| 版本 | 文件 | versionName / code | 状态 |
|---|---|---|---|
| 成功基线（保留） | `android/chen_bot_v1.5.3.apk` | 1.5.3 / 10 | 不改；可回退安装 |
| M1 维护（已撤回） | —（历史 tag `v1.5.3m1-candidate2`） | 1.5.3M1 / 11 | 真机点开即退出；已由 M1a 替换，不再分发 |
| M1a 冻结基线（保留） | `android/chen_bot_v1.5.3m1a.apk` | 1.5.3M1a / 12 | 不改；BLE 控制/舵机冻结版，可回退 |
| **V1.5.4 新增** | `android/chen_bot_v1.5.4.apk` | **1.5.4 / 13** | 2026-12-15；只读诊断/版本遥测 + PE3/联锁提示修正；同 debug 签名 |
| 固件 | `chen_bot_v1_0/MDK-ARM/chen_bot_v1.5.4.hex` | 1.5.4 / RUN | 新文件，不覆盖 `chen_bot_v1.5.3.hex` |

> **V1.5.4 改动**：在 M1a 已验证的 BLE 保持会话/接管/生命周期与启动兼容性上，增加只读 `MOTOR_DIAG`、`BUILD_INFO` 查询和对应遥测；
> `STATUS` 增加指令/堵转/编码器/速度闭环显示；**仅当 `VERSION.features` 置位 bit13/bit14 才发送新查询**，旧固件自动降级。
> 旧 `chen_bot_v1.5.3.apk`、`chen_bot_v1.5.3m1a.apk` 均未覆盖；新包同 debug 证书，可直接覆盖安装。
> **未在真机上验证启动、BLE、布局或新诊断显示**（本机无 adb/设备）；不得把 JVM/构建检查当作真机结果。

> **冻结记录（2026-12-15）**：tag `servo-release-20261215` → 源码 `0949ca7`（冻结文档提交 `6511747`，`main`/`maintenance/v1.5.3m1`）；
> 冻结组合为固件 1.5.3 + PC V1.5.3M1 + Android 1.5.3M1a（code 12）。负责人报告 M1a 可用于 BLE 远程舵机控制，无独立手机日志；
> 冻结只针对舵机功能，不外推为整车/电机验收。V1.5.4 未合并 `main`。

## 1. V1.5.4 改动

### 1.1 版本与产物

- `AndroidManifest.xml`：`versionCode="13"`、`versionName="1.5.4"`；应用标签仍为 `chen_bot 遥控`，**未加 Manifest 主题**；minSdk 23 / targetSdk 35。
- `MainActivity.APP_VERSION = "V1.5.4"`；启动日志 `安卓 App V1.5.4（BLE 保持会话 + 边到边适配 + 只读诊断）`。
- `build.ps1` 默认 `-VersionCode 13 -VersionName 1.5.4 -Out "chen_bot_v1.5.4.apk"`；脚本以 UTF-8 BOM 保存（PowerShell 5.1 中文兼容），
  构建前清理 `build/classes`、`build/dex`，避免旧内部类残留。
- APK：`android/chen_bot_v1.5.4.apk`，**37,267 B**，SHA-256
  `5E7C75911650FDDBBFF8ADCCEB3CA9FF4B5A89FC0D39288BDF6BEB446AF4F7DC`（重建版，含 V1.5.4 UI 联锁提示修正；旧 `8BED…` 已作废）。
- 签名证书 SHA-256：`4a22a956c9bd746090ddb2d437730129f3559037d55112f138cd5fc1e9989c3a`（与 M1a/1.5.3 相同，`CN=chen_bot debug`）。
- 旧 APK 未动：`chen_bot_v1.5.3.apk`（29,075 B，SHA `48EEDA09…BE986681`）、`chen_bot_v1.5.3m1a.apk`（33,171 B，SHA `B1C23512…14E1631C`）。

### 1.2 协议（`Protocol.java`）

- 保留 `VERSION=0x10`、STATUS 48 B（layout 2，兼容 36 B layout 1）、12 B `VERSION_REPLY` 与全部旧命令/应答 ID。
- 新增命令/应答：`MSG_MOTOR_DIAG=0x0F` / `MSG_MOTOR_DIAG_REPLY=0x8F`、`MSG_BUILD_INFO=0x12` / `MSG_BUILD_INFO_REPLY=0x92`；空请求、内联回包。
- 新增功能位：`FEATURE_MOTOR_DIAG=0x2000`（bit13）、`FEATURE_BUILD_INFO=0x4000`（bit14）；V1.5.4 RUN 预期 `0x007F37`，V1.5.3 为 `0x001F37`。
- 新增纯 JVM 解码器（供 UI 与桌面测试共用）：
  - `Protocol.MotorDiag.decode(byte[64])`：严格 64 B、layout=1；偏移 42/44 setpoint 为**有符号 i16**（合同勘误）；i32 积分/累计；
    flags/flags3 访问器；长度/layout 不符抛异常。
  - `Protocol.BuildInfo.decode(byte[16])`：严格 16 B、layout=1、长度 0..12、可打印 ASCII；忽略 NUL 填充；`1.5.4`、`1.5.4.1` 等原样返回。
  - `Protocol.Status.decode(byte[])`：48 B layout 2 与旧 36 B layout 1；`<36 B` 拒绝；layout 2 字段在 36 B 时按不存在/0 处理。
- `Protocol.versionFeatures(byte[])` 与 `hasFeature(long,int)` 提取/门控功能位（<12 B 的旧 VERSION 返回 0）。
- 布局字段定义与主机/固件一致，详见 [`PROTOCOL.md`](PROTOCOL.md) §14。

### 1.3 界面与只读遥测

- **顶部版本区**：`固件 V1.5.4 · RUN · 协议 0x10`、功能位与功能名（动力/编码器/看门狗/电机诊断/构建信息），以及
  `构建版本 1.5.4`（来自 `BUILD_INFO`；未来 `1.5.4.1` 原样显示）；旧固件显示 `构建版本 --（固件未提供）`。
  `BUILD_INFO` 到达时日志打印 `固件构建版本 <full>（BUILD_INFO）`。
- **遥测区**（在 M1a 基础上增量）：
  - `指令 左 %d‰ 右 %d‰`（STATUS 4/6）；`输出 左 %d‰ 右 %d‰ · 运行 %d s`（8/10）；
  - layout 2 下转速行增加 `堵转计时 %d ms`（44）；K1/K2 后电压仍显示“未装配（V3.2 C01）”；
  - 动力/急停行增加 `编码器 就绪/未就绪`（flags2.2）与 `速度闭环 启用/关闭`（flags2.6）；
  - 原有状态、控制权、电池、舵机、K1/K2、故障名、接管/会话提示保留。
- **只读“电机诊断”区**：bit13 时 1 Hz 查询 `MOTOR_DIAG`；显示控制端/最近拒绝、PWM CCR、方向、STBY、保护（guard_tripped）、
  左右堵转/共享预算、编码器就绪、RPM 有效、累计计数、转速、速度闭环、目标 RPM；日志仅在状态签名变化时打印一行摘要，不按 1 Hz 刷屏。
- **旧固件（V1.5.3 无 bit13/14）**：**不发送** `MOTOR_DIAG`/`BUILD_INFO`；版本区显示“固件未提供”，诊断区显示
  “当前固件不支持（需 V1.5.4+）”。若固件声称支持却回 `NAK`（异常/旧镜像），自动停止对应查询并降级，不影响 ARM/操控。
- 新查询不改变控制权、ARM/DISARM/STOP、100 ms 心跳、200 ms STATUS 轮询、接管与前后台释放逻辑；`MOTOR_DIAG` 只读，不需要也不改变 ARM。
  `BUILD_INFO` 每固件版本查询一次；未收到应答时 3 s 重试（会话/版本变化时重置）。

### 1.4 PE2 / PE3 提示（已与固件对齐）

- `relaxedPolicy` 仅对固件 **1.5.2/1.5.3** 为真（当年为台架放宽：PE2 仅显示、PE3 不要求 ARM）；**V1.5.4 为严格模式**：
  遥测显示“急停 触发（联锁）”；`NAK 7` 日志提示“需要先按车上【再使能】按钮，再 ARM”，遥测区显示
  “等待现场确认：排除硬故障并按 PE3 清除后重新 ARM”。旧 1.5.3 才走“硬故障锁存/PE3 清除”的放宽文案。
- V1.5.4 固件规则：上电/复位、硬故障、急停释放、长断链/链路恢复后需 PE3；普通 STOP 与软故障（超时/堵转/编码器）后可直接 ARM；
  PE3 在活动态被拒绝，PE2 打开时不能清除。App 的 ARM 流程仍由固件状态/NAK 驱动：先 ARM；若 `NAK 7`，按提示按 PE3 后再 ARM。
- 旧固件 1.5.3 仍显示旧放宽提示（历史行为）；不要把旧提示用于 V1.5.4 固件。

### 1.5 保留的 M1a 启动/UI 兼容修复

- 不引用 API 29/30 类/方法：`WindowInsetsController`、`WindowInsets$Type`、`android/graphics/Insets`、`setDecorFitsSystemWindows`、
  `setStatusBarColor`、`setNavigationBarColor`、`WindowInsetsAnimation` 等（新 APK `dexdump` 计数均为 0）。
- 不设 Manifest 主题；`onCreate` 保留 `requestWindowFeature(FEATURE_NO_TITLE)`（try/catch）；仅 Android 15+ 使用 API 23 已有的旧版
  `WindowInsets` getter 加安全区；旧版走系统默认 fit。应用标签保持 `chen_bot 遥控`。
- BLE 服务/特征/绑定、写入串行化、状态栏颜色与 M1a 行为未改。

## 2. 界面与操作（V1.5.4）

**顶部状态栏**：整条背景随状态变色；显示 BLE 阶段（未连接/扫描中/连接中/发现服务/已就绪/错误）、对端地址、TX/RX/错误计数、
固件版本/功能位/构建版本。**控件门控**：未到“已就绪”时方向键、ARM/DISARM、舵机滑块全部禁用。
**遥测区**：状态、控制权、电池、舵机、转速/堵转计时、K1/K2、指令/输出、动力/急停、编码器/速度闭环、故障名、控制权/会话提示。
**电机诊断区**：只读诊断摘要（旧固件自动降级）。

| 操作 | 效果 |
|---|---|
| 扫描设备 | 列出全部 BLE 设备（不按名字过滤），显示名称/地址/RSSI/绑定状态 |
| 点设备 / 长按 | 直连；长按可选 AUTO 连接/手动重连 |
| ↑ ↓ ← → | 按下立即发当前方向；ARM 后每 100 ms 心跳重发当前方向（300‰）；松手/取消立即归零并继续心跳 |
| ARM | 无冲突直接 ARM；PC/本地占用时弹窗“释放并接管”（先 DISARM，等 STANDBY 后自动 ARM）；`NAK 7` 提示先按 PE3 |
| DISARM / STOP | 任意端可发；固件收到即 ACK、控制任务下一拍停止并释放/清动力请求；停止心跳；V1.5.4 固件中二者同义 |
| 舵机滑块 | 500–2500 µs，松手发 `SERVO`；未 ARM 会 `NAK 5` |
| PING | 链路连通性检查 |
| 自动只读查询 | 仅按 VERSION 功能位发送 `BUILD_INFO`（每版本一次）与 `MOTOR_DIAG`（1 Hz）；不影响操控 |

- 离开前台（`onPause`）：若蓝牙自己拥有会话则发送 DISARM 并停轮询/心跳/诊断查询；仅监视 PC/本地时不动其他端。回前台恢复轮询/VERSION/诊断查询；
  已释放的会话需重新 ARM，连接断开需重连。
- 同一时刻只有一个控制端；PC 占用时不会后台抢控制；NAK 5/6/7 按提示处理（未 ARM/状态或占用/需 PE3）。

## 3. BLE 兼容性（V1.4.1、M1a 成果保留）

- 扫描不做名称过滤：模块可能叫 `ATK-BLE02`、`MW579` 或只有 MAC。
- 优先官方服务 `9ECADC24-…-A3B50100406E`；找不到则枚举服务/特征，按 notify + write 配对；无法唯一确定时弹窗选择。
- 写入串行化（`writeQueue` 上限 16）；GATT 状态 5/15 自动发起系统绑定（配对码 `000000`）；连接代次隔离旧回调；通知订阅失败 →“仅发送”，控件禁用。
- 会话节奏：固件 V1.5.3/V1.5.4 默认且最小 `link_timeout_ms=500 ms`；App 用 **200 ms 状态轮询 + 100 ms 已 ARM 心跳**；
  V1.5.4 的 `MOTOR_DIAG` 仅 1 Hz 只读附加，不改变既有心跳/轮询节奏；策略由 `BleSessionPolicy` 与 JVM 测试锁定。
- 链路监督按“最近有效应用帧”；LINK/STA 引脚只是诊断（HEALTH）。

## 4. 构建与测试

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0\android
powershell -ExecutionPolicy Bypass -File .\build.ps1
# 默认输出 chen_bot_v1.5.4.apk（versionCode 13 / versionName 1.5.4）；旧 APK 不覆盖

# 纯 JVM：协议 + 策略 + 3 个测试
javac -encoding UTF-8 -d build\javatest src\com\chenbot\remote\Protocol.java src\com\chenbot\remote\BleSessionPolicy.java `
      test\com\chenbot\remote\ProtocolVectorTest.java test\com\chenbot\remote\ProtocolV154Test.java test\com\chenbot\remote\BleSessionPolicyTest.java
java -cp build\javatest com.chenbot.remote.ProtocolVectorTest ..\pc_host\vectors.txt
java -cp build\javatest com.chenbot.remote.ProtocolV154Test
java -cp build\javatest com.chenbot.remote.BleSessionPolicyTest
```

流程：`aapt2 link`（写入 versionCode/versionName/targetSdk）→ `javac -encoding UTF-8` → `d8 --min-api 23` → 合并 `classes.dex` →
`zipalign -p 4` → `apksigner sign/verify`。SDK 需 `build-tools 34.0.0` + `platforms/android-35`；密钥为本地 `debug.keystore`（非发布密钥）。

**本轮已执行（2026-12-15，工作目录 `android/`）**

- `ProtocolVectorTest`：**通过**，读取共享 `pc_host/vectors.txt` **7 条向量**（旧 5 条 + `0f 1234 -` / `12 5678 -`；测试按任意行数读取）。
- `ProtocolV154Test`：**通过**（命令 ID/功能位门控；64 B `MOTOR_DIAG` 全字段/有符号 setpoint/i32/标志；16 B `BUILD_INFO`
  含 `1.5.4`/`1.5.4.1`/12 字符/空串/填充忽略/非法长度/非 ASCII；36 B/48 B STATUS；新旧命令帧编解码）。
- `BleSessionPolicyTest`：**通过**（500 ms 窗口、200 ms 轮询、100 ms 心跳、owner 判定）。
- `build.ps1`：**成功**（仅旧 `WindowInsets` getter 的 deprecated 提示）；`apksigner verify` 通过（v1/v2/v3），证书与 M1a 相同。
- `aapt2 dump badging/xmltree`：`com.chenbot.remote`、`versionCode=13`、`versionName=1.5.4`、`minSdk=23`、`targetSdk=35`、
  label `chen_bot 遥控`、launchable `com.chenbot.remote.MainActivity`、Manifest 无 `theme`。
- `dexdump`（新 APK）：`WindowInsetsController`/`WindowInsets$Type`/`android/graphics/Insets`/`setDecorFitsSystemWindows`/
  `setStatusBarColor`/`setNavigationBarColor`/`WindowInsetsAnimation` 引用数均为 **0**；`getSystemWindowInsetTop`/`requestWindowFeature` 存在；
  `Protocol$MotorDiag`/`Protocol$BuildInfo`/`Protocol$Status` 已进入 dex。
- 重建说明：首次 APK（`8BED…`）仍按“≥1.5.2 放宽”显示，与 V1.5.4 PE2/PE3 矛盾；已修正 `relaxedPolicy` 仅对 1.5.2/1.5.3 生效并重建，
  当前哈希 `5E7C…F7DC`；PC 同类修正后 72 项测试通过。
- 旧 APK 未动：`chen_bot_v1.5.3.apk`、`chen_bot_v1.5.3m1a.apk` 哈希与改动前一致。
- **未执行真机启动/BLE/UI/诊断显示测试**：本机无 adb/设备；需负责人安装 `chen_bot_v1.5.4.apk` 复测（排障见 §6），
  若闪退/遮挡请提供机型、Android 版本、截图/`adb logcat -d -s AndroidRuntime:E`。

## 5. M1 / M1a 历史与保留修复（冻结）

> 以下为 V1.5.3M1a 冻结前的问题/修复记录；V1.5.4 保留这些修复，但**不重做旧版结论**。

- **2026-12-14 反馈**：PC M1 正常、延迟下降；但安卓 BLE 只能读状态、无法稳定操控，PC 日志反复“蓝牙已连接/未连接”，
  安卓顶部被系统条遮挡。M1（code 11）首次修复又引入 API 29/30 引用与 Manifest 主题覆盖，负责人真机点开即退出。
- **根因**：(1) 固件按 500 ms 有效帧监督 BLE，旧 App 恰好 500 ms 轮询且无 ARM 后心跳，轮询稍晚即降级/失会话；
  (2) 单 owner 下只报 `NAK 6`、无“释放并接管”；(3) 旧 `onPause` 只发 `(0,0)` 清定时器、无 `onResume` 恢复，后台会触发 10 s 断链；
  (4) Manifest 无 NoActionBar、标签乱码、targetSdk 35 边到边遮挡；(5) M1 code 11 启动闪退。
- **M1a 修复（保留到 V1.5.4）**：200 ms 轮询 + ARM 后 100 ms 心跳；ACK/NAK 带命令名、`0x88` 静默；控制权提示与“释放并接管”；
  `onPause` 仅释放蓝牙自己拥有的会话、`onResume` 恢复；保持亮屏；恢复默认主题 + `requestWindowFeature` 去旧标题条、修标签；
  仅 Android 15+ 用旧 `WindowInsets` getter 加安全区；移除全部 API 29/30 引用。
- **M1a 结果**：构建/5 向量/策略测试通过；APK `chen_bot_v1.5.3m1a.apk`（33,171 B，code 12，SHA `B1C235…E1631C`）；
  真机启动/BLE/布局由负责人复测并报告用于舵机冻结；独立日志未提供。M1 code 11 已撤回，不再分发。

## 6. 排障

| 现象 | 先查 |
|---|---|
| 点开 App 即退出 | 确认是 V1.5.4（code 13）或 M1a（code 12），不是已撤回的 M1（code 11）；仍闪退请提供机型/Android 版本/logcat |
| 顶部被遮挡/仍有标题条 | 是否装旧 1.5.3/10；新包应显示 `chen_bot 遥控`、1.5.4/13、无 Manifest 主题；仍异常记录机型/版本/截图 |
| 版本区显示“构建版本 --（固件未提供）”、诊断区“当前固件不支持” | 固件是 1.5.3 或未含 bit13/14；属预期降级，不影响 ARM/操控；需 V1.5.4 固件才有诊断/构建版本 |
| 能看到电机诊断但没有数据 | 确认 `VERSION.features` bit13=1（V1.5.4 预期 `0x007F37`）；看日志是否有 `NAK MOTOR_DIAG` 或异常载荷提示 |
| 顶部显示“急停 触发（联锁）”，ARM 被拒 | V1.5.4 PE2 联锁：旋出急停（PE2 闭合）→ 按 PE3 → ARM；不要短接绕过 |
| 首启/硬故障后 ARM 报 `NAK 7` | 正常：先排除故障，再按车上 PE3，然后 ARM；普通 STOP/软故障后不需要 PE3 |
| 不能 ARM/操控 | 看遥测控制权：PC/LOCAL 占用时按 ARM 选择“释放并接管”，或先 DISARM；普通 ARM 成功后才可 MOTION/SERVO；NAK 5/6/7 见日志 |
| PC 日志仍闪断 | 确认 App 在前台；应持续 200 ms 状态 + 100 ms 心跳；切后台后 BLE link 变化是预期；V1.5.4 另有 1 Hz 只读查询（不替代心跳） |
| 扫描不到/连上就断/卡发现服务 | 系统蓝牙/权限；模块 AT 模式；系统“忘记设备”后重连；长按选手动通道 |
| 安装失败 | 新包与旧包同 debug 签名，可直接覆盖 code 10/12；不同签名需先卸载旧包 |
| 旧版 `chen_bot 閬ユ帶` 标签 | 旧 APK 乱码标签；安装新包后应为 `chen_bot 遥控` |

## 7. 回滚

- 安卓回滚：覆盖安装 `android/chen_bot_v1.5.3m1a.apk`（1.5.3M1a / code 12，冻结 BLE/舵机版）或 `android/chen_bot_v1.5.3.apk`（1.5.3 / code 10）。
  若回滚到 M1a 而板上仍是 V1.5.4 固件，旧 App 仍会按放宽策略显示“急停不拦截/无需 PE3”，**不可作为 V1.5.4 固件的安全提示**；
  完整回滚到冻结组合应同时重新烧 `chen_bot_v1.5.3.hex`。
- V1.5.4 App 与 V1.5.3 固件协议兼容（新查询自动关闭），但该组合未真机复测；PE2/PE3 按旧固件台架策略。
- 旧 APK 均保留未覆盖；冻结 tag/旧产物/旧图不移动；V1.5.4 未合并 `main`，合并前需负责人确认硬件阻断、PE2/PE3 现场、舵机回归与真机门禁。

相关：[`../README.md`](../README.md)、[`PROTOCOL.md`](PROTOCOL.md)、[`PC_HOST.md`](PC_HOST.md)、
[`TEST_REPORT.md`](TEST_REPORT.md) §10、[`V1.5.4_MOTOR_AUDIT.md`](V1.5.4_MOTOR_AUDIT.md)、[`CURRENT_STATE.md`](CURRENT_STATE.md)
