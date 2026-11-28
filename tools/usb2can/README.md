> **当前进度（2026-11-28）**：工程状态以 `chen_bot_v_1_0/docs/CURRENT_STATE.md` 为准。
> 本文若与它冲突（引脚、构建统计、链路状态），以 CURRENT_STATE 为准。

# 达妙 USB2CAN 官方上位机与资料

来源：`gitee.com/kit-miao/damiao` → 子模块 `模块/通信模块/USB2CAN`
（实际仓库 `gitee.com/kit-miao/usb-2-can`，本地完整克隆在
`tools/usb2canfd/usb2can-old`）。

> 为什么直接 clone 父仓库只有空文件夹：`damiao` 里这些目录是 **git submodule**，
> 需要 `git clone --recurse-submodules <url>`，或像本目录这样单独克隆子模块仓库。

## 文件

| 文件 | 大小 | 说明 |
|---|---|---|
| `USB2CAN_2.0.0.3.exe` | 2.1 MB | 官方 USB2CAN 上位机（x86，产品名 `dmBot Ac Tools`，未签名） |
| `DM调试工具 v.1.8.0.1.exe` | 8.6 MB | 达妙统一调试工具（x64，可配适配器波特率/工作模式） |
| `USB转CAN软件使用教程.pdf` | 4.9 MB | 官方图文教程 |
| `DM调试工具用户手册.pdf` | 3.5 MB | 统一调试工具手册 |
| `USB 转CAN 帧格式.xlsx` | 17 KB | 官方串口协议表（30 字节发送帧 / 16 字节接收帧） |
| `USB 转CAN 帧格式V2.0.pdf` | 101 KB | 协议说明 V2.0 |

校验（本地实测）：

```
USB2CAN_2.0.0.3.exe       2102272 bytes  SHA256 C786E2E6D7DBCA98…  NotSigned
DM调试工具 v.1.8.0.1.exe  8639933 bytes  SHA256 4EE4EBCCCC66F528…  NotSigned
```

两个 exe 均未做数字签名，属厂商工具常态；介意可先丢进沙箱或看哈希是否与官方一致。

## 用上位机把适配器配成 CAN2.0 + 1 Mbps

1. 插上适配器（设备管理器出现 `USB 串行设备 (COMx)`，VID `2E88`）。
2. 打开 `USB2CAN_2.0.0.3.exe`（或 `DM调试工具 v.1.8.0.1.exe`）。
3. 选对应 COM 口 → **打开串口**，指示灯由蓝慢闪转绿慢闪。
4. 按 **F2** 打开设备配置窗口。
5. 工作模式选 **CAN2.0**（不是 FDCAN）。
6. 波特率选 **1 Mbps**（与固件 `BOARD_CAN_BITRATE 1000000` 一致）。
7. 点 **更新配置**（写入模块，掉电保存）。
8. 关闭配置窗口，保持上位机连接，再用本工程 `monitor.py --usb2can --port COMx` 读状态。

> 本工程固件已在 CAN 侧就绪（FDCAN1、1 Mbps、0x600/0x601、消息 RAM 已配、
> bus-off 自动恢复）。总线此前一直回 `0x02`（无 ACK），按官方说明书，
> 适配器必须先用上位机把工作模式与波特率配置正确。
