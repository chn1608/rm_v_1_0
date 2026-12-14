"""chen_bot_v_1_0 上位机 V1.5.3M1（UART 版，含有线遥控；V1.5.3 维护版）。

链路：PC ↔ USB-UART 桥（任意 3.3 V USB-TTL）↔ MCU USART1（PA9/PA10，115200 8N1）。
V1.5.1 起，本软件既做监测，也是与蓝牙同级的**有线遥控**操作端：
ARM / DISARM / STOP / 方向 / 舵机 / PING 走同一套帧协议。

V1.5.2 起：配合固件放宽急停/再使能门限；ARM 后自动以 100 ms 周期发送
MOTION(0,0) 保持会话；ACK/NAK 带命令名。
V1.5.3：NAK 前缀修正；配合固件 (0,0) 清除 200 ms 死手，空闲不再 timeout。
V1.5.3M1：仅 PC 上位机维护：舵机指令角度按度显示；接收/刷新路径优化；
固件仍是已验证的 V1.5.3（不重烧录 APK，不伪造固件版本）。

tkinter 实现，无需额外安装（仅需 pyserial）。
    python gui.py
    python gui.py --demo
"""
from __future__ import annotations

import argparse
import ctypes
import math
import queue
import struct
import sys
import threading
import time
import tkinter as tk
from ctypes import wintypes
from tkinter import messagebox, ttk

from protocol import (Decoder, Frame, STATUS, MSG_VERSION, VERSION_REPLY,
                      MSG_HEALTH, HEALTH_REPLY, MSG_PING, MSG_STOP, MSG_ARM,
                      MSG_DISARM, MSG_MOTION, MSG_SERVO, ACK, NAK,
                      decode_status, decode_version, decode_ack)

MUTEX_NAME = "Global\\chen_bot_v1_0_gui"
PC_VERSION = "V1.5.3M1"
WINDOW_TITLE = "chen_bot V1.5.3M1 上位机"
ERROR_ALREADY_EXISTS = 183

FONT = ("Microsoft YaHei UI", 10)
FONT_BIG = ("Microsoft YaHei UI", 20, "bold")
FONT_MID = ("Microsoft YaHei UI", 11, "bold")
FONT_SMALL = ("Microsoft YaHei UI", 9)

REFRESH_MS = 100
POLL_INTERVAL = 0.1
HISTORY = 120
BAUD_RATES = ("115200", "230400", "460800", "921600")
REMOTE_SPEED = 300        # default permille, same as the Android app
SERVO_MIN_US = 500
SERVO_MAX_US = 2500

OWNER_TEXT = {"none": "无控制权", "local": "本地", "ble": "蓝牙", "pc": "PC"}
STATE_TEXT = {"boot": "启动", "self-test": "自检", "standby": "待机",
              "local": "本地", "remote": "远程", "fault": "故障", "estop": "急停"}
REASON_TEXT = {"ok": "成功", "denied": "拒绝", "range": "参数越界",
               "unknown": "未知命令", "length": "长度错误",
               "not-armed": "尚未 ARM（先点 ARM）", "state": "当前状态不允许",
               "reenable": "需要按 PE3 清除故障"}


def format_angle_deg(mdeg):
    """Format the command angle (millidegrees) for the PC display.

    The wire field and the protocol/CSV ``servo_mdeg`` stay in millidegrees.
    Only this display helper converts to degrees: 23400 -> +23.4 deg,
    -17100 -> -17.1 deg, 0 -> 0.0 deg, missing -> --.
    """
    if mdeg is None:
        return "--"
    text = "%.1f" % (float(mdeg) / 1000.0)
    if text in ("0.0", "-0.0"):
        return "0.0°"
    return ("+" if mdeg > 0 else "") + text + "°"


def claim_single_instance():
    """只允许一个状态窗口；已有实例时把它提到前面并退出本进程。"""
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateMutexW.restype = wintypes.HANDLE
    handle = kernel32.CreateMutexW(None, False, MUTEX_NAME)
    if not handle:
        return None
    if ctypes.get_last_error() == ERROR_ALREADY_EXISTS:
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        hwnd = user32.FindWindowW(None, WINDOW_TITLE)
        if hwnd:
            user32.ShowWindow(hwnd, 9)
            user32.SetForegroundWindow(hwnd)
        return None
    return handle


class DataWorker(threading.Thread):
    """后台线程：请求状态帧、解析、投递到队列。"""

    def __init__(self, link, out: queue.Queue, demo: bool = False) -> None:
        super().__init__(daemon=True)
        self._link = link
        self._out = out
        self._demo = demo
        self._stop = threading.Event()
        self._sequence = 0
        self._tick = 0
        self._t0 = time.monotonic()

    def stop(self) -> None:
        self._stop.set()

    def run(self) -> None:
        decoder = Decoder()
        version_asked = False
        last_ble = None
        while not self._stop.is_set():
            try:
                if self._demo:
                    self._out.put(("row", self._demo_row()))
                    time.sleep(POLL_INTERVAL)
                    continue

                if not version_asked:
                    self._link.write(Frame(MSG_VERSION, 1).encode())
                    version_asked = True
                self._tick += 1
                if self._tick % 20 == 0:
                    self._link.write(Frame(MSG_HEALTH, 2).encode())

                sequence = self._sequence & 0xFFFF
                self._sequence += 1
                self._link.write(Frame(STATUS, sequence).encode())

                got = False
                deadline = time.monotonic() + 0.5
                while time.monotonic() < deadline and not self._stop.is_set():
                    chunk = self._link.read(73)
                    if not chunk:
                        continue
                    for frame in decoder.feed(chunk, 0):
                        if frame.kind == HEALTH_REPLY and len(frame.payload) >= 16:
                            self._out.put(("blepin", frame.payload[15]))
                        elif frame.kind == VERSION_REPLY and len(frame.payload) >= 9:
                            self._out.put(("version", decode_version(frame)))
                        elif frame.kind in (ACK, NAK):
                            self._out.put(("ack", decode_ack(frame)))
                        elif frame.kind == 0x82:
                            row = decode_status(frame)
                            self._out.put(("row", row))
                            if row.get("ble_link") != last_ble:
                                last_ble = row.get("ble_link")
                                self._out.put(("ble", "蓝牙已连接" if last_ble else "蓝牙未连接"))
                            got = True
                            break
                    if got:
                        break
                if not got:
                    self._out.put(("warn", "本轮没有收到状态帧"))
            except Exception as exc:                       # noqa: BLE001
                self._out.put(("error", str(exc)))
                return
            time.sleep(max(0.0, POLL_INTERVAL))

    def _demo_row(self) -> dict:
        t = time.monotonic() - self._t0
        return dict(uptime_s=int(t), state="remote", owner="pc", motion_permitted=True,
                    power_enabled=True, ble_link=True, pc_link=True,
                    left_cmd=120, right_cmd=-80, left_out=100, right_out=-60,
                    servo_us=int(1500 + 60 * math.sin(t)),
                    servo_mdeg=int(500 * math.sin(t)),
                    bus_mv=int(14800 + 220 * math.sin(t / 3)),
                    bus_source="measured", current_ma=None, current_source="absent",
                    faults=0, good_frames=int(t * 10), bad_frames=0,
                    loop_max_us=1800, rpm_left=int(120 * math.sin(t)),
                    rpm_right=int(115 * math.sin(t)), k1_mv=None, k2_mv=None,
                    stall_ms=0, estop=False, reenable_pending=False,
                    link_degraded=False, link_lost=False,
                    fault_names=[])


class App(ttk.Frame):
    FIELDS = [
        ("uptime_s", "运行时间", " s"),
        ("servo_us", "舵机输出脉宽 (µs，软件计算)", ""),
        ("servo_mdeg", "舵机指令角度 (°)", ""),
        ("left_out", "左轮输出", "‰"),
        ("right_out", "右轮输出", "‰"),
        ("rpm_left", "左轮转速", " rpm"),
        ("rpm_right", "右轮转速", " rpm"),
        ("k1_mv", "K1 后电压", " V"),
        ("k2_mv", "K2 后电压", " V"),
        ("stall_ms", "满占空计时", " ms"),
        ("loop_max_us", "最大循环", " us"),
        ("good_frames", "有效帧", ""),
        ("bad_frames", "错误帧", ""),
        ("current_ma", "电流", " mA"),
    ]

    def __init__(self, master: tk.Tk, demo: bool = False) -> None:
        super().__init__(master, padding=10)
        self.master = master
        self.demo = demo
        self.link = None
        self.worker = None
        self.queue: queue.Queue = queue.Queue()
        self.history: list[float] = []
        self.vars: dict[str, tk.StringVar] = {}
        self._connecting = False
        self.fw_tuple = None
        self.profile = None
        self._seq = 0
        self._motion = None
        self._motion_after = None
        self._labels: dict[int, str] = {}
        self._pc_armed = False
        self._armed_since = 0.0
        self._stop_at = 0.0
        self._last_faults = 0
        self._build()
        self.master.protocol("WM_DELETE_WINDOW", self._on_close)
        self.after(REFRESH_MS, self._drain)
        if demo:
            self._start_demo()

    def _build(self) -> None:
        self.master.title(WINDOW_TITLE)
        self.master.geometry("1120x900")
        self.master.minsize(1040, 840)
        self.pack(fill="both", expand=True)
        self.columnconfigure(0, weight=1)
        self.rowconfigure(4, weight=1)

        bar = ttk.Frame(self)
        bar.grid(row=0, column=0, sticky="ew")
        ttk.Label(bar, text="串口", font=FONT).pack(side="left")
        self.port_var = tk.StringVar()
        self.port_box = ttk.Combobox(bar, textvariable=self.port_var, width=10,
                                     font=FONT, state="readonly")
        self.port_box.pack(side="left", padx=6)
        ttk.Button(bar, text="刷新", command=self._refresh_ports).pack(side="left")
        ttk.Label(bar, text="波特率", font=FONT).pack(side="left", padx=(12, 4))
        self.baud_var = tk.StringVar(value=BAUD_RATES[0])
        ttk.Combobox(bar, textvariable=self.baud_var, values=BAUD_RATES, width=8,
                     font=FONT, state="readonly").pack(side="left")
        self.connect_btn = ttk.Button(bar, text="连接", command=self._toggle)
        self.connect_btn.pack(side="left", padx=8)
        self.status_var = tk.StringVar(value="未连接")
        self.status_label = ttk.Label(bar, textvariable=self.status_var, font=FONT_MID,
                                      foreground="#b03030")
        self.status_label.pack(side="left", padx=10)
        self.ble_var = tk.StringVar(value="")
        ttk.Label(bar, textvariable=self.ble_var, font=FONT).pack(side="left", padx=6)
        self.fw_version = tk.StringVar(value="")
        ttk.Label(bar, textvariable=self.fw_version, font=FONT).pack(side="left", padx=8)
        ttk.Label(bar, text="请求周期 100 ms", font=FONT).pack(side="right")

        big = ttk.Frame(self)
        big.grid(row=1, column=0, sticky="ew", pady=(10, 4))
        for i in range(3):
            big.columnconfigure(i, weight=1, uniform="big")
        self.voltage_var = tk.StringVar(value="--")
        self.state_var = tk.StringVar(value="--")
        self.owner_var = tk.StringVar(value="--")
        for i, (title, var, color) in enumerate((("电池电压", self.voltage_var, "#1f6f3f"),
                                                 ("系统状态", self.state_var, "#1f4e8c"),
                                                 ("控制权", self.owner_var, "#7a4b00"))):
            cell = ttk.LabelFrame(big, text=title, padding=6)
            cell.grid(row=0, column=i, sticky="nsew", padx=3)
            ttk.Label(cell, textvariable=var, font=FONT_BIG, foreground=color,
                      anchor="center").pack(fill="x")

        mid = ttk.Frame(self)
        mid.grid(row=2, column=0, sticky="ew")
        for i in range(3):
            mid.columnconfigure(i, weight=1, uniform="mid")
        for index, (key, label, unit) in enumerate(self.FIELDS):
            box = ttk.LabelFrame(mid, text=label, padding=4)
            box.grid(row=index // 3, column=index % 3, sticky="nsew", padx=3, pady=3)
            var = tk.StringVar(value="--")
            self.vars[key] = var
            ttk.Label(box, textvariable=var, font=FONT_MID, anchor="center").pack(fill="x")


        remote = ttk.LabelFrame(
            self, text="有线串口遥控（与蓝牙遥控同级：ARM / DISARM / STOP / 方向 / 舵机 / PING）",
            padding=6)
        remote.grid(row=3, column=0, sticky="ew", pady=(8, 0))

        pad = ttk.Frame(remote)
        pad.pack(side="left", padx=(0, 16))
        self._direction_button(pad, "↑", 0, 1, 1, 1)
        self._direction_button(pad, "←", 1, 0, -1, 1)
        tk.Button(pad, text="STOP", font=("Microsoft YaHei UI", 9, "bold"), width=5,
                  command=self._remote_stop).grid(row=1, column=1, padx=2, pady=2)
        self._direction_button(pad, "→", 1, 2, 1, -1)
        self._direction_button(pad, "↓", 2, 1, -1, -1)

        actions = ttk.Frame(remote)
        actions.pack(side="left", padx=(0, 16))
        ttk.Button(actions, text="ARM",
                   command=lambda: self._remote_command(MSG_ARM, hint="已发送 ARM",
                                                        label="ARM")
                   ).grid(row=0, column=0, padx=3, pady=2)
        ttk.Button(actions, text="DISARM",
                   command=self._remote_disarm
                   ).grid(row=0, column=1, padx=3, pady=2)
        ttk.Button(actions, text="PING",
                   command=lambda: self._remote_command(MSG_PING, label="PING")
                   ).grid(row=0, column=2, padx=3, pady=2)
        self.remote_hint = tk.StringVar(value="未连接")
        ttk.Label(actions, textvariable=self.remote_hint, font=FONT_SMALL,
                  foreground="#666666", wraplength=300).grid(row=1, column=0, columnspan=3,
                                                              sticky="w", padx=3, pady=(2, 0))

        controls = ttk.Frame(remote)
        controls.pack(side="left", fill="x", expand=True)
        speed_row = ttk.Frame(controls)
        speed_row.pack(fill="x")
        ttk.Label(speed_row, text="速度 ‰", font=FONT_SMALL).pack(side="left")
        self.speed_var = tk.IntVar(value=REMOTE_SPEED)
        tk.Scale(speed_row, from_=100, to=1000, resolution=50, orient="horizontal",
                 variable=self.speed_var, length=200, showvalue=True).pack(side="left", padx=6)
        servo_row = ttk.Frame(controls)
        servo_row.pack(fill="x", pady=(4, 0))
        self.servo_label = tk.StringVar(value="目标脉宽 %d µs（松开发送）" % 1500)
        ttk.Label(servo_row, textvariable=self.servo_label, font=FONT_SMALL).pack(side="left")
        self.servo_scale = tk.Scale(servo_row, from_=SERVO_MIN_US, to=SERVO_MAX_US,
                                    resolution=10, orient="horizontal", length=260,
                                    showvalue=False, command=self._servo_moving)
        self.servo_scale.set(1500)
        self.servo_scale.pack(side="left", padx=6)
        self.servo_scale.bind("<ButtonRelease-1>", self._servo_release)
        ttk.Button(servo_row, text="中位",
                   command=self._servo_center).pack(side="left")

        low = ttk.Frame(self)
        low.grid(row=4, column=0, sticky="nsew", pady=(8, 0))
        low.columnconfigure(0, weight=3)
        low.columnconfigure(1, weight=2)
        low.rowconfigure(0, weight=1)
        chart = ttk.LabelFrame(low, text="电池电压趋势（最近 120 点）", padding=6)
        chart.grid(row=0, column=0, sticky="nsew")
        self.canvas = tk.Canvas(chart, background="#fbfbfb", highlightthickness=0, height=200)
        self.canvas.pack(fill="both", expand=True)

        right = ttk.LabelFrame(low, text="事件", padding=6)
        right.grid(row=0, column=1, sticky="nsew", padx=(8, 0))
        self.log = tk.Text(right, height=10, font=FONT, state="disabled",
                           background="#ffffff", relief="flat", wrap="word")
        self.log.pack(fill="both", expand=True)

        foot = ttk.Frame(self)
        foot.grid(row=5, column=0, sticky="ew", pady=(8, 0))
        ttk.Button(foot, text="清空事件", command=self._clear_log).pack(side="left")
        ttk.Label(foot, text="链路：USART1 PA9/PA10 · 115200 8N1 · 协议 0x10 · 上位机 %s · 有线遥控"
                  % PC_VERSION,
                  font=FONT_SMALL, foreground="#666666").pack(side="right")

    # ------------------------------------------------------------- actions
    def _refresh_ports(self) -> None:
        try:
            from serial_link import list_ports
            ports = list_ports()
        except Exception:                                   # noqa: BLE001
            ports = []
        self.port_box["values"] = ports
        if ports and not self.port_var.get():
            self.port_var.set(ports[0])
        self._log("找到串口：" + (", ".join(ports) if ports else "无"))

    def _toggle(self) -> None:
        if self.worker is not None:
            self._disconnect()
            return
        if self.demo:
            self._start_demo()
            return
        port = self.port_var.get().strip()
        if not port:
            messagebox.showwarning("提示", "请先选择串口")
            return
        if self._connecting:
            return
        self._connecting = True
        self.connect_btn.configure(text="连接中…", state="disabled")
        self.status_var.set("正在打开 %s …" % port)
        self.status_label.configure(foreground="#7a4b00")
        baud = int(self.baud_var.get())

        def open_port() -> None:
            try:
                from serial_link import SerialLink
                link = SerialLink(port, baud)
            except Exception as exc:                        # noqa: BLE001
                self.queue.put(("open_failed", str(exc)))
                return
            self.queue.put(("opened", (port, link)))

        threading.Thread(target=open_port, daemon=True).start()

    def _on_opened(self, port: str, link) -> None:
        self._connecting = False
        self.link = link
        self._pc_armed = False
        self._motion = None
        self._cancel_keepalive()
        self._labels.clear()
        self._last_faults = 0
        self.connect_btn.configure(text="断开", state="normal")
        self._start_worker()
        self.status_var.set("已连接 %s" % port)
        self.status_label.configure(foreground="#1f6f3f")
        self._log("已连接 %s @ %s" % (port, self.baud_var.get()))

    def _start_demo(self) -> None:
        self._start_worker()
        self.connect_btn.configure(text="断开")
        self.status_var.set("演示模式")
        self.status_label.configure(foreground="#7a4b00")
        self._log("演示模式：数据为本地生成")

    def _start_worker(self) -> None:
        self.worker = DataWorker(self.link, self.queue, demo=self.demo)
        self.worker.start()

    def _disconnect(self) -> None:
        self._connecting = False
        self._pc_armed = False
        self._motion = None
        self._cancel_keepalive()
        if self.link is not None and self.worker is not None:
            # Closing the tool must stop the machine, not leave it moving for
            # the 10 s link-loss window.
            try:
                self.link.write(Frame(MSG_STOP, self._next_sequence()).encode())
                time.sleep(0.05)
            except Exception:                               # noqa: BLE001
                pass
        if self.worker is not None:
            self.worker.stop()
            self.worker.join(timeout=0.4)
            self.worker = None
        if self.link is not None:
            try:
                self.link.close()
            except Exception:                               # noqa: BLE001
                pass
            self.link = None
        # A disconnect must not leave the previous session's power/estop or
        # firmware looking live in the header. Drop queued rows/ACKs too.
        self.ble_var.set("状态未知")
        self.fw_version.set("固件 --")
        self.fw_tuple = None
        self.profile = None
        self._labels.clear()
        while True:
            try:
                self.queue.get_nowait()
            except queue.Empty:
                break
        self.connect_btn.configure(text="连接", state="normal")
        self.status_var.set("未连接")
        self.status_label.configure(foreground="#b03030")
        # Stale readings must not look live after a disconnect.
        self.voltage_var.set("--")
        self.state_var.set("--")
        self.owner_var.set("--")
        for var in self.vars.values():
            var.set("--")
        self.history.clear()
        self.canvas.delete("all")
        self.remote_hint.set("未连接")
        self._log("已断开")

    # -------------------------------------------------------------- update
    def _drain(self) -> None:
        try:
            while True:
                kind, payload = self.queue.get_nowait()
                if kind == "row":
                    self._apply(payload)
                elif kind == "warn":
                    self._log(payload)
                elif kind == "version":
                    self.fw_tuple = (payload["major"], payload["minor"], payload["patch"])
                    self.profile = payload["profile"]
                    self.fw_version.set("固件 %s · %s · 协议 0x%02X · 功能 %s"
                                        % (payload["version"], payload["profile"],
                                           payload["protocol"],
                                           ",".join(payload["feature_names"]) or "-"))
                    self._log("固件 %s · %s · 协议 0x%02X"
                              % (payload["version"], payload["profile"],
                                 payload["protocol"]))
                elif kind == "ack":
                    seq = payload.get("sequence")
                    label = self._labels.pop(seq, "") if seq is not None else ""
                    kind_word = "ACK" if payload["ok"] else "NAK"
                    prefix = (kind_word + " " + label) if label else kind_word
                    if payload["ok"]:
                        if label == "ARM":
                            self._stop_at = 0.0
                            self._log("ACK ARM：已进入远程控制（控制权 PC）")
                            self._begin_pc_session()
                        else:
                            self._log("%s：命令已执行" % prefix)
                    else:
                        reason = REASON_TEXT.get(payload["reason"], payload["reason"])
                        if payload["reason"] == "reenable" and not self._fw_relaxed():
                            reason = "需要先按 PE3 再使能"
                        self._log("%s：%s（code %d）" % (prefix, reason, payload["code"]))
                elif kind == "ble":
                    self._log(payload)
                elif kind == "blepin":
                    link = "LINK低(连接)" if payload & 0x01 else "LINK高(断开)"
                    sta = "STA低" if payload & 0x02 else "STA高"
                    self.ble_var.set("蓝牙 %s %s" % (link, sta))
                elif kind == "opened":
                    self._on_opened(*payload)
                elif kind == "open_failed":
                    self._connecting = False
                    self.connect_btn.configure(text="连接", state="normal")
                    self.status_var.set("未连接")
                    self.status_label.configure(foreground="#b03030")
                    self._log("打开串口失败：" + str(payload))
                else:
                    self._log("错误：" + str(payload))
                    self._disconnect()
        except queue.Empty:
            pass
        self.after(REFRESH_MS, self._drain)

    def _apply(self, row: dict) -> None:
        mv = row.get("bus_mv")
        self.voltage_var.set("--" if mv is None else "%.2f V" % (mv / 1000.0))
        raw_state = str(row.get("state", "--"))
        raw_owner = str(row.get("owner", "--"))
        self.state_var.set(STATE_TEXT.get(raw_state, raw_state))
        self.owner_var.set(OWNER_TEXT.get(raw_owner, raw_owner))
        for key, _label, unit in self.FIELDS:
            value = row.get(key)
            if key == "servo_mdeg":
                # Display-only conversion; protocol/CSV servo_mdeg stays mdeg.
                self.vars[key].set(format_angle_deg(value))
            elif key == "servo_us":
                self.vars[key].set("--" if value is None else "%s µs" % value)
            elif value is None:
                # V3.2 C01: K1/K2 sense channels do not exist; 0xFFFF sentinel.
                self.vars[key].set("未装配" if key in ("k1_mv", "k2_mv") else "--")
            elif key.endswith("_mv"):
                self.vars[key].set("%.2f V" % (value / 1000.0))
            else:
                self.vars[key].set("%s%s" % (value, unit))
        if mv:
            self.history.append(mv / 1000.0)
            del self.history[:-HISTORY]
            self._draw()
        relaxed = self._fw_relaxed()
        faults = row.get("faults") or 0
        if faults != self._last_faults:
            self._last_faults = faults
            if faults:
                self._log("故障 0x%08X (%s)" % (faults,
                                                ",".join(row.get("fault_names") or ["?"])))
                if row.get("estop") and not relaxed:
                    self._log("急停链断开：PE2 需经急停 NC2 接到 GND；"
                              "旋出急停后按 PE3 再使能")
            else:
                self._log("故障已清除")
        if row.get("power_enabled"):
            power = "动力已接通"
        elif raw_state == "standby":
            power = "动力未接通（未 ARM）"
        elif raw_state in ("fault", "estop"):
            power = "动力断开（故障锁存）"
        else:
            power = "动力断开"
        if relaxed:
            estop = ("急停触发（不拦截）" if row.get("estop")
                     else "急停正常（仅显示）")
        else:
            estop = "急停触发" if row.get("estop") else "急停正常"
        state = "%s · %s" % (power, estop)
        if row.get("link_degraded"):
            state += " · 链路降级"
        if row.get("link_lost"):
            state += " · 链路丢失"
        if row.get("reenable_pending") and not relaxed:
            state += " · 再使能已确认"
        self.ble_var.set(state)

        if relaxed:
            if raw_state == "remote" and raw_owner == "pc":
                hint = "PC 控制中；每 100 ms 自动保持会话（松开方向仍保持）"
            elif raw_state == "standby":
                hint = "可直接 ARM（无需 PE3；急停仅显示）"
            elif raw_state in ("fault", "estop"):
                hint = "硬故障锁存：排除后按 PE3 清除，再 ARM"
            else:
                hint = "控制权：%s" % OWNER_TEXT.get(raw_owner, raw_owner)
        else:
            if row.get("reenable_pending"):
                hint = "再使能已确认（60 s 内有效），可以 ARM"
            elif raw_state in ("estop", "fault"):
                hint = "急停/故障锁存：排除后按 PE3 再使能"
            elif raw_state == "standby":
                hint = "待再使能：在车上按 PE3 后可 ARM"
            else:
                hint = "控制权：%s" % row.get("owner", "--")
        if self.fw_tuple is not None:
            # The title is the PC tool version; make the vehicle firmware
            # version visible right next to the ARM/DISARM buttons.
            hint = "固件 %d.%d.%d · %s" % (self.fw_tuple + (hint,))
        self.remote_hint.set(hint)

        # Keep a PC-owned session alive after ARM. A prior STOP/DISARM wins for
        # a short grace period so a stale STATUS frame cannot restart motion.
        is_pc_active = raw_state == "remote" and raw_owner == "pc"
        if is_pc_active:
            if time.monotonic() - self._stop_at > 0.3:
                self._begin_pc_session()
        elif self._pc_armed and time.monotonic() - self._armed_since > 0.5:
            self._pc_armed = False
            self._motion = None
            self._cancel_keepalive()

    def _draw(self) -> None:
        c = self.canvas
        c.delete("all")
        w, h = c.winfo_width(), c.winfo_height()
        if w < 40 or h < 40 or len(self.history) < 2:
            return
        lo, hi = min(self.history), max(self.history)
        if hi - lo < 0.4:
            lo, hi = lo - 0.2, hi + 0.2
        pad = 26
        step = (w - 2 * pad) / max(1, HISTORY - 1)
        points = []
        for i, v in enumerate(self.history):
            points.extend([pad + i * step, h - pad - (v - lo) / (hi - lo) * (h - 2 * pad)])
        c.create_line(*points, fill="#1f6f3f", width=2)
        c.create_text(pad, 12, anchor="w", text="%.2f V" % hi, font=FONT_SMALL, fill="#666666")
        c.create_text(pad, h - 12, anchor="w", text="%.2f V" % lo, font=FONT_SMALL, fill="#666666")

    def _log(self, message: str) -> None:
        stamp = time.strftime("%H:%M:%S")
        self.log.configure(state="normal")
        self.log.insert("end", "[%s] %s\n" % (stamp, message))
        self.log.see("end")
        self.log.configure(state="disabled")


    # ------------------------------------------------------ wired remote
    def _fw_relaxed(self) -> bool:
        """V1.5.2+ firmware: e-stop is display-only, PE3 is not needed to arm."""
        return self.fw_tuple is not None and self.fw_tuple >= (1, 5, 2)

    def _next_sequence(self) -> int:
        self._seq = (self._seq + 1) & 0xFFFF
        return self._seq

    def _write(self, kind: int, payload: bytes = b"", label: str = "") -> None:
        if self.link is None:
            self._log("未连接：忽略发送")
            return
        seq = self._next_sequence()
        if label:
            self._labels[seq] = label
            if len(self._labels) > 512:
                self._labels.pop(next(iter(self._labels)))
        try:
            self.link.write(Frame(kind, seq, payload).encode())
        except Exception as exc:                            # noqa: BLE001
            self._labels.pop(seq, None)
            self._log("发送失败：%s" % exc)

    def _remote_command(self, kind: int, payload: bytes = b"", hint: str = "",
                        label: str = "") -> None:
        if hint:
            self._log(hint)
        self._write(kind, payload, label)

    def _remote_stop(self) -> None:
        self._pc_armed = False
        self._motion = None
        self._stop_at = time.monotonic()
        self._cancel_keepalive()
        self._write(MSG_STOP, label="STOP")

    def _remote_disarm(self) -> None:
        self._pc_armed = False
        self._motion = None
        self._stop_at = time.monotonic()
        self._cancel_keepalive()
        self._write(MSG_DISARM, label="DISARM")

    def _direction_button(self, parent, text: str, row: int, column: int,
                          sign_left: int, sign_right: int):
        button = tk.Button(parent, text=text, font=FONT_MID, width=3, height=1)
        button.grid(row=row, column=column, padx=2, pady=2)
        button.bind("<ButtonPress-1>",
                    lambda _event: self._start_motion(sign_left, sign_right))
        button.bind("<ButtonRelease-1>", lambda _event: self._stop_motion())
        # Releasing outside the button must not leave a direction latched.
        button.bind("<Leave>", lambda _event: self._stop_motion())
        return button

    def _begin_pc_session(self) -> None:
        """Start/refresh the 100 ms MOTION stream that keeps the PC session."""
        if self.link is None:
            return
        if not self._pc_armed:
            self._pc_armed = True
            self._armed_since = time.monotonic()
            self._send_motion()          # also arms the firmware's 200 ms timer
        self._ensure_keepalive()

    def _ensure_keepalive(self) -> None:
        if self._pc_armed and self.link is not None and self._motion_after is None:
            self._motion_after = self.after(100, self._keepalive_tick)

    def _keepalive_tick(self) -> None:
        self._motion_after = None
        if not self._pc_armed or self.link is None:
            return
        self._send_motion()
        self._motion_after = self.after(100, self._keepalive_tick)

    def _cancel_keepalive(self) -> None:
        if self._motion_after is not None:
            self.after_cancel(self._motion_after)
            self._motion_after = None

    def _start_motion(self, sign_left: int, sign_right: int) -> None:
        self._motion = (sign_left, sign_right)
        if self._pc_armed:
            self._send_motion()
            self._ensure_keepalive()

    def _send_motion(self) -> None:
        if self.link is None:
            return
        motion = self._motion if self._motion is not None else (0, 0)
        speed = int(self.speed_var.get())
        payload = struct.pack("<hh", motion[0] * speed, motion[1] * speed)
        self._write(MSG_MOTION, payload, label="MOTION")

    def _stop_motion(self) -> None:
        had_motion = self._motion is not None
        self._motion = None
        if had_motion and self._pc_armed:
            self._send_motion()

    def _servo_moving(self, value: str) -> None:
        self.servo_label.set("目标脉宽 %s µs（松开发送）" % value)

    def _servo_release(self, _event) -> None:
        pulse = int(self.servo_scale.get())
        self._write(MSG_SERVO, struct.pack("<H", pulse), label="SERVO")

    def _servo_center(self) -> None:
        self.servo_scale.set(1500)
        self._servo_moving("1500")
        self._write(MSG_SERVO, struct.pack("<H", 1500), label="SERVO")

    def _on_close(self) -> None:
        self._disconnect()
        self.master.destroy()

    def _clear_log(self) -> None:
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.configure(state="disabled")


def main() -> int:
    parser = argparse.ArgumentParser(description="chen_bot_v_1_0 UART 上位机")
    parser.add_argument("--demo", action="store_true", help="用本地生成的数据查看界面")
    args = parser.parse_args()

    guard = claim_single_instance()
    if guard is None:
        print("chen_bot_v_1_0 上位机已在运行，已切到该窗口。")
        return 0

    root = tk.Tk()
    app = App(root, demo=args.demo)
    app._refresh_ports()
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
