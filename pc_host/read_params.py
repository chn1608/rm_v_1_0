#!/usr/bin/env python3
"""Read-only V1.5.4.2 diagnostics: VERSION/STATUS/FAULTS, optional SYS_DIAG/
BUILD_INFO, and NVM parameters.

This tool is SAFE for the robot: it never sends ARM, MOTION, SERVO, PARAM_SET
or PARAM_SAVE; it only reads. Close the PC GUI (or any other owner of the COM
port) before running.

Usage:
    python read_params.py --port COM10
    python read_params.py --port COM10 --json

Why this exists: V1.5.4.2 preserves legacy/v2 NVM records but does NOT apply
them automatically; the bus uses the nominal divider until an explicit
maintenance procedure. SYS_DIAG exposes raw ADC/age/counters, first fault and
the load status without inventing a voltage. Nothing here writes NVM or arms.
"""
import argparse
import json
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import protocol  # noqa: E402

PARAM_NAMES = [
    "telemetry_ms",
    "motor_limit",
    "motor_ramp",
    "reversal_ticks",
    "servo_center_us",
    "servo_min_us",
    "servo_max_us",
    "servo_slew_us",
    "vbat_min_mv",
    "vbat_max_mv",
    "motion_timeout_ms",
    "link_timeout_ms",
    "arm_require_local",
    "vbus_gain_milli",
    "vbus_offset_mv",
    "speed_loop",
    "motor_max_rpm",
    "pid_kp",
    "pid_ki",
    "pid_kd",
    "stall_pwm",
    "stall_ms",
]

MSG_PARAM_REPLY = 0x83
MSG_PARAM_GET = 0x03
MSG_VERSION = 0x0B
MSG_STATUS = 0x02
MSG_FAULTS = 0x0C
MSG_BUILD_INFO = 0x12
MSG_SYS_DIAG = 0x13
REPLY_KINDS = {
    MSG_VERSION: 0x8B,
    MSG_STATUS: 0x82,
    MSG_FAULTS: 0x8C,
    MSG_PARAM_GET: MSG_PARAM_REPLY,
    MSG_BUILD_INFO: 0x92,
    MSG_SYS_DIAG: 0x93,
}


class Session:
    def __init__(self, link):
        self.link = link
        self.decoder = protocol.Decoder()
        self.sequence = 0

    def _drain(self, timeout_s):
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            data = self.link.read(256)
            if data:
                for frame in self.decoder.feed(data, int(time.monotonic() * 1000)):
                    yield frame
            else:
                time.sleep(0.005)

    def request(self, kind, payload=b"", timeout_s=2.0, try_all=False):
        self.sequence = (self.sequence + 1) & 0xFFFF
        if self.sequence == 0:
            self.sequence = 1
        seq = self.sequence
        frame = protocol.Frame(kind, seq, payload)
        self.link.write(frame.encode())
        expected = REPLY_KINDS[kind]
        for reply in self._drain(timeout_s):
            if reply.sequence != seq:
                continue
            if reply.kind == protocol.NAK:
                reason = reply.payload[0] if reply.payload else -1
                return ("nak", reason)
            if reply.kind == expected:
                return ("ok", reply)
            # Another reply kind from a stale sequence: ignore it and keep
            # waiting for the reply to this request.
        return ("timeout", None)


def open_link(port, baud):
    try:
        import serial  # type: ignore
    except ImportError:
        raise SystemExit("pyserial is required (python -m pip install pyserial)")
    try:
        return serial.Serial(port, baudrate=baud, timeout=0.05, write_timeout=0.5)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit("cannot open %s: %s (is the PC GUI still holding it?)" % (port, exc))


def read_version(session):
    state, reply = session.request(MSG_VERSION)
    if state != "ok":
        return {"error": "version %s" % state}
    info = protocol.decode_version(reply)
    info = dict(info)
    info["features_list"] = list(info.get("feature_names", []))
    return info


def read_status(session):
    state, reply = session.request(MSG_STATUS)
    if state != "ok":
        return {"error": "status %s" % state}
    info = dict(protocol.decode_status(reply))
    info["state_name"] = protocol.STATES[info["state"]] if isinstance(info["state"], int) else info["state"]
    info["owner_name"] = protocol.OWNERS[info["owner"]] if isinstance(info["owner"], int) else info["owner"]
    return info


def read_faults(session):
    state, reply = session.request(MSG_FAULTS)
    if state != "ok":
        return {"error": "faults %s" % state}
    if len(reply.payload) < 12:
        return {"error": "short faults reply (%d bytes)" % len(reply.payload)}
    faults, arms, trips = struct.unpack_from("<III", reply.payload, 0)
    return {"faults": faults, "fault_names": protocol.fault_names(faults),
            "arm_count": arms, "trip_count": trips}


def read_sys_diag(session):
    state, reply = session.request(MSG_SYS_DIAG)
    if state != "ok":
        return {"error": "sys_diag %s" % state}
    return protocol.decode_sys_diag(reply)


def read_build_info(session):
    state, reply = session.request(MSG_BUILD_INFO)
    if state != "ok":
        return {"error": "build_info %s" % state}
    return protocol.decode_build_info(reply)


def read_param(session, index):
    state, reply = session.request(MSG_PARAM_GET, bytes([index]))
    if state != "ok":
        return {"error": state}
    p = reply.payload
    if len(p) != 21 or p[0] != index:
        return {"error": "bad param reply len=%d id=%s" % (len(p), p[0] if p else None)}
    value, minimum, maximum, revision, klass = struct.unpack_from("<iiiii", p, 1)
    return {
        "index": index,
        "name": PARAM_NAMES[index] if index < len(PARAM_NAMES) else "?",
        "value": value,
        "min": minimum,
        "max": maximum,
        "revision": revision,
        "klass": {0: "runtime", 1: "safety", 2: "calibration"}.get(klass, str(klass)),
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", default="COM10")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--params", default="all",
                    help="comma list of indexes, or 'all' (default), or 'key'")
    ap.add_argument("--json", action="store_true", help="machine-readable output")
    args = ap.parse_args()

    if args.params == "key":
        indexes = [8, 9, 13, 14, 12, 15, 20, 21]
    elif args.params == "all":
        indexes = list(range(len(PARAM_NAMES)))
    else:
        indexes = [int(x, 0) for x in args.params.split(",")]

    link = open_link(args.port, args.baud)
    try:
        session = Session(link)
        version = read_version(session)
        caps = protocol.capabilities(version.get("features", 0)) if "error" not in version else {}
        result = {
            "port": args.port,
            "version": version,
            "status": read_status(session),
            "faults": read_faults(session),
            "sys_diag": read_sys_diag(session) if caps.get("sys_diag") else None,
            "build_info": read_build_info(session) if caps.get("build_info") else None,
            "params": [read_param(session, i) for i in indexes],
        }
    finally:
        try:
            link.close()
        except Exception:  # noqa: BLE001
            pass

    if args.json:
        print(json.dumps(result, ensure_ascii=False, indent=2, default=str))
        return

    v = result["version"]
    if "error" in v:
        print("VERSION:", v["error"])
    else:
        print("VERSION: %s  profile=%s  protocol=0x%02X  params_revision=%s" % (
            v.get("version"), v.get("profile"), v.get("protocol", 0), v.get("params_revision")))
        print("features:", ", ".join(v.get("features_list", [])))
        if result.get("build_info") and "error" not in result["build_info"]:
            print("build_version:", result["build_info"].get("version"))
        if result.get("sys_diag") and "error" not in result["sys_diag"]:
            d = result["sys_diag"]
            print("SYS_DIAG: raw=%s computed=%smV filtered=%smV age=%sms "
                  "timeouts=%s overruns=%s start_err=%s rank_err=%s nvm=%s "
                  "first=0x%04X faults=0x%08X trips=%s" % (
                      d.get("raw_bus"), d.get("computed_mv"), d.get("filtered_mv"),
                      d.get("battery_age_ms"), d.get("adc_timeout_count"),
                      d.get("adc_overrun_count"), d.get("adc_start_error_count"),
                      d.get("adc_rank_error_count"), d.get("nvm_load_status"),
                      d.get("first_fault", 0), d.get("faults", 0),
                      d.get("trip_count", 0)))
        elif result.get("sys_diag") and "error" in result["sys_diag"]:
            print("SYS_DIAG:", result["sys_diag"]["error"])
    s = result["status"]
    if "error" in s:
        print("STATUS:", s["error"])
    else:
        print("STATUS: state=%s owner=%s bus=%s mV (source=%s) faults=0x%08X%s estop=%s "
              "reenable_pending=%s encoder_ok=%s" % (
                  s.get("state_name"), s.get("owner_name"), s.get("bus_mv"), s.get("bus_source"),
                  s.get("faults", 0), (" [" + ",".join(s.get("fault_names", [])) + "]") if s.get("faults") else "",
                  s.get("estop"), s.get("reenable_pending"), s.get("encoder_ok")))
    f = result["faults"]
    if "error" in f:
        print("FAULTS:", f["error"])
    else:
        print("FAULTS: 0x%08X %s  arm_count=%d trip_count=%d" % (
            f["faults"], f["fault_names"], f["arm_count"], f["trip_count"]))
    print("PARAMS:")
    for p in result["params"]:
        if "error" in p:
            print("  [%02d] error: %s" % (p.get("index", -1), p["error"]))
        else:
            print("  [%02d] %-22s = %-12d  [%d..%d]  %-11s revision=%d" % (
                p["index"], p["name"], p["value"], p["min"], p["max"], p["klass"], p["revision"]))


if __name__ == "__main__":
    main()
