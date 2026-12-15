# 独立只读审查入口（Codex / 人工复核）

用途：供 Codex 或其他审查者在不修改代码、不操作硬件的前提下复核 V1.5.4.2 恢复候选。  
**Codex 不直接改代码；本文件只给入口、冻结 SHA、关键 diff、风险与复现命令。** 真实烧录/上电/ARM 仍只能由负责人执行。

## 1. 需要审查的提交与范围

| 项目 | Git/SHA |
|---|---|
| 成功基线（冻结源码） | `0949ca7658762f6aac0b690fa0044cd579b51ecf`（`servo-release-20261215`） |
| 故障版本 | `c4d1c522c666163219fe57c288743977ff7df81c`（`motor/v1.5.4`） |
| 恢复分支 | `motor/v1.5.4.2-recovery` |
| 本轮提交 | `7121b0d`（固件/测试/HEX/map）、`d3c0351`（PC/Android/APK）、`fc10dd6`（文档）、本清单/归档提交见 `git log` |
| 对比起点 | `git diff 0949ca7..motor/v1.5.4.2-recovery`（**不要只看 V1.5.4→V1.5.4.2**；本分支从冻结版重建） |
| 对照故障版 | `git diff c4d1c52..motor/v1.5.4.2-recovery` |

关键文件/差异入口：

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0
git log --oneline --decorate --graph -12
git diff --stat 0949ca7..motor/v1.5.4.2-recovery
git diff 0949ca7..motor/v1.5.4.2-recovery -- chen_bot_v_1_0/Firmware/Control/safety.c `
    chen_bot_v_1_0/Firmware/Control/safety.h chen_bot_v_1_0/Firmware/Control/power_monitor.c `
    chen_bot_v_1_0/Firmware/APP/app.c chen_bot_v_1_0/Firmware/Service/param_store.c `
    chen_bot_v_1_0/Firmware/BSP/board.c chen_bot_v_1_0/Firmware/main.c
git diff 0949ca7..motor/v1.5.4.2-recovery -- docs/INCIDENT_V1.5.4_REGRESSION.md `
    docs/V1.5.4.2_RECOVERY_OPERATIONS.md docs/PROTOCOL.md
```

## 2. 必查问题（建议按顺序）

1. **安全状态机**：PE2 实时 ESTOP 与释放自动 STANDBY 是否可能绕过硬件急停/自动 ARM？PE3 是否仍能清真实硬故障但不成为上电/STOP/电压恢复的冗余前提？电源失效是否 fail-closed？  
2. **电压/ADC**：启动 500 ms 等待、20 ms 无效宽限、100 ms 稳定恢复是否会把严重欠压/过压掩盖？是否在任何失败路径发布假有效/假 0 V？ADC 双 rank/OVR/EOS/超时处理是否与 HAL/RM 一致？  
3. **NVM**：v3 扫描是否真的不擦除/不压缩/不应用 legacy v2？满/脏槽是否可安全只读？名义校准是否被正确强制？save 在满/失败时是否不破坏唯一记录？  
4. **故障域**：电机局部故障是否只停电机/底盘，不撤健康舵机？STOP/ARM 是否清局部锁存？PE2/电源/断链/看门狗/设备仍全局？  
5. **输出仲裁**：所有故障更新之后才计算最终 permit？STBY 先低、命令再清零？电源关断 K1→K2 顺序是否保持？  
6. **启动/异常**：PWM 失败是否不再全机 panic？`board_panic` park 是否仍可能因 IWDG/无界等待掩盖真实故障？  
7. **协议/主机**：SYS_DIAG 布局与固件 `snapshot_encode_sys_diag()` 是否逐偏移一致？bit15 门控？旧固件降级？PC/Android 策略提示是否与真实固件分支一致？  
8. **测试可信度**：fake BSP 是否错误替代真实关键行为（电源时序、MOTOR/PE2/ADC 有效性）？测试是否只证明主机状态、没有伪装实物？  
9. **现场边界**：是否仍明确“电池/电源/ADC/SWD/舵机/电机未验证”？是否保留硬件急停/停止/断链/限幅/看门狗？  
10. **交付一致性**：HEX/PC/APK/文档/恢复包哈希与清单是否一致；旧成功归档/tag 是否未动。

## 3. 已知未闭合风险（审查重点）

- H04/H05/H10/H11：真实电池/电源/ADC raw 下降原因没有独立测量；PC/LCD 同源不能证明真实电压。  
- H07：真实 HardFault/IWDG、任务/MSP 高水位、ST-Link/NRST 未测；`board_panic_park` 的看门狗喂狗只限显式 park，仍需评审是否可接受。  
- H08：PB4/PB5/PB6/PB7、PC13–15、编码器输出类型/掉电、TB6612 端子顺序等硬件阻断未关闭。  
- 真实 PE2/PE3 接触/极性/消抖、K1/K2 触点/线圈、舵机/电机动作、带载/温升/30 min、Android 真机未验。  
- `board_analog_refresh` 的 EOS/OVR 判定依赖 STM32H7 HAL/RM，需以真实硬件/示波器验证；主机 fake 只证明逻辑。  
- `param_store_load` 只读扫描 1024 槽的启动时间未在真实板测量。  
- PC 新 SYS_DIAG 显示为日志/一行文本，未做真机长跑；Android 新 TextView 未真机布局验证。

## 4. 复现命令（只读/主机）

```powershell
cd C:\Users\33515\Desktop\rm_v_1_0\chen_bot_v_1_0
python Tools\build.py host
python Tools\build.py arm --profile all
cd ..\pc_host
python -m unittest test_protocol test_vectors test_gui_rx test_m1_receive
cd ..\android
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

以上会生成本机构建产物、不接触真实串口/板卡，但 `build.ps1` 会重建 APK；审查前如需保持归档哈希，请先复制/记录。  
现场人工步骤见 `V1.5.4.2_RECOVERY_OPERATIONS.md`；本轮不接受“通过主机测试即实物通过”的结论。

## 5. 审查输出建议

- 逐项标记：通过 / 有保留 / 阻断；给出文件与行号。  
- 区分“软件已闭合”“仍需现场测量”“不能由软件证明”。  
- 不得要求负责人进行故意过放、短路、堵转、绕过急停、擦除现场 Flash 或修改 RDP 的验证。
