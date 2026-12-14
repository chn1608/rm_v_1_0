"""chen_bot_v_1_0 protocol, V1.5.2.

Framing (unchanged since V1.0, shared with the firmware and the Android app):

    A5 5A | version(0x10) | type | length | seq(LE u16) | payload | CRC16(LE)
    CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout.

The status payload grew from 36 to 48 bytes in V1.5.0 (layout 2). The decoder
accepts both, because refusing an older frame is how a monitoring tool ends up
unusable after a rollback. The layout must stay identical to
`snapshot_encode_status()` in `Firmware/Service/snapshot.c` and to
docs/PROTOCOL.md.
"""
from dataclasses import dataclass
import binascii
import struct

HEADER = b"\xa5\x5a"
VERSION = 0x10          # frame version byte
MAX_PAYLOAD = 64
MSG_PING = 0x01
STATUS = 0x02
MSG_PARAM_GET = 0x03
MSG_PARAM_SET = 0x04
MSG_STOP = 0x05
MSG_ARM = 0x06
MSG_DISARM = 0x07
MSG_MOTION = 0x08
MSG_SERVO = 0x09
MSG_HEALTH = 0x0A
MSG_VERSION = 0x0B      # version query command id
MSG_FAULTS = 0x0C
STATUS_REPLY = 0x82
MOTION_REPLY = 0x88
VERSION_REPLY = 0x8B
HEALTH_REPLY = 0x8A
FAULTS_REPLY = 0x8C
MSG_PARAM_SAVE = 0x0D   # V1.5.0: persist the parameter block
ACK = 0x90
NAK = 0x91

STATUS_LAYOUT = struct.Struct("<BBBBhhhhHhHHIIHHHBBhhHHHBB")
STATUS_LAYOUT_V1 = struct.Struct("<BBBBhhhhHhHHIIHHHBB")
STATUS_BYTES = STATUS_LAYOUT.size        # 48
STATUS_BYTES_V1 = STATUS_LAYOUT_V1.size  # 36

SOURCES = ("invalid", "measured", "command", "estimated", "simulated",
           "absent", "uncalibrated", "stale")
STATES = ("boot", "self-test", "standby", "local", "remote", "fault", "estop")
OWNERS = ("none", "local", "ble", "pc")
PROFILES = {1: "SIM", 2: "BENCH", 3: "RUN"}

FLAG_MOTION = 0x01
FLAG_BATTERY = 0x02
FLAG_CURRENT = 0x04
FLAG_POWER = 0x08
FLAG_BLE = 0x10
FLAG_PC = 0x20
FLAG_K1 = 0x40
FLAG_K2 = 0x80

FLAG2_ESTOP = 0x01
FLAG2_REENABLE = 0x02
FLAG2_ENCODER = 0x04
FLAG2_LINK_DEGRADED = 0x08
FLAG2_LINK_LOST = 0x10
FLAG2_IWDG = 0x20
FLAG2_SPEED_LOOP = 0x40
FLAG2_NVM = 0x80

FAULT_NAMES = ("self-test", "interlock", "link", "timeout", "device", "estop",
               "power", "param", "comm", "watchdog", "overrun", "stall",
               "encoder", "relay", "nvm")

ACK_CODES = {0: "ok", 1: "denied", 2: "range", 3: "unknown", 4: "length",
             5: "not-armed", 6: "state", 7: "reenable"}

# 0xFFFF in STATUS offsets 40/42 means "sense channel not fitted" (V3.2 C01).
ABSENT_MV = 0xFFFF

FEATURE_NAMES = {0x0001: "actuation", 0x0002: "encoder", 0x0004: "estop",
                 0x0008: "relay-fb", 0x0010: "param-nvm", 0x0020: "iwdg",
                 0x0040: "current", 0x0080: "servo-fb", 0x0100: "ble",
                 0x0200: "pc-uart", 0x0400: "lcd", 0x0800: "keys",
                 0x1000: "imu"}

RESET_BITS = ((0x01, "power-on"), (0x02, "pin"), (0x04, "iwdg"), (0x08, "wwdg"),
              (0x10, "software"), (0x20, "brown-out"), (0x40, "panic"),
              (0x80, "low-power"))


@dataclass(frozen=True)
class Frame:
    kind: int
    sequence: int
    payload: bytes = b""

    def encode(self):
        if len(self.payload) > MAX_PAYLOAD:
            raise ValueError("payload exceeds the frame limit")
        body = struct.pack("<BBBH", VERSION, self.kind, len(self.payload), self.sequence)
        body += self.payload
        return HEADER + body + struct.pack("<H", binascii.crc_hqx(body, 0xFFFF))


class Decoder:
    def __init__(self):
        self.pending = bytearray()
        self.last_ms = None
        self.bad = 0
        self.expired = 0

    def feed(self, data, now_ms):
        for byte in data:
            if self.pending and now_ms - self.last_ms >= 100:
                self.expired += 1
                self.pending.clear()
            self.last_ms = now_ms
            self.pending.append(byte)
            while self.pending:
                buf = self.pending
                if buf[0] != 0xA5 or (len(buf) >= 2 and buf[1] != 0x5A):
                    del buf[0]
                    continue
                if len(buf) < 5:
                    break
                size = buf[4] + 9
                if buf[2] != VERSION or size > MAX_PAYLOAD + 9:
                    self.bad += 1
                    del buf[0]
                    continue
                if len(buf) < size:
                    break
                (expected,) = struct.unpack_from("<H", buf, size - 2)
                if binascii.crc_hqx(buf[2:size-2], 0xFFFF) != expected:
                    self.bad += 1
                    del buf[0]
                    continue
                result = Frame(buf[3], int.from_bytes(buf[5:7], "little"), bytes(buf[7:size-2]))
                del buf[:size]
                yield result


def fault_names(faults: int) -> list:
    return [name for bit, name in enumerate(FAULT_NAMES) if faults & (1 << bit)]


def decode_status(frame):
    if frame.kind != STATUS_REPLY:
        raise ValueError("invalid status response")
    length = len(frame.payload)
    if length == STATUS_BYTES:
        values = STATUS_LAYOUT.unpack(frame.payload)
    elif length == STATUS_BYTES_V1:
        values = STATUS_LAYOUT_V1.unpack(frame.payload) + (None, None, None, None, 0, 0, 0)
    else:
        raise ValueError("invalid status length %d" % length)

    (layout, state, owner, flags, left_cmd, right_cmd, left_out, right_out,
     servo_us, servo_decideg, battery_mv, current_ma, faults, uptime_s,
     good, bad, loop_us, battery_src, current_src,
     rpm_left, rpm_right, k1_mv, k2_mv, stall_ms, flags2, health) = values

    if state >= len(STATES) or owner >= len(OWNERS):
        raise ValueError("invalid status metadata")
    if battery_src >= len(SOURCES) or current_src >= len(SOURCES):
        raise ValueError("invalid data source")

    # The field is signed in STATUS_LAYOUT ("h"). A servo below centre reports a
    # negative angle (e.g. 1100 us -> -3600 decideg); round-tripping it through
    # "<H" raises struct.error and used to kill the polling thread.
    decideg = servo_decideg
    return dict(
        layout=layout,
        uptime_s=uptime_s,
        state=STATES[state],
        owner=OWNERS[owner],
        motion_permitted=bool(flags & FLAG_MOTION),
        power_enabled=bool(flags & FLAG_POWER),
        ble_link=bool(flags & FLAG_BLE),
        pc_link=bool(flags & FLAG_PC),
        relay_k1=bool(flags & FLAG_K1),
        relay_k2=bool(flags & FLAG_K2),
        left_cmd=left_cmd,
        right_cmd=right_cmd,
        left_out=left_out,
        right_out=right_out,
        servo_us=servo_us,
        servo_mdeg=decideg * 10,
        bus_mv=battery_mv if (flags & FLAG_BATTERY) else None,
        bus_source=SOURCES[battery_src],
        current_ma=current_ma if (flags & FLAG_CURRENT) else None,
        current_source=SOURCES[current_src],
        k1_mv=None if k1_mv == ABSENT_MV else k1_mv,
        k2_mv=None if k2_mv == ABSENT_MV else k2_mv,
        rpm_left=rpm_left,
        rpm_right=rpm_right,
        stall_ms=stall_ms,
        estop=bool(flags2 & FLAG2_ESTOP),
        reenable_pending=bool(flags2 & FLAG2_REENABLE),
        encoder_ok=bool(flags2 & FLAG2_ENCODER),
        link_degraded=bool(flags2 & FLAG2_LINK_DEGRADED),
        link_lost=bool(flags2 & FLAG2_LINK_LOST),
        watchdog_reset=bool(flags2 & FLAG2_IWDG),
        speed_loop=bool(flags2 & FLAG2_SPEED_LOOP),
        nvm_ok=bool(flags2 & FLAG2_NVM),
        health=health,
        faults=faults,
        fault_names=fault_names(faults),
        good_frames=good,
        bad_frames=bad,
        loop_max_us=loop_us,
    )


def decode_version(frame) -> dict:
    """0x8B: major, minor, patch, profile, protocol, params revision (u32),
    feature bitmap (u24)."""
    if frame.kind != VERSION_REPLY or len(frame.payload) < 9:
        raise ValueError("invalid version response")
    p = frame.payload
    features = int.from_bytes(p[9:12], "little") if len(p) >= 12 else 0
    return dict(major=p[0], minor=p[1], patch=p[2],
                version="%d.%d.%d" % (p[0], p[1], p[2]),
                profile=PROFILES.get(p[3], str(p[3])), protocol=p[4],
                params_revision=int.from_bytes(p[5:9], "little"),
                features=features,
                feature_names=[name for bit, name in sorted(FEATURE_NAMES.items())
                               if features & bit])


def decode_health(frame) -> dict:
    """0x8A: 20 bytes in V1.5.0, 16 in V1.4.2."""
    if frame.kind != HEALTH_REPLY or len(frame.payload) < 14:
        raise ValueError("invalid health response")
    p = frame.payload
    good, bad, timeouts, loop_us = struct.unpack("<IIIH", p[:14])
    return dict(good_frames=good, bad_frames=bad, timeouts=timeouts,
                loop_max_us=loop_us, state=p[14],
                ble_pins=p[15] if len(p) > 15 else 0,
                health=p[16] if len(p) > 16 else 0,
                reset_cause=p[17] if len(p) > 17 else 0,
                boot_count=int.from_bytes(p[18:20], "little") if len(p) >= 20 else 0)


def decode_ack(frame) -> dict:
    if frame.kind not in (ACK, NAK) or len(frame.payload) < 1:
        raise ValueError("invalid ack")
    code = frame.payload[0]
    detail = int.from_bytes(frame.payload[1:5], "little") if len(frame.payload) >= 5 else 0
    return dict(ok=frame.kind == ACK, code=code,
                reason=ACK_CODES.get(code, "code-%d" % code), detail=detail,
                sequence=frame.sequence)
