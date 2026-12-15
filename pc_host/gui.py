"""chen_bot_v_1_0 上位机 V1.5.4.2（UART 版，含有线遥控；V1.5.4.2 系统诊断适配）。

链路：PC ↔ USB-UART 桥（任意 3.3 V USB-TTL）↔ MCU USART1（PA9/PA10，115200 8N1）。
V1.5.1 起，本软件既做监测，也是与蓝牙同级的**有线遥控**操作端：
ARM / DISARM / STOP / 方向 / 舵机 / PING 走同一套帧协议。

V1.5.2 起：配合固件放宽急停/再使能门限；ARM 后自动以 100 ms 周期发送
MOTION(0,0) 保持会话；ACK/NAK 带命令名。
V1.5.3：NAK 前缀修正；配合固件 (0,0) 清除 200 ms 死手，空闲不再 timeout。
V1.5.3M1：仅 PC 上位机维护：舵机指令角度按度显示；接收/刷新路径优化；
固件仍是已验证的 V1.5.3（不重烧录 APK，不伪造固件版本）。
V1.5.4：配合固件 V1.5.4——指标区增加左/右轮指令（‰）；VERSION 功能位
bit13/bit14（0x2000/0x4000）置位时自动查询 MOTOR_DIAG(0x0F) 与
BUILD_INFO(0x12)，并把只读电机诊断/完整版本显示在界面与日志中；旧固件
（如 V1.5.3）无对应功能位时不发送新查询并自动降级，协议版本仍为 0x10。
V1.5.4.2 增加 SYS_DIAG(0x13/0x93，VERSION bit15) 只读解码：ADC raw/年龄/
错误计数、首因、NVM 加载状态、启动等待与功率监控状态；PC 不再把上电/普通
STOP/PE2 释放误报为必须按 PE3。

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

from protocol import (Decoder, Frame, STATUS, STATUS_REPLY, MSG_VERSION, VERSION_REPLY,
                      MSG_HEALTH, HEALTH_REPLY, MSG_PING, MSG_STOP, MSG_ARM,
                      MSG_DISARM, MSG_MOTION, MSG_SERVO, MSG_MOTOR_DIAG,
                      MSG_BUILD_INFO, MSG_SYS_DIAG, ACK, NAK, MOTOR_DIAG_REPLY,
                      BUILD_INFO_REPLY, SYS_DIAG_REPLY,
                      decode_status, decode_version, decode_ack,
                      decode_motor_diag, decode_build_info, decode_sys_diag,
                      capabilities)

MUTEX_NAME = "Global\\chen_bot_v1_0_gui"
PC_VERSION = "V1.5.4.2"
WINDOW_TITLE = "chen_bot V1.5.4.2 上位机"
# Previous PC releases that may still own the single-instance mutex.
LEGACY_WINDOW_TITLE = "chen_bot V1.5.3M1 上位机"
LEGACY_WINDOW_TITLES = (LEGACY_WINDOW_TITLE, "chen_bot V1.5.3 上位机")
ERROR_ALREADY_EXISTS = 183

FONT = ("Microsoft YaHei UI", 10)
FONT_BIG = ("Microsoft YaHei UI", 20, "bold")
FONT_MID = ("Microsoft YaHei UI", 11, "bold")
FONT_SMALL = ("Microsoft YaHei UI", 9)

REFRESH_MS = 30           # numeric UI update cadence (30-50 ms target)
CHART_MS = 100            # chart sampling/redraw remains low-rate
EVENT_BUDGET_S = 0.008    # bound event handling per Tk tick
MAX_EVENTS_PER_TICK = 256
EVENT_QUEUE_MAX = 2048
READ_CAPACITY = 512       # read currently available bytes; no driver change
ACTIVE_TIMEOUT_S = 1.5    # active telemetry silence before bounded fallback
FALLBACK_INTERVAL_S = 0.2 # bound STATUS query interval only in fallback
INITIAL_QUERY_DELAY_S = 0.2
HEALTH_FIRST_S = 1.0
HEALTH_INTERVAL_S = 2.0
VERSION_RETRY_S = 2.0
QUERY_MATCH_WINDOW_S = 5.0
POLL_INTERVAL = 0.1       # demo-mode update only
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
               "reenable": "硬故障锁存：排除后按 PE3 清除，再 ARM"}
LINK_STAGE_TEXT = {"ok": "正常", "degraded": "降级", "lost": "丢失"}
GUARD_MODE_TEXT = {"disabled": "关闭", "per-wheel+shared": "单轮反馈+共用预算"}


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


def _signed(value) -> str:
    return "%+d" % int(value or 0)


def _flag(value) -> str:
    return "1" if value else "0"


def format_motor_diag_summary(info: dict) -> str:
    """Compact one-line read-only motor diagnostic summary for the GUI label."""
    def wheel(name, cmd, out, pwm, rpm, stall):
        return ("%s 指令%s‰ 输出%s‰ PWM%d 转速%srpm 堵转%dms"
                % (name, _signed(info.get(cmd)), _signed(info.get(out)),
                   int(info.get(pwm) or 0), _signed(info.get(rpm)),
                   int(info.get(stall) or 0)))

    guard = "触发" if info.get("guard_tripped") else "正常"
    if info.get("speed_loop_enabled"):
        loop = "开/介入" if info.get("speed_loop_engaged") else "开"
    else:
        loop = "关"
    link = LINK_STAGE_TEXT.get(info.get("link_stage_name"),
                               str(info.get("link_stage_name", "?")))
    return "电机诊断：%s｜%s｜共用预算%dms 守卫%s 闭环%s 链路%s" % (
        wheel("L", "left_cmd", "left_out", "left_pwm_ccr", "left_rpm",
              "left_stall_ms"),
        wheel("R", "right_cmd", "right_out", "right_pwm_ccr", "right_rpm",
              "right_stall_ms"),
        int(info.get("shared_budget_ms") or 0), guard, loop, link)


def format_motor_diag_detail(info: dict) -> str:
    """Detailed read-only motor diagnostic line for the event log."""
    def wheel(name, prefix):
        return ("%s 指令%s‰ 输出%s‰ PWM%d 方向%s 转速%srpm(%s) 编码器Δ%s 累计%s "
                "堵转%dms 设定%srpm 闭环输出%s‰ 积分%s"
                % (name,
                   _signed(info.get(prefix + "_cmd")),
                   _signed(info.get(prefix + "_out")),
                   int(info.get(prefix + "_pwm_ccr") or 0),
                   _signed(info.get(prefix + "_dir")),
                   _signed(info.get(prefix + "_rpm")),
                   "有效" if info.get(prefix + "_rpm_valid") else "无效",
                   _signed(info.get(prefix + "_enc_delta")),
                   _signed(info.get(prefix + "_enc_total")),
                   int(info.get(prefix + "_stall_ms") or 0),
                   _signed(info.get(prefix + "_setpoint_rpm")),
                   _signed(info.get(prefix + "_loop_out")),
                   _signed(info.get(prefix + "_loop_integral"))))

    owner = OWNER_TEXT.get(info.get("owner"), str(info.get("owner", "?")))
    if info.get("last_deny") is None:
        deny = "无"
    else:
        deny = "%d(%s)" % (int(info["last_deny"]),
                           info.get("last_deny_reason", "?"))
    guard_mode = "%d(%s)" % (
        int(info.get("guard_mode") or 0),
        GUARD_MODE_TEXT.get(info.get("guard_mode_name"),
                            str(info.get("guard_mode_name", "?"))))
    link = LINK_STAGE_TEXT.get(info.get("link_stage_name"),
                               str(info.get("link_stage_name", "?")))
    common = ("owner=%s 运动许可=%s 电机使能=%s K1指令=%s K2指令=%s "
              "速度闭环=%s/%s 守卫=%s 左堵转=%s 右堵转=%s 左预算=%s 右预算=%s "
              "编码器就绪=%s 左编码器无效=%s 右编码器无效=%s 共用预算=%dms "
              "链路=%s last_deny=%s guard_mode=%s 循环上限=%drpm"
              % (owner,
                 _flag(info.get("motion_permitted")),
                 _flag(info.get("motor_enabled")),
                 _flag(info.get("k1_cmd")), _flag(info.get("k2_cmd")),
                 "使能" if info.get("speed_loop_enabled") else "停用",
                 "介入" if info.get("speed_loop_engaged") else "未介入",
                 "触发" if info.get("guard_tripped") else "正常",
                 _flag(info.get("left_stall")), _flag(info.get("right_stall")),
                 _flag(info.get("left_budget")), _flag(info.get("right_budget")),
                 _flag(info.get("encoder_ready")),
                 _flag(info.get("left_encoder_invalid")),
                 _flag(info.get("right_encoder_invalid")),
                 int(info.get("shared_budget_ms") or 0), link, deny, guard_mode,
                 int(info.get("loop_max_rpm") or 0)))
    return "；".join((wheel("左", "left"), wheel("右", "right"), common))


NVM_LOAD_TEXT = ("空白(默认)", "已加载(OK)", "旧版记录(保留未应用)",
                 "无效/脏(默认)", "扇区满(仍可读)", "满+旧版/无效",
                 "无 Flash 后端")


def format_sys_diag_summary(info: dict) -> str:
    """Compact read-only SYS_DIAG summary; raw/age/counters are diagnostics."""
    nvm = int(info.get("nvm_load_status") or 0)
    nvm_text = NVM_LOAD_TEXT[nvm] if nvm < len(NVM_LOAD_TEXT) else "状态%d" % nvm
    age = int(info.get("battery_age_ms") or 0)
    age_text = "未知" if age == 0xFFFFFFFF else "%dms" % age
    return ("SYS raw=%d key=%d mv=%d/滤波%d 年龄=%s ADC就绪=%s 校准=%s "
            "超时=%d 溢出=%d 启动错=%d rank错=%d NVM=%s 首因=0x%04X(%s) "
            "故障=0x%04X(低0x%04X) 计数=%d 启动等待=%s 稳定=%s 电源故障=%s"
            % (int(info.get("raw_bus") or 0), int(info.get("raw_key") or 0),
               int(info.get("computed_mv") or 0),
               int(info.get("filtered_mv") or 0), age_text,
               "Y" if info.get("analog_ready") else "N",
               "Y" if info.get("adc_calibrated") else "N(名义)",
               int(info.get("adc_timeout_count") or 0),
               int(info.get("adc_overrun_count") or 0),
               int(info.get("adc_start_error_count") or 0),
               int(info.get("adc_rank_error_count") or 0), nvm_text,
               int(info.get("first_fault") or 0),
               ",".join(info.get("first_fault_names") or []) or "none",
               int(info.get("faults") or 0),
               int(info.get("faults") or 0) & 0xFFFF,
               int(info.get("trip_count") or 0),
               "Y" if info.get("power_wait") else "N",
               "Y" if info.get("power_stable") else "N",
               "Y" if info.get("power_bad") else "N"))


def claim_single_instance():
    """只允许一个状态窗口；已有实例时把它提到前面并退出本进程。"""
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateMutexW.restype = wintypes.HANDLE
    handle = kernel32.CreateMutexW(None, False, MUTEX_NAME)
    if not handle:
        return None
    if ctypes.get_last_error() == ERROR_ALREADY_EXISTS:
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        hwnd = 0
        for title in (WINDOW_TITLE,) + LEGACY_WINDOW_TITLES:
            hwnd = user32.FindWindowW(None, title)
            if hwnd:
                break
        # A previous PC release (V1.5.3M1 / V1.5.3) may still be running;
        # focus that window instead of exiting silently.
        if hwnd:
            user32.ShowWindow(hwnd, 9)
            user32.SetForegroundWindow(hwnd)
        return None
    return handle


class SequenceSource:
    """Thread-safe 16-bit sequence source shared by commands and queries.

    Zero is skipped.  V1.5.3 active telemetry frames are sent with sequence 0,
    while fallback STATUS replies echo our non-zero query sequence; skipping
    zero keeps the two classes distinguishable without changing the wire format.
    """

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._value = 0

    def next(self) -> int:
        with self._lock:
            self._value = (self._value + 1) & 0xFFFF
            if self._value == 0:
                self._value = 1
            return self._value


class LatestStatus:
    """Latest decoded status snapshot shared by the reader and the UI thread."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._row = None
        self._rx = None
        self._serial = 0

    def clear(self) -> None:
        with self._lock:
            self._row = None
            self._rx = None
            self._serial += 1

    def update(self, row: dict, rx: float) -> None:
        with self._lock:
            self._row = row
            self._rx = rx
            self._serial += 1

    def snapshot(self):
        with self._lock:
            return self._row, self._rx, self._serial


class StatusEvents:
    """Turn status rows into transition events without losing transitions.

    The worker sees every decoded status frame, so telemetry coalescing in the
    UI cannot lose fault, authority, link or BLE changes.
    """

    def __init__(self) -> None:
        self._faults = None
        self._state = None
        self._owner = None
        self._estop = None
        self._degraded = None
        self._lost = None
        self._ble = None

    def observe(self, row: dict) -> list:
        events = []
        faults = int(row.get("faults") or 0)
        state = str(row.get("state", ""))
        owner = str(row.get("owner", ""))
        estop = bool(row.get("estop"))
        degraded = bool(row.get("link_degraded"))
        lost = bool(row.get("link_lost"))
        ble = bool(row.get("ble_link"))

        if self._faults is None:
            if faults:
                events.append({"kind": "fault", "faults": faults,
                               "names": list(row.get("fault_names") or []),
                               "previous": 0})
        elif faults != self._faults:
            events.append({"kind": "fault", "faults": faults,
                           "names": list(row.get("fault_names") or []),
                           "previous": self._faults})

        if self._state is not None and (state != self._state or owner != self._owner):
            events.append({"kind": "state", "state": state, "owner": owner,
                           "previous_state": self._state,
                           "previous_owner": self._owner})
        if self._estop is not None and estop != self._estop:
            events.append({"kind": "estop", "active": estop,
                           "previous": self._estop})
        if (self._degraded is not None
                and (degraded != self._degraded or lost != self._lost)):
            events.append({"kind": "link", "degraded": degraded, "lost": lost,
                           "previous_degraded": self._degraded,
                           "previous_lost": self._lost})
        if ble != self._ble:
            events.append({"kind": "ble", "connected": ble,
                           "previous": self._ble})

        self._faults = faults
        self._state = state
        self._owner = owner
        self._estop = estop
        self._degraded = degraded
        self._lost = lost
        self._ble = ble
        return events


class DataWorker(threading.Thread):
    """Continuous receive worker for the V1.5.4 PC host.

    - reads every available byte and feeds one Decoder with real monotonic ms;
    - parses every frame in each chunk (no early break after STATUS);
    - uses the MCU's active STATUS stream and only sends bounded, low-rate
      STATUS queries when no active stream has appeared (initial 200 ms) or an
      active stream has been silent for 1.5 s;
    - publishes only the latest snapshot to the UI and queues command, version,
      health, V1.5.4 motor-diagnostic/build-info and transition events
      separately. The new queries are issued by the UI only after VERSION
      advertises feature bits 13/14, so old firmware is never probed.
    """

    def __init__(self, link, out: queue.Queue, latest=None, sequences=None,
                 demo: bool = False) -> None:
        super().__init__(daemon=True)
        self._link = link
        self._out = out
        self._demo = demo
        self._stop = threading.Event()
        self._latest = latest if latest is not None else LatestStatus()
        self._sequences = sequences if sequences is not None else SequenceSource()
        self._events = StatusEvents()
        self._started_at = 0.0
        self._last_status_rx = 0.0
        self._last_active_rx = 0.0
        self._last_status_query = 0.0
        self._seen_active = False
        self._in_fallback = False
        self._pending_queries = {}
        self._recent_queries = {}
        self._version_received = False
        self._version_attempts = 0
        self._warn_last = {}
        self.dropped_events = 0
        self._t0 = time.monotonic()

    # -- lifecycle --------------------------------------------------------
    def stop(self) -> None:
        self._stop.set()

    def _emit(self, kind, payload=None) -> None:
        try:
            self._out.put_nowait((kind, payload))
        except queue.Full:
            self.dropped_events += 1

    def _warn(self, key: str, message: str, interval: float = 1.0) -> None:
        now = time.monotonic()
        last = self._warn_last.get(key)
        if last is None or now - last >= interval:
            self._warn_last[key] = now
            self._emit("warn", message)

    # -- fallback query policy -------------------------------------------
    def _expire_queries(self, now: float) -> None:
        cutoff = now - QUERY_MATCH_WINDOW_S
        for seq, sent in list(self._pending_queries.items()):
            if sent < cutoff:
                self._pending_queries.pop(seq, None)
                self._recent_queries[seq] = sent
        for seq, sent in list(self._recent_queries.items()):
            if sent < cutoff:
                self._recent_queries.pop(seq, None)

    def _send_status_query(self, now: float) -> None:
        seq = self._sequences.next()
        self._pending_queries[seq] = now
        self._last_status_query = now
        self._link.write(Frame(STATUS, seq).encode())

    def _maybe_requests(self, now: float) -> None:
        self._expire_queries(now)
        if self._seen_active:
            if now - self._last_active_rx >= ACTIVE_TIMEOUT_S:
                if not self._in_fallback:
                    self._in_fallback = True
                    self._emit("warn", "主动遥测超时，切换 STATUS 查询回退")
                if now - self._last_status_query >= FALLBACK_INTERVAL_S:
                    self._send_status_query(now)
        else:
            if self._last_status_rx == 0.0:
                due = (now - self._started_at >= INITIAL_QUERY_DELAY_S
                       and now - self._last_status_query >= FALLBACK_INTERVAL_S)
            else:
                due = now - self._last_status_query >= FALLBACK_INTERVAL_S
            if due:
                self._send_status_query(now)

    def _check_silence(self, now: float) -> None:
        if self._last_status_rx == 0.0:
            silent = now - self._started_at
        else:
            silent = now - self._last_status_rx
        if silent >= 2.0:
            self._warn("no_status",
                       "已超过 2 s 未收到状态帧；仍在回退查询", 2.0)

    # -- frame handling ---------------------------------------------------
    def _handle_frame(self, frame) -> None:
        kind = frame.kind
        if kind == HEALTH_REPLY and len(frame.payload) >= 16:
            self._emit("blepin", frame.payload[15])
        elif kind == VERSION_REPLY and len(frame.payload) >= 9:
            try:
                info = decode_version(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_version", "VERSION 帧解码失败：%s" % exc)
                return
            self._version_received = True
            self._emit("version", info)
        elif kind == MOTOR_DIAG_REPLY:
            try:
                info = decode_motor_diag(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_motor_diag", "MOTOR_DIAG 帧解码失败：%s" % exc)
                return
            self._emit("motor_diag", info)
        elif kind == BUILD_INFO_REPLY:
            try:
                info = decode_build_info(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_build_info", "BUILD_INFO 帧解码失败：%s" % exc)
                return
            self._emit("build_info", info)
        elif kind == SYS_DIAG_REPLY:
            try:
                info = decode_sys_diag(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_sys_diag", "SYS_DIAG 帧解码失败：%s" % exc)
                return
            self._emit("sys_diag", info)
        elif kind in (ACK, NAK):
            try:
                info = decode_ack(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_ack", "ACK/NAK 帧解码失败：%s" % exc)
                return
            self._emit("ack", info)
        elif kind == STATUS_REPLY:
            try:
                row = decode_status(frame)
            except Exception as exc:                       # noqa: BLE001
                self._warn("decode_status", "STATUS 帧解码失败：%s" % exc)
                return
            now = time.monotonic()
            seq = frame.sequence
            query_reply = seq in self._pending_queries or seq in self._recent_queries
            if seq in self._pending_queries:
                sent = self._pending_queries.pop(seq)
                self._recent_queries[seq] = sent
            self._last_status_rx = now
            if not query_reply:
                self._last_active_rx = now
                if not self._seen_active:
                    self._seen_active = True
                if self._in_fallback:
                    self._in_fallback = False
                    self._emit("warn", "主动遥测已恢复")
            self._latest.update(row, now)
            for ev in self._events.observe(row):
                self._emit("status_event", ev)

    # -- main loop --------------------------------------------------------
    def run(self) -> None:
        decoder = Decoder()
        if self._demo:
            while not self._stop.is_set():
                self._latest.update(self._demo_row(), time.monotonic())
                time.sleep(POLL_INTERVAL)
            return

        self._started_at = time.monotonic()
        next_version = self._started_at
        next_health = self._started_at + HEALTH_FIRST_S
        try:
            while not self._stop.is_set():
                now = time.monotonic()
                if (not self._version_received and self._version_attempts < 3
                        and now >= next_version):
                    self._link.write(Frame(MSG_VERSION, self._sequences.next()).encode())
                    self._version_attempts += 1
                    next_version = now + VERSION_RETRY_S
                if now >= next_health:
                    self._link.write(Frame(MSG_HEALTH, self._sequences.next()).encode())
                    next_health = now + HEALTH_INTERVAL_S
                self._maybe_requests(now)

                chunk = self._link.read(READ_CAPACITY)
                if not chunk:
                    self._check_silence(time.monotonic())
                    # A transport that returns immediately empty must not spin.
                    time.sleep(0.001)
                    continue
                now_ms = int(time.monotonic() * 1000)
                for frame in decoder.feed(chunk, now_ms):
                    self._handle_frame(frame)
                self._check_silence(time.monotonic())
        except Exception as exc:                           # noqa: BLE001
            self._emit("error", str(exc))
            return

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
        ("left_cmd", "左轮指令", "‰"),
        ("right_cmd", "右轮指令", "‰"),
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
        self.queue: queue.Queue = queue.Queue(maxsize=EVENT_QUEUE_MAX)
        self.latest = LatestStatus()
        self._sequences = SequenceSource()
        self._applied_serial = 0
        self._last_chart_at = 0.0
        self.history: list[float] = []
        self.vars: dict[str, tk.StringVar] = {}
        self._connecting = False
        self.fw_tuple = None
        self.profile = None
        self._features = 0
        self._caps = {"motor_diag": False, "build_info": False, "sys_diag": False}
        self._build_version = None
        self._build_auto_requested = False
        self._diag_auto_requested = False
        self._sysdiag_auto_requested = False
        self._capability_notice_sent = False
        self._motion = None
        self._motion_after = None
        self._labels: dict[int, str] = {}
        self._pc_armed = False
        self._armed_since = 0.0
        self._stop_at = 0.0
        self._build()
        self.master.protocol("WM_DELETE_WINDOW", self._on_close)
        self.after(REFRESH_MS, self._drain)
        if demo:
            self._start_demo()

    def _build(self) -> None:
        self.master.title(WINDOW_TITLE)
        self.master.geometry("1120x960")
        self.master.minsize(1040, 900)
        self.pack(fill="both", expand=True)
        self.columnconfigure(0, weight=1)
        self.rowconfigure(5, weight=1)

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
        ttk.Label(bar, text="数值刷新 %d ms · 曲线 %d ms" % (REFRESH_MS, CHART_MS),
                  font=FONT).pack(side="right")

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

        diag = ttk.LabelFrame(
            self, text="电机诊断（只读；V1.5.4+ 且 VERSION 功能位 bit13 时可用）",
            padding=4)
        diag.grid(row=4, column=0, sticky="ew", pady=(6, 0))
        self.diag_btn = ttk.Button(diag, text="查询电机诊断",
                                   command=self._request_motor_diag, state="disabled")
        self.diag_btn.pack(side="left")
        self.diag_var = tk.StringVar(value="电机诊断：--")
        ttk.Label(diag, textvariable=self.diag_var, font=FONT_SMALL,
                  foreground="#333333").pack(side="left", padx=8)
        # SYS_DIAG is a second, independent read-only line (V1.5.4.2 bit15).
        self.sysdiag_var = tk.StringVar(value="SYS_DIAG：--")
        ttk.Label(diag, textvariable=self.sysdiag_var, font=FONT_SMALL,
                  foreground="#555555").pack(side="left", padx=8)

        low = ttk.Frame(self)
        low.grid(row=5, column=0, sticky="nsew", pady=(8, 0))
        low.columnconfigure(0, weight=3)
        low.columnconfigure(1, weight=2)
        low.rowconfigure(0, weight=1)
        chart = ttk.LabelFrame(low, text="电池电压趋势（最近 120 点）", padding=6)
        chart.grid(row=0, column=0, sticky="nsew")
        self.canvas = tk.Canvas(chart, background="#fbfbfb", highlightthickness=0, height=160)
        self.canvas.pack(fill="both", expand=True)

        right = ttk.LabelFrame(low, text="事件", padding=6)
        right.grid(row=0, column=1, sticky="nsew", padx=(8, 0))
        self.log = tk.Text(right, height=10, font=FONT, state="disabled",
                           background="#ffffff", relief="flat", wrap="word")
        self.log.pack(fill="both", expand=True)

        foot = ttk.Frame(self)
        foot.grid(row=6, column=0, sticky="ew", pady=(8, 0))
        ttk.Button(foot, text="清空事件", command=self._clear_log).pack(side="left")
        self.footer_var = tk.StringVar(value=self._footer_text())
        ttk.Label(foot, textvariable=self.footer_var,
                  font=FONT_SMALL, foreground="#666666").pack(side="right")

    # ------------------------------------------------- firmware / v1.5.4
    def _set_diag_enabled(self, enabled: bool) -> None:
        self.diag_btn.configure(state="normal" if enabled else "disabled")

    def _footer_text(self) -> str:
        build = (" · 固件完整版本 %s" % self._build_version) \
            if self._build_version else ""
        return ("链路：USART1 PA9/PA10 · 115200 8N1 · 协议 0x10%s · 上位机 %s · 有线遥控"
                % (build, PC_VERSION))

    def _reset_firmware_state(self) -> None:
        """Drop firmware identity/feature state so a reconnect starts clean."""
        self.fw_version.set("固件 --")
        self.fw_tuple = None
        self.profile = None
        self._features = 0
        self._caps = {"motor_diag": False, "build_info": False, "sys_diag": False}
        self._build_version = None
        self._build_auto_requested = False
        self._diag_auto_requested = False
        self._sysdiag_auto_requested = False
        self._capability_notice_sent = False
        self._set_diag_enabled(False)
        self.diag_var.set("电机诊断：--")
        self.sysdiag_var.set("SYS_DIAG：--")
        self.footer_var.set(self._footer_text())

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
        self._stop_at = 0.0
        self._cancel_keepalive()
        self._labels.clear()
        self._clear_events()
        self.latest.clear()
        self._applied_serial = 0
        self._last_chart_at = 0.0
        self._reset_firmware_state()
        self.connect_btn.configure(text="断开", state="normal")
        self._start_worker()
        self.status_var.set("已连接 %s" % port)
        self.status_label.configure(foreground="#1f6f3f")
        self._log("已连接 %s @ %s" % (port, self.baud_var.get()))

    def _start_demo(self) -> None:
        self._clear_events()
        self.latest.clear()
        self._applied_serial = 0
        self._last_chart_at = 0.0
        self._reset_firmware_state()
        self._start_worker()
        self.connect_btn.configure(text="断开")
        self.status_var.set("演示模式")
        self.status_label.configure(foreground="#7a4b00")
        self._log("演示模式：数据为本地生成")

    def _start_worker(self) -> None:
        self.worker = DataWorker(self.link, self.queue, self.latest,
                                 self._sequences, demo=self.demo)
        self.worker.start()

    def _clear_events(self) -> None:
        while True:
            try:
                self.queue.get_nowait()
            except queue.Empty:
                break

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
        self._reset_firmware_state()
        self._labels.clear()
        self._clear_events()
        self.latest.clear()
        self._applied_serial = 0
        self._last_chart_at = 0.0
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
        deadline = time.monotonic() + EVENT_BUDGET_S
        processed = 0
        disconnected = False
        while processed < MAX_EVENTS_PER_TICK and time.monotonic() < deadline:
            try:
                kind, payload = self.queue.get_nowait()
            except queue.Empty:
                break
            processed += 1
            try:
                alive = self._handle_event(kind, payload)
            except Exception as exc:                       # noqa: BLE001
                self._log("事件处理异常：%s" % exc)
                alive = True
            if not alive:
                disconnected = True
                break
        if not disconnected:
            row, _rx, serial = self.latest.snapshot()
            if row is not None and serial != self._applied_serial:
                self._applied_serial = serial
                try:
                    self._apply(row)
                except Exception as exc:                   # noqa: BLE001
                    self._log("状态更新异常：%s" % exc)
        self.after(REFRESH_MS, self._drain)

    def _handle_event(self, kind: str, payload) -> bool:
        if kind == "warn":
            self._log(payload)
        elif kind == "version":
            self.fw_tuple = (payload["major"], payload["minor"], payload["patch"])
            self.profile = payload["profile"]
            self._features = int(payload.get("features") or 0)
            self._caps = capabilities(self._features)
            self.fw_version.set("固件 %s · %s · 协议 0x%02X · 功能 %s"
                                % (payload["version"], payload["profile"],
                                   payload["protocol"],
                                   ",".join(payload["feature_names"]) or "-"))
            self._log("固件 %s · %s · 协议 0x%02X"
                      % (payload["version"], payload["profile"],
                         payload["protocol"]))
            self._apply_firmware_capabilities()
        elif kind == "motor_diag":
            self._show_motor_diag(payload)
        elif kind == "build_info":
            self._show_build_info(payload)
        elif kind == "sys_diag":
            self._show_sys_diag(payload)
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
                    reason = "硬故障锁存：排除后按 PE3 清除，再 ARM"
                self._log("%s：%s（code %d）" % (prefix, reason, payload["code"]))
                if label == "MOTOR_DIAG":
                    self.diag_var.set("电机诊断：固件拒绝（%s）" % reason)
        elif kind == "status_event":
            self._handle_status_event(payload)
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
        elif kind == "error":
            self._log("错误：" + str(payload))
            self._disconnect()
            return False
        else:
            self._log("未知事件：" + str(kind))
        return True

    # -------------------------------------------------- V1.5.4 diagnostics
    def _apply_firmware_capabilities(self) -> None:
        """Query new diagnostics only when VERSION advertises bits 13/14/15.

        V1.5.3 and older report neither bit, so they are never probed with an
        unknown command; the button stays disabled and the UI degrades cleanly.
        """
        motor_diag = bool(self._caps.get("motor_diag"))
        build_info = bool(self._caps.get("build_info"))
        sys_diag = bool(self._caps.get("sys_diag"))
        self._set_diag_enabled(motor_diag)
        if motor_diag:
            if self.link is not None and not self._diag_auto_requested:
                self._diag_auto_requested = True
                self.diag_var.set("电机诊断：已请求，等待应答…")
                self._write(MSG_MOTOR_DIAG, label="MOTOR_DIAG")
            elif self.link is None:
                self.diag_var.set("电机诊断：未连接")
        else:
            self.diag_var.set("电机诊断：当前固件不支持（需 V1.5.4+ 功能位 bit13）")
        if build_info and self.link is not None and not self._build_auto_requested:
            self._build_auto_requested = True
            self._write(MSG_BUILD_INFO, label="BUILD_INFO")
        if sys_diag and self.link is not None and not self._sysdiag_auto_requested:
            self._sysdiag_auto_requested = True
            self.sysdiag_var.set("SYS_DIAG：已请求，等待应答…")
            self._write(MSG_SYS_DIAG, label="SYS_DIAG")
        if (not motor_diag and not build_info and not sys_diag
                and not self._capability_notice_sent):
            self._capability_notice_sent = True
            self._log("当前固件未提供电机诊断/完整版本查询"
                      "（VERSION 功能位 bit13/bit14/bit15 未置位），已跳过")

    def _show_motor_diag(self, info: dict) -> None:
        self.diag_var.set(format_motor_diag_summary(info))
        self._log("电机诊断：" + format_motor_diag_detail(info))

    def _show_build_info(self, info: dict) -> None:
        version = str(info.get("version") or "")
        if not version:
            self._log("完整版本应答为空（BUILD_INFO）")
            return
        self._build_version = version
        self.footer_var.set(self._footer_text())
        self._log("固件完整版本：%s" % version)

    def _show_sys_diag(self, info: dict) -> None:
        self.sysdiag_var.set(format_sys_diag_summary(info))
        self._log("系统诊断：" + format_sys_diag_summary(info))

    def _handle_status_event(self, ev: dict) -> None:
        kind = ev.get("kind")
        if kind == "fault":
            faults = int(ev.get("faults") or 0)
            if faults:
                self._log("故障 0x%08X (%s)" % (faults,
                                                ",".join(ev.get("names") or ["?"])))
            else:
                self._log("故障已清除")
        elif kind == "state":
            self._log("状态：%s/%s → %s/%s" % (
                STATE_TEXT.get(ev.get("previous_state"), ev.get("previous_state")),
                OWNER_TEXT.get(ev.get("previous_owner"), ev.get("previous_owner")),
                STATE_TEXT.get(ev.get("state"), ev.get("state")),
                OWNER_TEXT.get(ev.get("owner"), ev.get("owner"))))
        elif kind == "link":
            if ev.get("lost") and not ev.get("previous_lost"):
                self._log("链路丢失")
            elif not ev.get("lost") and ev.get("previous_lost"):
                self._log("链路已恢复")
            if ev.get("degraded") and not ev.get("previous_degraded"):
                self._log("链路降级")
            elif not ev.get("degraded") and ev.get("previous_degraded"):
                self._log("链路降级已恢复")
        elif kind == "ble":
            self._log("蓝牙已连接" if ev.get("connected") else "蓝牙未连接")
        elif kind == "estop":
            if ev.get("active"):
                self._log("急停触发（仅显示）" if self._fw_relaxed() else "急停触发（联锁）")
            else:
                self._log("急停恢复")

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
        if mv is not None:
            now = time.monotonic()
            if now - self._last_chart_at >= CHART_MS / 1000.0:
                self._last_chart_at = now
                self.history.append(mv / 1000.0)
                del self.history[:-HISTORY]
                self._draw()
        relaxed = self._fw_relaxed()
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
            estop = "急停触发（联锁）" if row.get("estop") else "急停正常"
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
            recovery = bool(self._caps.get("sys_diag"))
            if recovery and raw_state == "fault":
                hint = ("硬故障锁存：排除后按 PE3 清除再 ARM；电源/急停为实时"
                        "联锁，恢复后无需 PE3")
            elif recovery and raw_state == "estop":
                hint = "PE2 实时急停：闭合后自动回待机（不自动 ARM、无需 PE3）"
            elif recovery and raw_state == "standby":
                hint = "STANDBY：电源有效稳定即可 ARM；上电/普通 STOP/急停释放无需 PE3"
            elif row.get("reenable_pending"):
                hint = "再使能已确认（60 s 内有效），可以 ARM"
            elif raw_state in ("estop", "fault"):
                hint = "急停/故障锁存：排除后按 PE3 再使能"
            elif raw_state == "standby":
                # STATUS has no explicit reenable_required bit. V1.5.4 requires
                # PE3 after boot/hard fault/link/estop, but not after a normal
                # STOP or soft fault, so the UI must not demand PE3 blindly.
                hint = "STANDBY：普通 STOP/软故障可直接 ARM；上电/硬故障/断链/急停恢复需先按 PE3"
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
        """V1.5.2/V1.5.3 only: e-stop was display-only, PE3 not needed to arm.
        V1.5.4 restored PE2/PE3; older and newer firmware use the strict UI."""
        return (self.fw_tuple is not None
                and (1, 5, 2) <= self.fw_tuple < (1, 5, 4))

    def _next_sequence(self) -> int:
        return self._sequences.next()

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

    def _request_motor_diag(self) -> None:
        """Manual read-only MOTOR_DIAG query, gated on VERSION bit13."""
        if not self._caps.get("motor_diag"):
            self._log("当前固件不支持电机诊断（需 V1.5.4+ 且 VERSION 功能位 bit13=1）")
            return
        if self.link is None:
            self._log("未连接：忽略发送")
            return
        self.diag_var.set("电机诊断：已请求，等待应答…")
        self._write(MSG_MOTOR_DIAG, label="MOTOR_DIAG")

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
