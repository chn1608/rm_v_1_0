"""V1.5.4.4 wired single-wheel motor pilot logic (no hardware imports).

The actual serial CLI lives in motor_debug.py. This module is deliberately
testable with a fake write callback and fake clock. It never assumes a session
is armed locally: every non-zero command requires a fresh STATUS frame showing
remote/PC ownership and motion_permitted. STOP is always available and clears
local intent immediately.
"""
from __future__ import annotations

import struct
import threading
import time

MOTOR_DIAG = 0x0F
MOTOR_DIAG_REPLY = 0x8F
MOTOR_DIAG_BYTES = 64
DIAG_VERSION = 1

CAUSE_NAMES = {
    0: "none", 1: "ok", 2: "not-armed", 3: "owner-mismatch",
    4: "motion-rejected", 5: "power-wait", 6: "voltage-invalid",
    7: "voltage-range", 8: "estop", 9: "motor-latch",
    10: "pwm-not-ready", 11: "driver-fail", 12: "feedback",
    13: "motion-timeout", 14: "ble-isolated", 15: "output-budget",
}


def _u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def _i16(b, o):
    return struct.unpack_from("<h", b, o)[0]


def _u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def decode_motor_diag(payload: bytes) -> dict:
    if len(payload) != MOTOR_DIAG_BYTES:
        raise ValueError("motor diag length %d, expected %d" %
                         (len(payload), MOTOR_DIAG_BYTES))
    flags1 = payload[44]
    feedback = payload[45]
    flags2 = payload[50]
    return {
        "version": payload[0],
        "profile": payload[1],
        "state": payload[2],
        "owner": payload[3],
        "faults": _u32(payload, 4),
        "cause": payload[8],
        "cause_name": CAUSE_NAMES.get(payload[8], "unknown"),
        "detail": payload[9],
        "wheel": payload[10],
        "first_owner": payload[11],
        "first_seq": _u16(payload, 12),
        "first_ms": _u32(payload, 14),
        "left_req": _i16(payload, 18),
        "right_req": _i16(payload, 20),
        "left_cmd": _i16(payload, 22),
        "right_cmd": _i16(payload, 24),
        "left_out": _i16(payload, 26),
        "right_out": _i16(payload, 28),
        "left_ccr": _u16(payload, 30),
        "right_ccr": _u16(payload, 32),
        "left_dir": struct.unpack_from("<b", payload, 34)[0],
        "right_dir": struct.unpack_from("<b", payload, 35)[0],
        "power_stage": payload[36],
        "power_want": payload[37],
        "voltage_valid": bool(payload[38]),
        "power_ok": bool(payload[39]),
        "voltage_mv": _u16(payload, 40),
        "voltage_age_ms": _u16(payload, 42),
        "armed": bool(flags1 & 0x01),
        "motor_enabled": bool(flags1 & 0x02),
        "pwm_ready": bool(flags1 & 0x04),
        "estop_monitored": bool(flags1 & 0x08),
        "estop_active": bool(flags1 & 0x10),
        "estop_configured": bool(flags1 & 0x20),
        "speed_loop": bool(flags1 & 0x40),
        "encoder_ready": bool(flags1 & 0x80),
        "rpm_valid_left": bool(feedback & 0x01),
        "rpm_valid_right": bool(feedback & 0x02),
        "rpm_left": _i16(payload, 46),
        "rpm_right": _i16(payload, 48),
        "gate_now": bool(flags2 & 0x01),
        "power_ready": bool(flags2 & 0x02),
        "chassis_stall": bool(flags2 & 0x04),
        "diag_valid": bool(flags2 & 0x08),
        "diag_pending": bool(flags2 & 0x10),
        "session": _u32(payload, 52),
        "uptime_s": _u32(payload, 56),
        "version_code": _u32(payload, 60),
    }


def diag_text(d: dict) -> str:
    return (
        "cause=%s(%d) detail=%d wheel=%s first_seq=%d "
        "req=(%d,%d) cmd=(%d,%d) out=(%d,%d) ccr=(%d,%d) "
        "stage=%d estop(mon=%s act=%s cfg=%s) v=%s/%s %dmV age=%dms "
        "gate=%s motor_en=%s armed=%s rpm=(%d,%d) valid=(%s,%s)"
        % (d["cause_name"], d["cause"], d["detail"], d["wheel"],
           d["first_seq"], d["left_req"], d["right_req"],
           d["left_cmd"], d["right_cmd"], d["left_out"], d["right_out"],
           d["left_ccr"], d["right_ccr"], d["power_stage"],
           d["estop_monitored"], d["estop_active"], d["estop_configured"],
           d["voltage_valid"], d["power_ok"], d["voltage_mv"],
           d["voltage_age_ms"], d["gate_now"], d["motor_enabled"],
           d["armed"], d["rpm_left"], d["rpm_right"],
           d["rpm_valid_left"], d["rpm_valid_right"])
    )


class MotorPilot:
    """Small state machine around explicit timed/hold jog commands.

    It does not implement ARM itself; the CLI sends ARM only on explicit user
    input. It does not reconnect, retry a failed write, or continue after a
    stale/non-permitted status.
    """

    def __init__(self, write, now=time.monotonic, status_timeout=0.35,
                 period=0.10, max_hold=2.0):
        self._write = write
        self._now = now
        self._status_timeout = float(status_timeout)
        self._period = float(period)
        self._max_hold = float(max_hold)
        self._lock = threading.RLock()
        self._seq = 0
        self.status = None
        self.status_time = None
        self.intent = None          # (left, right)
        self._started = None
        self._duration = None
        self._hold = False
        self._last_send = None
        self.last_reason = ""

    def _next_seq(self):
        self._seq = (self._seq + 1) & 0xFFFF
        if self._seq == 0:
            self._seq = 1
        return self._seq

    def arm(self):
        # The caller must ask explicitly; MotorPilot never arms by itself.
        return self._write_frame(0x06, b"")

    def request_diag(self):
        return self._write_frame(MOTOR_DIAG, b"")

    def _write_frame(self, kind, payload):
        from protocol import Frame
        with self._lock:
            try:
                result = self._write(Frame(kind, self._next_seq(), payload).encode())
            except Exception:
                result = False
            return result is not False and result is not None

    def on_status(self, status: dict, now=None):
        with self._lock:
            self.status = dict(status)
            self.status_time = self._now() if now is None else float(now)

    def _fresh(self, now):
        return (self.status is not None and self.status_time is not None and
                now - self.status_time <= self._status_timeout)

    def permitted(self, now=None):
        now = self._now() if now is None else float(now)
        with self._lock:
            if not self._fresh(now) or self.status is None:
                return False
            return (self.status.get("state") == "remote" and
                    self.status.get("owner") == "pc" and
                    bool(self.status.get("motion_permitted")))

    def _send_motion(self, left, right, now):
        from protocol import Frame
        payload = struct.pack("<hh", int(left), int(right))
        try:
            result = self._write(Frame(0x08, self._next_seq(), payload).encode())
        except Exception:
            result = False
        if result is False or result is None:
            self.last_reason = "write_failed"
            self._stop_locked(now)
            return False
        self._last_send = now
        return True

    def start_jog(self, left, right, duration_ms, hold=False, now=None):
        now = self._now() if now is None else float(now)
        with self._lock:
            if not self.permitted(now):
                self.last_reason = "not_fresh_permitted_status"
                return False
            if left == 0 and right == 0:
                self.last_reason = "zero_target"
                return False
            if abs(left) > 1000 or abs(right) > 1000:
                self.last_reason = "range"
                return False
            self.intent = (int(left), int(right))
            self._started = now
            self._duration = None if hold else max(0, int(duration_ms)) / 1000.0
            self._hold = bool(hold)
            self._last_send = now
            self.last_reason = "started"
            return self._send_motion(left, right, now)

    def tick(self, now=None):
        now = self._now() if now is None else float(now)
        with self._lock:
            if self.intent is None:
                return "idle"
            if not self.permitted(now):
                self.last_reason = "status_lost_or_not_permitted"
                self._stop_locked(now)
                return "stopped"
            if self._duration is not None and now - self._started >= self._duration:
                self._release_locked(now, "complete")
                return "released"
            if self._hold and now - self._started >= self._max_hold:
                self._release_locked(now, "hold_limit")
                return "released"
            if self._last_send is None or now - self._last_send >= self._period:
                if not self._send_motion(self.intent[0], self.intent[1], now):
                    return "write_failed"
            return "active"

    def release(self, now=None):
        now = self._now() if now is None else float(now)
        with self._lock:
            if self.intent is None:
                return
            self._release_locked(now, "release")

    def _release_locked(self, now, reason):
        left, right = 0, 0
        from protocol import Frame
        try:
            result = self._write(Frame(0x08, self._next_seq(),
                                       struct.pack("<hh", left, right)).encode())
        except Exception:
            result = False
        if result is False or result is None:
            self.last_reason = "release_write_failed"
            self._stop_locked(now)
        else:
            self.last_reason = reason
        self.intent = None
        self._last_send = now

    def stop(self, now=None):
        now = self._now() if now is None else float(now)
        with self._lock:
            self._stop_locked(now)

    def _stop_locked(self, now):
        from protocol import Frame
        try:
            self._write(Frame(0x05, self._next_seq(), b"").encode())
        except Exception:
            pass
        self.intent = None
        self._last_send = now
