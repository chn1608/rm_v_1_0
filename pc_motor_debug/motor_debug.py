"""V1.5.4.4 wired single-wheel motor debug entry (read/write CLI, no GUI).

Reuses pc_host/protocol.py and pc_host/serial_link.py unchanged. Not an Android
replacement and not a motor safety certification. First run only with the
power stage isolated/current-limited and the owner present.

Examples:
    python motor_debug.py --list-ports
    python motor_debug.py --port COM10
    motor> arm
    motor> left 300 300
    motor> hold right 300
    motor> release
    motor> diag
    motor> stop
"""
from __future__ import annotations

import argparse
from pathlib import Path
import queue
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "pc_host"))
sys.path.insert(0, str(HERE))

from protocol import (  # noqa: E402
    ACK, NAK, MSG_ARM, MSG_MOTION, MSG_STOP, MSG_VERSION, Frame, Decoder,
    decode_ack, decode_status, decode_version, STATUS_REPLY, VERSION_REPLY,
)
from serial_link import SerialLink, list_ports  # noqa: E402
from motor_pilot import (  # noqa: E402
    MOTOR_DIAG, MOTOR_DIAG_REPLY, MotorPilot, decode_motor_diag, diag_text,
)


def status_text(s):
    if s is None:
        return "no STATUS received yet"
    return ("state=%s owner=%s motion=%s faults=0x%08X estop=%s "
            "cmd=(%d,%d) out=(%d,%d) bus=%s rpm=(%d,%d)"
            % (s.get("state"), s.get("owner"), s.get("motion_permitted"),
               int(s.get("faults", 0)), s.get("estop"),
               s.get("left_cmd"), s.get("right_cmd"),
               s.get("left_out"), s.get("right_out"),
               s.get("bus_mv"), s.get("rpm_left"), s.get("rpm_right")))


def help_text():
    return """
Commands:
  arm                      request ARM (does not start any motor)
  status                   show last STATUS
  diag                     request read-only 64-byte motor first-cause frame
  left <duty> <ms>         single-wheel timed jog (right stays 0)
  right <duty> <ms>        single-wheel timed jog (left stays 0)
  both <left> <right> <ms> timed two-wheel jog
  hold left|right <duty>   continuous jog, bounded by --hold-max-ms
  release                  send MOTION(0,0), preserving the session
  stop                     send STOP (firmware high-priority latch/power off)
  quit                     STOP then close
Duty is permille (100..1000); default max is 300 unless --allow-high-duty.
No automatic ARM, reconnect, retry or duty ramp. A non-zero command is sent
only while STATUS is fresh and shows remote/PC ownership and motion_permitted.
"""


def parse_duty(token, max_duty):
    value = int(token)
    if value < 1 or value > max_duty:
        raise ValueError("duty %d outside 1..%d" % (value, max_duty))
    return value


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--list-ports", action="store_true")
    ap.add_argument("--max-duty", type=int, default=None)
    ap.add_argument("--allow-high-duty", action="store_true")
    ap.add_argument("--hold-max-ms", type=int, default=2000)
    ap.add_argument("--status-timeout-ms", type=int, default=350)
    ap.add_argument("--period-ms", type=int, default=100)
    args = ap.parse_args()
    if args.list_ports:
        print("\n".join(list_ports()))
        return 0
    if not args.port:
        ap.error("--port is required (use --list-ports to find it)")
    if args.max_duty is None:
        args.max_duty = 1000 if args.allow_high_duty else 300
    if args.max_duty < 1 or args.max_duty > 1000:
        ap.error("--max-duty must be 1..1000")
    if args.max_duty > 300 and not args.allow_high_duty:
        ap.error("duty above 300 permille requires --allow-high-duty")
    if args.hold_max_ms < 100 or args.hold_max_ms > 5000:
        ap.error("--hold-max-ms must be 100..5000")
    if not 50 <= args.period_ms <= 150:
        ap.error("--period-ms must be 50..150 (firmware dead-man is 200 ms)")

    link = SerialLink(args.port, args.baud)
    lock = threading.Lock()

    def write(data):
        return link.write(data)

    pilot = MotorPilot(write=write, status_timeout=args.status_timeout_ms / 1000.0,
                       period=args.period_ms / 1000.0,
                       max_hold=args.hold_max_ms / 1000.0)
    decoder = Decoder()
    events = queue.Queue()
    running = True

    def reader():
        while running:
            try:
                data = link.read(64)
            except Exception as exc:  # transport removed / driver error
                events.put(("error", str(exc)))
                return
            if not data:
                continue
            for frame in decoder.feed(data, int(time.monotonic() * 1000)):
                if frame.kind == STATUS_REPLY:
                    try:
                        pilot.on_status(decode_status(frame))
                    except Exception as exc:
                        events.put(("error", "bad STATUS: %s" % exc))
                elif frame.kind in (ACK, NAK):
                    events.put(("ack", decode_ack(frame)))
                elif frame.kind == VERSION_REPLY:
                    events.put(("version", decode_version(frame)))
                elif frame.kind == MOTOR_DIAG_REPLY:
                    try:
                        events.put(("diag", decode_motor_diag(frame.payload)))
                    except Exception as exc:
                        events.put(("error", "bad MOTOR_DIAG: %s" % exc))

    def stdin_reader():
        for line in sys.stdin:
            events.put(("line", line.strip()))
        events.put(("eof", None))

    print("V1.5.4.4 wired motor debug; no automatic ARM/reconnect/retry.")
    print("duty max=%d‰ hold_max=%d ms; hardware NC1/NC2 and current limit are owner checks."
          % (args.max_duty, args.hold_max_ms))
    print("Type 'help' for commands. Keep a hand on STOP; use a current-limited bench.")
    threading.Thread(target=reader, daemon=True).start()
    threading.Thread(target=stdin_reader, daemon=True).start()
    try:
        while running:
            try:
                while True:
                    item = events.get_nowait()
                    kind, value = item
                    if kind == "line":
                        line = value
                        if not line:
                            continue
                        parts = line.split()
                        cmd = parts[0].lower()
                        if cmd == "help":
                            print(help_text())
                        elif cmd == "arm":
                            if pilot.arm():
                                print("ARM request sent; wait for ACK and remote/PC STATUS.")
                            else:
                                print("ARM write failed")
                        elif cmd == "stop":
                            pilot.stop()
                            print("STOP sent; local intent cleared.")
                        elif cmd == "status":
                            print(status_text(pilot.status))
                            print("pilot: intent=%s last=%s" %
                                  (pilot.intent, pilot.last_reason))
                        elif cmd == "diag":
                            pilot.request_diag()
                            print("MOTOR_DIAG request sent")
                        elif cmd in ("left", "right", "both"):
                            try:
                                if cmd == "both":
                                    left = parse_duty(parts[1], args.max_duty)
                                    right = parse_duty(parts[2], args.max_duty)
                                    duration = int(parts[3])
                                else:
                                    duty = parse_duty(parts[1], args.max_duty)
                                    duration = int(parts[2])
                                    left = duty if cmd == "left" else 0
                                    right = duty if cmd == "right" else 0
                                if not 1 <= duration <= 5000:
                                    raise ValueError("duration must be 1..5000 ms")
                            except (ValueError, IndexError) as exc:
                                print("bad %s command: %s" % (cmd, exc))
                            else:
                                if pilot.start_jog(left, right, duration):
                                    print("timed jog %d ms; left=%d right=%d" %
                                          (duration, left, right))
                                else:
                                    print("refused: %s\n%s" %
                                          (pilot.last_reason, status_text(pilot.status)))
                        elif cmd == "hold":
                            try:
                                if parts[1] not in ("left", "right"):
                                    raise ValueError("side must be left or right")
                                duty = parse_duty(parts[2], args.max_duty)
                            except (ValueError, IndexError) as exc:
                                print("bad hold command: %s" % exc)
                            else:
                                left = duty if parts[1] == "left" else 0
                                right = duty if parts[1] == "right" else 0
                                if pilot.start_jog(left, right, 0, hold=True):
                                    print("hold %s %d‰ for at most %d ms; type release"
                                          % (parts[1], duty, args.hold_max_ms))
                                else:
                                    print("refused: %s\n%s" %
                                          (pilot.last_reason, status_text(pilot.status)))
                        elif cmd == "release":
                            pilot.release()
                            print("MOTION(0,0) sent; intent cleared.")
                        elif cmd == "quit":
                            running = False
                            break
                        else:
                            print("unknown command; type help")
                    elif kind == "ack":
                        print("ACK" if value["ok"] else "NAK",
                              value["reason"], "seq=%d" % value["sequence"])
                    elif kind == "version":
                        print("VERSION", value)
                    elif kind == "diag":
                        print("MOTOR_DIAG", diag_text(value))
                    elif kind == "error":
                        print("LINK ERROR:", value)
                        running = False
                        break
                    elif kind == "eof":
                        running = False
                        break
            except queue.Empty:
                pass

            if not running:
                break
            pilot.tick()
            time.sleep(0.02)
    except KeyboardInterrupt:
        print("\nInterrupted; sending STOP.")
    finally:
        try:
            pilot.stop()
            time.sleep(0.08)
        finally:
            try:
                link.close()
            except Exception:
                pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
