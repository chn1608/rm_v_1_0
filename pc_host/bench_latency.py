# -*- coding: utf-8 -*-
"""V1.5.3M1 software-path latency benchmark with a virtual MCU.

This harness is deliberately hardware-free:
  * it imports the selected PC host (baseline V1.5.3 or M1) in its own process,
  * runs the real Tk GUI and the real DataWorker against a virtual serial link,
  * emulates a V1.5.3 RUN MCU (active STATUS at 50 ms, VERSION/HEALTH/STATUS
    queries, ARM, SERVO with 8 us/5 ms ramp, MOTION keepalive replies),
  * records monotonic timestamps for command send, ACK decode/log, status
    decode, UI apply and simulated pulse-target arrival.

It never opens a serial port and never drives hardware.  The numbers are a
software-path comparison, not a physical servo/mechanical measurement.

Run (M1 current):
    python bench_latency.py --pc-host . --out m1.json
Run against the verified V1.5.3 PC tool in a separate worktree:
    git worktree add ..\\rm_v_1_0_servo_base v1.5.3-servo-pass-20261214
    python bench_latency.py --pc-host ..\\rm_v_1_0_servo_base\\pc_host --out base.json

Assumptions (not read from a live board): active STATUS every 50 ms, default
servo slew 8 us/5 ms, safe target range 1240..1760 us.  The owner still has to
measure real serial/mechanical response on the hardware.
"""
from __future__ import annotations

import argparse
import json
import math
import random
import statistics
import sys
import threading
import time
from pathlib import Path


# ---------------------------------------------------------------- helpers
def pct(values, p):
    if not values:
        return None
    values = sorted(values)
    if len(values) == 1:
        return values[0]
    pos = (len(values) - 1) * p / 100.0
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return values[lo]
    return values[lo] + (values[hi] - values[lo]) * (pos - lo)


def summary(values):
    values = [v for v in values if v is not None]
    if not values:
        return {"n": 0, "median_ms": None, "p95_ms": None, "max_ms": None}
    return {
        "n": len(values),
        "median_ms": round(statistics.median(values) * 1000.0, 2),
        "p95_ms": round(pct(values, 95) * 1000.0, 2),
        "max_ms": round(max(values) * 1000.0, 2),
    }


def summary_ms(values):
    """Same as summary(), for values that are already in milliseconds."""
    values = [v for v in values if v is not None]
    if not values:
        return {"n": 0, "median_ms": None, "p95_ms": None, "max_ms": None}
    return {
        "n": len(values),
        "median_ms": round(statistics.median(values), 2),
        "p95_ms": round(pct(values, 95), 2),
        "max_ms": round(max(values), 2),
    }


def pick_targets(count, seed=1531):
    """Safe bench targets used only inside the virtual MCU."""
    pool = [1240, 1500, 1760] + list(range(1260, 1750, 10))
    pool = sorted(set(pool))
    rng = random.Random(seed)
    rng.shuffle(pool)
    # Guarantee the first three cover the owner's +23.4 deg sample and zero.
    chosen = [1760, 1500, 1240]
    for v in pool:
        if len(chosen) >= count:
            break
        if v not in chosen:
            chosen.append(v)
    return chosen[:count]


# ------------------------------------------------------------ virtual link
class SimLink:
    """Serial transport look-alike: blocking 50 ms read, one byte when idle."""

    def __init__(self, mcu, proto):
        self.mcu = mcu
        self.p = proto
        self._buf = bytearray()
        self._cv = threading.Condition()
        self._closed = False
        self._write_lock = threading.Lock()
        self._decoder = proto.Decoder()
        self.write_times = []

    def write(self, payload: bytes) -> int:
        with self._write_lock:
            payload = bytes(payload)
            t = time.monotonic()
            self.write_times.append((t, payload))
            for frame in self._decoder.feed(payload, int(t * 1000.0)):
                self.mcu.handle(frame, t)
            return len(payload)

    def read(self, capacity: int = 64) -> bytes:
        with self._cv:
            if not self._buf:
                self._cv.wait(timeout=0.05)
                if not self._buf:
                    return b""
                # Same behaviour as SerialLink when in_waiting == 0: read(1).
                b = bytes(self._buf[:1])
                del self._buf[:1]
                return b
            n = min(len(self._buf), max(1, capacity))
            data = bytes(self._buf[:n])
            del self._buf[:n]
            return data

    def enqueue(self, data: bytes) -> None:
        with self._cv:
            if self._closed:
                return
            self._buf.extend(data)
            self._cv.notify_all()

    def close(self) -> None:
        with self._cv:
            self._closed = True
            self._cv.notify_all()


# ------------------------------------------------------------- virtual MCU
class VirtualMCU:
    def __init__(self, proto, telemetry_period=0.05, start_delay=0.0):
        self.p = proto
        self.telemetry_period = telemetry_period
        self.start_delay = start_delay
        self._lock = threading.RLock()
        self._link = None
        self._stop = threading.Event()
        self._thread = None
        self._t0 = time.monotonic()

        self.state = "standby"
        self.owner = "none"
        self.session = 0
        self.arm_count = 0
        self.faults = 0

        self.servo_target_us = 1500.0
        self.servo_out_us = 1500.0
        self.servo_target_mdeg = 0
        self._ramp_expected_at = None
        self._last_servo_cmd = None

        self.left = 0
        self.right = 0

        self.marker = 0
        self.marker_info = {}
        self.status_sends = []
        self.commands = []
        self.acks = []
        self.servo_commands = []

        self._next_telemetry = self._t0 + start_delay + telemetry_period
        self._telemetry_on = True

    # -- timing -----------------------------------------------------------
    def _ramp_rate(self):
        return 8.0 / 0.005  # 1600 us/s from the V1.5.3 default

    def _update_ramp(self, now):
        if self._last_servo_cmd is None:
            return
        dt = now - self._last_servo_cmd
        if dt <= 0:
            return
        self._last_servo_cmd = now
        step = self._ramp_rate() * dt
        if self.servo_out_us < self.servo_target_us:
            self.servo_out_us = min(self.servo_target_us, self.servo_out_us + step)
        elif self.servo_out_us > self.servo_target_us:
            self.servo_out_us = max(self.servo_target_us, self.servo_out_us - step)

    def _set_servo_target(self, pulse, now):
        self._update_ramp(now)
        old_out = self.servo_out_us
        self.servo_target_us = float(pulse)
        self.servo_target_mdeg = int(round((pulse - 1500.0) * 90.0))
        self.servo_out_us = old_out
        self._last_servo_cmd = now
        # Analytic default-slew arrival time, recorded separately from PC latency.
        self._ramp_expected_at = now + abs(self.servo_target_us - old_out) / self._ramp_rate()

    # -- frames -----------------------------------------------------------
    def attach(self, link):
        self._link = link

    def start(self):
        if self._thread is not None:
            return
        self._thread = threading.Thread(target=self._telemetry_loop, daemon=True)
        self._thread.start()

    def stop(self):
        self._stop.set()

    def _telemetry_loop(self):
        next_at = self._next_telemetry
        while not self._stop.is_set():
            now = time.monotonic()
            if now >= next_at:
                if self._telemetry_on:
                    self.send_status(None, now)
                next_at += self.telemetry_period
                if next_at < now - self.telemetry_period:
                    next_at = now + self.telemetry_period
                continue
            time.sleep(min(max(0.0, next_at - now), 0.002))

    def _status_payload(self, now):
        state = self.p.STATES.index(self.state)
        owner = self.p.OWNERS.index(self.owner)
        active = self.state == "remote" and self.owner == "pc"
        flags = self.p.FLAG_BATTERY | self.p.FLAG_PC
        if self.state == "remote":
            flags |= self.p.FLAG_POWER
        if active:
            flags |= self.p.FLAG_MOTION
        flags2 = self.p.FLAG2_ENCODER | self.p.FLAG2_NVM
        self._update_ramp(now)
        out_us = int(round(self.servo_out_us))
        decideg = int(round(self.servo_target_mdeg / 10.0))
        uptime = int(now - self._t0)
        values = dict(
            layout=2, state=state, owner=owner, flags=flags,
            left_cmd=self.left, right_cmd=self.right,
            left_out=0 if self.left == 0 else self.left,
            right_out=0 if self.right == 0 else self.right,
            servo_us=out_us, servo_decideg=decideg,
            battery_mv=14800, current_ma=0, faults=self.faults,
            uptime_s=uptime, good=self.marker, bad=0, loop_us=120,
            battery_src=self.p.SOURCES.index("measured"),
            current_src=self.p.SOURCES.index("absent"),
            rpm_left=0, rpm_right=0,
            k1_mv=self.p.ABSENT_MV, k2_mv=self.p.ABSENT_MV,
            stall_ms=0, flags2=flags2, health=0x1F,
        )
        return self.p.STATUS_LAYOUT.pack(*values.values()), out_us, self.servo_target_mdeg

    def _encode(self, kind, seq, payload, now):
        return self.p.Frame(kind, seq, payload).encode()

    def _send(self, kind, seq, payload, now):
        wire = self._encode(kind, seq, payload, now)
        self._link.enqueue(wire)
        return wire

    def send_status(self, query_seq, now=None):
        if self._link is None:
            return
        if now is None:
            now = time.monotonic()
        with self._lock:
            payload, out_us, target_mdeg = self._status_payload(now)
            marker = self.marker
            self.marker += 1
            seq = 0 if query_seq is None else int(query_seq) & 0xFFFF
            info = {
                "marker": marker,
                "t": now,
                "is_active": query_seq is None,
                "seq": seq,
                "target_mdeg": target_mdeg,
                "out_us": out_us,
                "query": query_seq,
            }
            self.marker_info[marker] = info
            wire = self._encode(self.p.STATUS_REPLY, seq, payload, now)
            self._link.enqueue(wire)
            info["t_send"] = time.monotonic()
            self.status_sends.append(info)

    def _reply_ack(self, seq, code=0, detail=0):
        body = bytes([code]) + int(detail & 0xFFFFFFFF).to_bytes(4, "little")
        kind = self.p.ACK if code == 0 else self.p.NAK
        wire = self._encode(kind, int(seq) & 0xFFFF, body, time.monotonic())
        self._link.enqueue(wire)
        self.acks.append({"t": time.monotonic(), "kind": "ACK" if code == 0 else "NAK",
                          "seq": int(seq) & 0xFFFF, "code": code})

    def handle(self, frame, t):
        with self._lock:
            self.commands.append({"t": t, "kind": frame.kind,
                                  "seq": frame.sequence, "payload": bytes(frame.payload)})
            kind = frame.kind
            if kind == self.p.STATUS:
                self.send_status(frame.sequence, t)
            elif kind == self.p.MSG_VERSION:
                payload = bytes([1, 5, 3, 3, 0x10]) + (2).to_bytes(4, "little") + \
                          (0x1F37).to_bytes(3, "little")
                self._send(self.p.VERSION_REPLY, frame.sequence, payload, t)
            elif kind == self.p.MSG_HEALTH:
                payload = (1).to_bytes(4, "little") + (0).to_bytes(4, "little") + \
                          (0).to_bytes(4, "little") + (120).to_bytes(2, "little") + \
                          bytes([self.p.STATES.index(self.state), 0x02, 0x1F, 0x00]) + \
                          (1).to_bytes(2, "little")
                self._send(self.p.HEALTH_REPLY, frame.sequence, payload, t)
            elif kind == self.p.MSG_ARM:
                if self.state in ("standby", "fault", "estop") or \
                   (self.state == "remote" and self.owner == "pc"):
                    if not (self.state == "remote" and self.owner == "pc"):
                        self.state = "remote"
                        self.owner = "pc"
                        self.session += 1
                        self.arm_count += 1
                    self._reply_ack(frame.sequence, 0, self.session)
                else:
                    self._reply_ack(frame.sequence, 6)
            elif kind == self.p.MSG_DISARM:
                self.state = "standby"
                self.owner = "none"
                self.left = 0
                self.right = 0
                self._reply_ack(frame.sequence, 0)
            elif kind == self.p.MSG_STOP:
                self.state = "standby"
                self.owner = "none"
                self.left = 0
                self.right = 0
                self._reply_ack(frame.sequence, 0)
            elif kind == self.p.MSG_PING:
                self._reply_ack(frame.sequence, 0)
            elif kind == self.p.MSG_MOTION:
                if self.state == "remote" and self.owner == "pc" and len(frame.payload) == 4:
                    self.left = int.from_bytes(frame.payload[:2], "little", signed=True)
                    self.right = int.from_bytes(frame.payload[2:4], "little", signed=True)
                    self._send(self.p.MOTION_REPLY, frame.sequence, bytes(frame.payload), t)
                else:
                    self._reply_ack(frame.sequence, 5)
            elif kind == self.p.MSG_SERVO:
                if self.state == "remote" and self.owner == "pc" and len(frame.payload) == 2:
                    pulse = int.from_bytes(frame.payload[:2], "little")
                    if 500 <= pulse <= 2500:
                        self._set_servo_target(pulse, t)
                        self.servo_commands.append({
                            "t": t, "pulse": pulse, "target_mdeg": self.servo_target_mdeg,
                            "ramp_expected_at": self._ramp_expected_at, "seq": frame.sequence,
                        })
                        self._reply_ack(frame.sequence, 0)
                    else:
                        self._reply_ack(frame.sequence, 2)
                else:
                    self._reply_ack(frame.sequence, 5)
            else:
                self._reply_ack(frame.sequence, 3)


# --------------------------------------------------------------- harness
class Harness:
    def __init__(self, pc_host: Path, out: Path, samples: int, interval: float,
                 tail: float = 2.5, verbose: bool = False):
        self.pc_host = pc_host
        self.out = out
        self.samples = samples
        self.interval = interval
        self.tail = tail
        self.verbose = verbose
        sys.path.insert(0, str(pc_host))
        import protocol as proto
        import gui
        self.p = proto
        self.gui = gui

        self.root = gui.tk.Tk()
        self.root.geometry("1120x900+80+40")
        self.app = gui.App(self.root, demo=False)
        self.decoded = []
        self.ack_decoded = []
        self.applies = []
        self.logs = []
        self.sample_records = []
        self.arm_attempts = []
        self.armed_at = None
        self.finished_at = None
        self.finish_reason = None
        self._finished = False
        self.pre_finish = {}

        self.targets = pick_targets(samples)
        self.mcu = VirtualMCU(proto, telemetry_period=0.05)
        self.link = SimLink(self.mcu, proto)
        self.mcu.attach(self.link)

        self._wrap_gui()
        self._wire_schedule()

    def _wrap_gui(self):
        # Instrument module-level decoders used by the worker.
        orig_decode_status = self.gui.decode_status
        orig_decode_ack = self.gui.decode_ack

        def wrapped_status(frame):
            row = orig_decode_status(frame)
            t = time.monotonic()
            row["_bench_rx"] = t
            self.decoded.append({
                "t": t,
                "marker": row.get("good_frames"),
                "target_mdeg": row.get("servo_mdeg"),
                "servo_us": row.get("servo_us"),
                "seq": frame.sequence,
            })
            return row

        def wrapped_ack(frame):
            info = orig_decode_ack(frame)
            t = time.monotonic()
            info["_bench_rx"] = t
            self.ack_decoded.append({
                "t": t, "seq": info.get("sequence"), "ok": info.get("ok"),
                "code": info.get("code"), "reason": info.get("reason"),
            })
            return info

        self.gui.decode_status = wrapped_status
        self.gui.decode_ack = wrapped_ack

        orig_apply = self.app._apply

        def wrapped_apply(row):
            orig_apply(row)
            t = time.monotonic()
            # Read the actual displayed StringVars; both V1.5.3 and M1 keep
            # these keys even though M1 changes only the formatting.
            angle_text = self.app.vars["servo_mdeg"].get()
            pulse_text = self.app.vars["servo_us"].get()
            frame_marker = row.get("_bench_frame")
            if frame_marker is None:
                frame_marker = row.get("good_frames")
            self.applies.append({
                "t": t,
                "marker": row.get("good_frames"),
                "rx": row.get("_bench_rx"),
                "target_mdeg": row.get("servo_mdeg"),
                "servo_us": row.get("servo_us"),
                "angle_text": angle_text,
                "pulse_text": pulse_text,
                "state": row.get("state"),
                "owner": row.get("owner"),
                "faults": row.get("faults"),
            })

        self.app._apply = wrapped_apply

        orig_log = self.app._log

        def wrapped_log(message):
            self.logs.append({"t": time.monotonic(), "message": message})
            orig_log(message)

        self.app._log = wrapped_log

    def _wire_schedule(self):
        self.root.after(600, self._arm_once)
        self.root.after(90000, lambda: self._finish("hard_timeout"))

    def _arm_once(self):
        self.arm_attempts.append({"t": time.monotonic()})
        self.app._remote_command(self.gui.MSG_ARM, hint="已发送 ARM", label="ARM")
        self.root.after(900, self._check_arm)

    def _check_arm(self):
        if self._finished:
            return
        mcu_ready = self.mcu.state == "remote" and self.mcu.owner == "pc"
        ui_ready = (self.app.state_var.get() == "远程"
                    and self.app.owner_var.get() == "PC")
        if mcu_ready and ui_ready:
            self.armed_at = time.monotonic()
            self.root.after(350, self._start_samples)
        elif len(self.arm_attempts) < 5:
            self._arm_once()
        else:
            self._finish("arm_failed")

    def _start_samples(self):
        if self._finished:
            return
        self.root.after(0, lambda: self._sample(0))

    def _sample(self, index):
        if self._finished:
            return
        if index >= len(self.targets):
            self.root.after(int(self.tail * 1000), lambda: self._finish("completed"))
            return
        target = self.targets[index]
        self.app.servo_scale.set(target)
        t_rel = time.monotonic()
        target_mdeg = int(round((target - 1500) * 90))
        self.sample_records.append({
            "index": index, "target_us": target, "target_mdeg": target_mdeg,
            "t_release": t_rel,
        })
        self.app._servo_release(None)
        self.root.after(int(self.interval * 1000), lambda: self._sample(index + 1))

    def _finish(self, reason):
        if self._finished:
            return
        self._finished = True
        self.finish_reason = reason
        self.finished_at = time.monotonic()
        self.pre_finish = {
            "state_var": self.app.state_var.get(),
            "owner_var": self.app.owner_var.get(),
            "mcu_state": self.mcu.state,
            "mcu_owner": self.mcu.owner,
            "worker_alive": bool(self.app.worker and self.app.worker.is_alive()),
            "logs_tail": [x["message"] for x in self.logs[-25:]],
            "commands_by_kind": {},
        }
        for c in self.mcu.commands:
            k = hex(c["kind"])
            self.pre_finish["commands_by_kind"][k] = self.pre_finish["commands_by_kind"].get(k, 0) + 1
        # Stop producing traffic, then close the GUI session (this sends STOP).
        self.mcu.stop()
        try:
            self.app._disconnect()
        except Exception:
            pass
        self.root.after(150, self._write_and_quit)

    def _write_and_quit(self):
        result = self._analyse()
        self.out.parent.mkdir(parents=True, exist_ok=True)
        self.out.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
        print(json.dumps({
            "pc_host": str(self.pc_host),
            "finish_reason": result["finish_reason"],
            "arm_attempts": result["arm_attempts"],
            "command_latency_ms": result["command_latency_ms"],
            "ui_update_hz": result["ui_update_hz"],
            "ui_apply_latency_ms": result["ui_apply_latency_ms"],
            "active_expected": result["active_frames"]["expected"],
            "active_decoded": result["active_frames"]["decoded"],
            "active_applied": result["active_frames"]["applied"],
            "keepalive": result["keepalive"],
            "out": str(self.out),
        }, ensure_ascii=False, indent=2))
        try:
            self.root.destroy()
        except Exception:
            pass

    def run(self):
        self.mcu.start()
        self.app._on_opened("SIM", self.link)
        self.root.mainloop()
        return self.out

    # ------------------------------------------------------------ analysis
    def _analyse(self):
        start = self.armed_at or (self.sample_records[0]["t_release"] if self.sample_records else self.finished_at)
        end = self.finished_at
        sample_rows = []
        for s in self.sample_records:
            target_us = s["target_us"]
            target_mdeg = s["target_mdeg"]
            t_rel = s["t_release"]
            # The virtual MCU logs each received SERVO frame.
            cmds = [c for c in self.mcu.servo_commands
                    if c["pulse"] == target_us and c["t"] >= t_rel - 0.005]
            cmd = min(cmds, key=lambda c: c["t"]) if cmds else None
            t_cmd = cmd["t"] if cmd else None
            seq = cmd["seq"] if cmd else None

            ack_dec = None
            if seq is not None:
                a = [x for x in self.ack_decoded if x["seq"] == seq and x["ok"]
                     and x["t"] >= t_cmd]
                ack_dec = min(a, key=lambda x: x["t"]) if a else None

            ack_log = None
            if ack_dec is not None:
                logs_ack = [x for x in self.logs if x["message"].startswith("ACK SERVO")
                            and x["t"] >= ack_dec["t"] - 0.001]
                if logs_ack:
                    ack_log = min(logs_ack, key=lambda x: x["t"])

            dec_target = [x for x in self.decoded
                          if x["target_mdeg"] == target_mdeg and x["t"] >= (t_cmd or t_rel)]
            dec_target = min(dec_target, key=lambda x: x["t"]) if dec_target else None

            send_target = [x for x in self.mcu.status_sends
                           if x["target_mdeg"] == target_mdeg and x["t"] >= (t_cmd or t_rel)]
            send_target = min(send_target, key=lambda x: x["t"]) if send_target else None

            applies_target = [x for x in self.applies
                              if x["target_mdeg"] == target_mdeg
                              and x["t"] >= (t_cmd or t_rel)
                              and (x["rx"] is None or x["rx"] >= (t_cmd or t_rel))]
            apply_target = min(applies_target, key=lambda x: x["t"]) if applies_target else None

            applies_pulse = [x for x in self.applies
                             if x["servo_us"] == target_us
                             and x["t"] >= (t_cmd or t_rel)
                             and (x["rx"] is None or x["rx"] >= (t_cmd or t_rel))]
            apply_pulse = min(applies_pulse, key=lambda x: x["t"]) if applies_pulse else None

            send_pulse = [x for x in self.mcu.status_sends
                          if x["out_us"] == target_us and x["t"] >= (t_cmd or t_rel)]
            send_pulse = min(send_pulse, key=lambda x: x["t"]) if send_pulse else None

            ramp_at = cmd["ramp_expected_at"] if cmd else None
            row = {
                "index": s["index"], "target_us": target_us, "target_mdeg": target_mdeg,
                "t_release": t_rel,
                "send_cmd_ms": None if t_cmd is None else (t_cmd - t_rel) * 1000,
                "ack_decode_ms": None if not ack_dec else (ack_dec["t"] - t_rel) * 1000,
                "ack_log_ms": None if not ack_log else (ack_log["t"] - t_rel) * 1000,
                "first_target_send_ms": None if not send_target else (send_target["t"] - t_rel) * 1000,
                "first_target_decode_ms": None if not dec_target else (dec_target["t"] - t_rel) * 1000,
                "ui_target_ms": None if not apply_target else (apply_target["t"] - t_rel) * 1000,
                "decode_to_ui_target_ms": None if not (dec_target and apply_target)
                                          else (apply_target["t"] - dec_target["t"]) * 1000,
                "send_to_decode_target_ms": None if not (send_target and dec_target)
                                             else (dec_target["t"] - send_target["t"]) * 1000,
                "ui_pulse_ms": None if not apply_pulse else (apply_pulse["t"] - t_rel) * 1000,
                "pulse_send_ms": None if not send_pulse else (send_pulse["t"] - t_rel) * 1000,
                "ramp_sim_ms": None if ramp_at is None else (ramp_at - t_rel) * 1000,
                "angle_text": apply_target["angle_text"] if apply_target else None,
                "ok_target_decoded": dec_target is not None,
                "ok_target_displayed": apply_target is not None,
                "ok_ack_decoded": ack_dec is not None,
            }
            sample_rows.append(row)

        def col(name):
            return [r[name] for r in sample_rows if r[name] is not None]

        # Active status frames in the measurement window.
        active_in_window = [x for x in self.mcu.status_sends
                            if x["is_active"] and start <= x["t"] <= end]
        active_markers = {x["marker"] for x in active_in_window}
        decoded_active = {x["marker"] for x in self.decoded
                          if x["marker"] in active_markers and start <= x["t"] <= end}
        applied_window = [x for x in self.applies
                          if x["marker"] is not None and start <= x["t"] <= end]
        applied_markers = {x["marker"] for x in applied_window}
        applied_active = {m for m in applied_markers if m in active_markers}
        apply_lat = [x["t"] - x["rx"] for x in applied_window if x["rx"] is not None]
        active_apply_lat = [
            x["t"] - x["rx"] for x in applied_window
            if x["rx"] is not None and x["marker"] in active_markers
        ]
        duplicate_markers = len(applied_window) - len(applied_markers)
        applied_marker_list = [x["marker"] for x in applied_window]
        # Missing = expected active frames minus unique active markers shown.
        ui_hz = None
        if end and start and end > start:
            ui_hz = round(len(applied_window) / (end - start), 2)

        # Keepalive MOTION commands during the armed window.
        motions = [c for c in self.mcu.commands
                   if c["kind"] == self.p.MSG_MOTION and start <= c["t"] <= end]
        gaps = [b["t"] - a["t"] for a, b in zip(motions, motions[1:])]
        max_gap = max(gaps) if gaps else 0.0

        # Query counts in the window, to show fallback traffic.
        query_status = [c for c in self.mcu.commands
                        if c["kind"] == self.p.STATUS and start <= c["t"] <= end]
        query_version = [c for c in self.mcu.commands
                         if c["kind"] == self.p.MSG_VERSION and start <= c["t"] <= end]
        query_health = [c for c in self.mcu.commands
                        if c["kind"] == self.p.MSG_HEALTH and start <= c["t"] <= end]

        metrics = {
            "send_cmd_ms": summary_ms(col("send_cmd_ms")),
            "ack_decode_ms": summary_ms(col("ack_decode_ms")),
            "ack_log_ms": summary_ms(col("ack_log_ms")),
            "first_target_send_ms": summary_ms(col("first_target_send_ms")),
            "first_target_decode_ms": summary_ms(col("first_target_decode_ms")),
            "ui_target_ms": summary_ms(col("ui_target_ms")),
            "decode_to_ui_target_ms": summary_ms(col("decode_to_ui_target_ms")),
            "send_to_decode_target_ms": summary_ms(col("send_to_decode_target_ms")),
            "ui_pulse_ms": summary_ms(col("ui_pulse_ms")),
            "pulse_send_ms": summary_ms(col("pulse_send_ms")),
            "ramp_sim_ms": summary_ms(col("ramp_sim_ms")),
            "samples": len(sample_rows),
            "target_decoded": sum(1 for r in sample_rows if r["ok_target_decoded"]),
            "target_displayed": sum(1 for r in sample_rows if r["ok_target_displayed"]),
            "ack_decoded": sum(1 for r in sample_rows if r["ok_ack_decoded"]),
        }

        return {
            "version": "simulated (no serial port, no hardware)",
            "pc_host": str(self.pc_host),
            "scenario": {
                "samples": self.samples,
                "interval_s": self.interval,
                "active_status_period_s": self.mcu.telemetry_period,
                "labels": "PC controls simulated servo; no real motion",
                "targets_us": self.targets,
            },
            "finish_reason": self.finish_reason,
            "pre_finish": self.pre_finish,
            "arm_attempts": len(self.arm_attempts),
            "measurement_window_s": round((end - start), 3) if start and end else None,
            "command_latency_ms": metrics,
            "ui_update_hz": ui_hz,
            "ui_apply_latency_ms": summary(apply_lat),
            "ui_active_apply_latency_ms": summary(active_apply_lat),
            "active_frames": {
                "expected": len(active_in_window),
                "decoded": len(decoded_active),
                "applied": len(applied_active),
                "coalesced_or_missing": len(active_markers) - len(applied_active),
                "duplicate_applies": duplicate_markers,
            },
            "applied_total": len(applied_window),
            "applied_unique": len(applied_markers),
            "keepalive": {
                "motion_frames": len(motions),
                "max_gap_ms": round(max_gap * 1000.0, 1),
                "gaps_gt_200ms": sum(1 for g in gaps if g > 0.2),
            },
            "queries": {
                "status": len(query_status),
                "version": len(query_version),
                "health": len(query_health),
            },
            "sample_rows": sample_rows,
            "marker_counts": {
                "status_sent": len(self.mcu.status_sends),
                "status_decoded": len(self.decoded),
                "applies": len(self.applies),
                "logs": len(self.logs),
            },
        }


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pc-host", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--samples", type=int, default=40)
    ap.add_argument("--interval", type=float, default=0.8)
    ap.add_argument("--tail", type=float, default=2.5)
    args = ap.parse_args()
    h = Harness(args.pc_host.resolve(), args.out.resolve(), args.samples, args.interval,
                tail=args.tail)
    h.run()


if __name__ == "__main__":
    main()
