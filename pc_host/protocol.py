"""chen_bot_v_1_0 protocol, V1.5.4.2.

Framing (unchanged since V1.0, shared with the firmware and the Android app):

    A5 5A | version(0x10) | type | length | seq(LE u16) | payload | CRC16(LE)
    CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no xorout.

The status payload grew from 36 to 48 bytes in V1.5.0 (layout 2). The decoder
accepts both, because refusing an older frame is how a monitoring tool ends up
unusable after a rollback. The layout must stay identical to
`snapshot_encode_status()` in `Firmware/Service/snapshot.c` and to
docs/PROTOCOL.md.

V1.5.4 adds two read-only queries without changing the frame version, the
STATUS layout or any earlier decoder. V1.5.4.2 adds SYS_DIAG (bit15):

    0x0F MOTOR_DIAG -> 0x8F, 64-byte layout 1 (motor diagnostic snapshot)
    0x12 BUILD_INFO -> 0x92, 16-byte layout 1 (full version / iteration string)
    0x13 SYS_DIAG -> 0x93, 64-byte layout 1 (ADC raw/age/counters, NVM status,
          first fault, startup/power state; read-only)

Hosts must gate those queries on the VERSION feature bits 0x2000/0x4000, so a
V1.5.3 (or older) firmware simply never receives them.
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
MOTOR_DIAG_REPLY = 0x8F
BUILD_INFO_REPLY = 0x92
SYS_DIAG_REPLY = 0x93
MSG_PARAM_SAVE = 0x0D   # V1.5.0: persist the parameter block
MSG_MOTOR_DIAG = 0x0F   # V1.5.4: read-only motor diagnostic snapshot
MSG_BUILD_INFO = 0x12   # V1.5.4: full version / iteration string
MSG_SYS_DIAG = 0x13     # V1.5.4.2: read-only system/ADC/NVM diagnostics
ACK = 0x90
NAK = 0x91

STATUS_LAYOUT = struct.Struct("<BBBBhhhhHhHHIIHHHBBhhHHHBB")
STATUS_LAYOUT_V1 = struct.Struct("<BBBBhhhhHhHHIIHHHBB")
STATUS_BYTES = STATUS_LAYOUT.size        # 48
STATUS_BYTES_V1 = STATUS_LAYOUT_V1.size  # 36

# 0x8F layout 1, 64 bytes. Offsets 42/44 (setpoint rpm) are signed i16: a
# reverse speed-loop target is negative.
MOTOR_DIAG_LAYOUT = struct.Struct("<BBBBhhhhHHbbBBhhhhiiHHHhhhhiiHHBB")
MOTOR_DIAG_BYTES = MOTOR_DIAG_LAYOUT.size        # 64
MOTOR_DIAG_LAYOUT_VERSION = 1

# 0x92 layout 1, 16 bytes: u8 layout, u8 length, 12 ASCII bytes, u16 reserved.
BUILD_INFO_LAYOUT = struct.Struct("<BB12sH")
BUILD_INFO_BYTES = BUILD_INFO_LAYOUT.size        # 16
BUILD_INFO_LAYOUT_VERSION = 1
BUILD_INFO_VERSION_MAX = 12

# 0x93 layout 1, 64 bytes (see snapshot_encode_sys_diag). Offsets 20..35 are
# signed; computed/filtered are i32. No value is a scope measurement.
SYS_DIAG_LAYOUT = struct.Struct("<BBBBBBBBHHHHHHiiiiIIIHIHHHHH")
SYS_DIAG_BYTES = SYS_DIAG_LAYOUT.size
SYS_DIAG_LAYOUT_VERSION = 1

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
               "encoder", "relay", "nvm", "motor")

ACK_CODES = {0: "ok", 1: "denied", 2: "range", 3: "unknown", 4: "length",
             5: "not-armed", 6: "state", 7: "reenable"}

# 0xFFFF in STATUS offsets 40/42 means "sense channel not fitted" (V3.2 C01).
ABSENT_MV = 0xFFFF

FEATURE_NAMES = {0x0001: "actuation", 0x0002: "encoder", 0x0004: "estop",
                 0x0008: "relay-fb", 0x0010: "param-nvm", 0x0020: "iwdg",
                 0x0040: "current", 0x0080: "servo-fb", 0x0100: "ble",
                 0x0200: "pc-uart", 0x0400: "lcd", 0x0800: "keys",
                 0x1000: "imu", 0x2000: "motor-diag", 0x4000: "build-info",
                 0x8000: "sys-diag"}

# V1.5.4 optional query capabilities advertised in the VERSION feature u24.
FEATURE_MOTOR_DIAG = 0x2000
FEATURE_BUILD_INFO = 0x4000
FEATURE_SYS_DIAG = 0x8000

MOTOR_DIAG_LAST_DENY_NONE = 0xFF
LINK_STAGES = ("ok", "degraded", "lost")
GUARD_MODES = {0: "disabled", 2: "per-wheel+shared"}

# 0x8F flags (offset 1).
MOTOR_FLAG_MOTION_PERMITTED = 0x01
MOTOR_FLAG_MOTOR_ENABLED = 0x02
MOTOR_FLAG_K1_CMD = 0x04
MOTOR_FLAG_K2_CMD = 0x08
MOTOR_FLAG_SPEED_LOOP_ENABLED = 0x10
MOTOR_FLAG_SPEED_LOOP_ENGAGED = 0x20
MOTOR_FLAG_LEFT_RPM_VALID = 0x40
MOTOR_FLAG_RIGHT_RPM_VALID = 0x80

# 0x8F flags3 (offset 18).
MOTOR_GUARD_TRIPPED = 0x01
MOTOR_LEFT_STALL = 0x02
MOTOR_RIGHT_STALL = 0x04
MOTOR_LEFT_BUDGET = 0x08
MOTOR_RIGHT_BUDGET = 0x10
MOTOR_ENCODER_READY = 0x20
MOTOR_LEFT_ENCODER_INVALID = 0x40
MOTOR_RIGHT_ENCODER_INVALID = 0x80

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


def capabilities(features: int) -> dict:
    """Named V1.5.4 query capabilities advertised by the VERSION feature u24.

    A V1.5.3 (or older) firmware never reports 0x2000/0x4000, so both flags are
    false and the host must not send MOTOR_DIAG/BUILD_INFO to it.
    """
    features = int(features or 0)
    return dict(motor_diag=bool(features & FEATURE_MOTOR_DIAG),
                build_info=bool(features & FEATURE_BUILD_INFO),
                sys_diag=bool(features & FEATURE_SYS_DIAG))


def decode_sys_diag(frame) -> dict:
    """0x93: V1.5.4.2 read-only ADC/power/NVM/first-fault diagnostics."""
    if frame.kind != SYS_DIAG_REPLY:
        raise ValueError("invalid sys diag response")
    if len(frame.payload) != SYS_DIAG_BYTES:
        raise ValueError("invalid sys diag length %d" % len(frame.payload))
    values = SYS_DIAG_LAYOUT.unpack(frame.payload)
    (layout, flags, flags2, source, state, nvm_status, consecutive_valid,
     consecutive_invalid, raw_bus, raw_key, timeouts, overruns, start_errors,
     rank_errors, gain_milli, offset_mv, computed_mv, filtered_mv,
     battery_age_ms, first_fault, faults, trip_count, params_revision,
     vbat_min_mv, vbat_effective_max_mv, vbat_max_mv, faults_low,
     reserved) = values
    if layout != SYS_DIAG_LAYOUT_VERSION:
        raise ValueError("invalid sys diag layout %d" % layout)
    return dict(
        layout=layout,
        analog_ready=bool(flags & 0x01),
        refresh_ok=bool(flags & 0x02),
        voltage_valid=bool(flags & 0x04),
        power_ok=bool(flags & 0x08),
        power_wait=bool(flags & 0x10),
        power_stable=bool(flags & 0x20),
        power_bad=bool(flags & 0x40),
        outputs_ready=bool(flags & 0x80),
        overvoltage=bool(flags2 & 0x01),
        undervoltage=bool(flags2 & 0x02),
        adc_calibrated=bool(flags2 & 0x04),
        nvm_calibration_ignored=bool(flags2 & 0x08),
        pwm_ready=bool(flags2 & 0x10),
        analog_ready_flag=bool(flags2 & 0x20),
        nvm_ok=bool(flags2 & 0x40),
        filtered_valid=bool(flags2 & 0x80),
        source=SOURCES[source] if source < len(SOURCES) else "src-%d" % source,
        state=STATES[state] if state < len(STATES) else "state-%d" % state,
        nvm_load_status=nvm_status,
        consecutive_valid=consecutive_valid,
        consecutive_invalid=consecutive_invalid,
        raw_bus=raw_bus, raw_key=raw_key,
        adc_timeout_count=timeouts, adc_overrun_count=overruns,
        adc_start_error_count=start_errors, adc_rank_error_count=rank_errors,
        adc_gain_milli=gain_milli, adc_offset_mv=offset_mv,
        computed_mv=computed_mv, filtered_mv=filtered_mv,
        battery_age_ms=battery_age_ms,
        first_fault=first_fault, first_fault_names=fault_names(first_fault),
        faults=faults, fault_names=fault_names(faults),
        trip_count=trip_count, params_revision=params_revision,
        vbat_min_mv=vbat_min_mv,
        vbat_effective_max_mv=vbat_effective_max_mv,
        vbat_max_mv=vbat_max_mv,
        reserved=reserved,
    )


def decode_motor_diag(frame) -> dict:
    """0x8F: V1.5.4 read-only motor diagnostic snapshot (layout 1, 64 bytes).

    Offsets follow docs/PROTOCOL.md and the V1.5.4 contract. Only the length and
    the layout magic are rejected; enum fields fall back to a readable string so
    a future extension within layout 1 cannot crash the monitor.
    """
    if frame.kind != MOTOR_DIAG_REPLY:
        raise ValueError("invalid motor diag response")
    length = len(frame.payload)
    if length != MOTOR_DIAG_BYTES:
        raise ValueError("invalid motor diag length %d" % length)
    values = MOTOR_DIAG_LAYOUT.unpack(frame.payload)
    (layout, flags, owner, last_deny, left_cmd, right_cmd, left_out, right_out,
     left_pwm_ccr, right_pwm_ccr, left_dir, right_dir, flags3, link_stage,
     left_rpm, right_rpm, left_enc_delta, right_enc_delta, left_enc_total,
     right_enc_total, left_stall_ms, right_stall_ms, shared_budget_ms,
     left_setpoint_rpm, right_setpoint_rpm, left_loop_out, right_loop_out,
     left_loop_integral, right_loop_integral, loop_max_rpm, reserved0,
     guard_mode, reserved1) = values
    if layout != MOTOR_DIAG_LAYOUT_VERSION:
        raise ValueError("invalid motor diag layout %d" % layout)

    if last_deny == MOTOR_DIAG_LAST_DENY_NONE:
        deny = None
        deny_reason = "none"
    else:
        deny = last_deny
        deny_reason = ACK_CODES.get(last_deny, "code-%d" % last_deny)
    return dict(
        layout=layout,
        motion_permitted=bool(flags & MOTOR_FLAG_MOTION_PERMITTED),
        motor_enabled=bool(flags & MOTOR_FLAG_MOTOR_ENABLED),
        k1_cmd=bool(flags & MOTOR_FLAG_K1_CMD),
        k2_cmd=bool(flags & MOTOR_FLAG_K2_CMD),
        speed_loop_enabled=bool(flags & MOTOR_FLAG_SPEED_LOOP_ENABLED),
        speed_loop_engaged=bool(flags & MOTOR_FLAG_SPEED_LOOP_ENGAGED),
        left_rpm_valid=bool(flags & MOTOR_FLAG_LEFT_RPM_VALID),
        right_rpm_valid=bool(flags & MOTOR_FLAG_RIGHT_RPM_VALID),
        owner=OWNERS[owner] if owner < len(OWNERS) else str(owner),
        last_deny=deny,
        last_deny_reason=deny_reason,
        left_cmd=left_cmd,
        right_cmd=right_cmd,
        left_out=left_out,
        right_out=right_out,
        left_pwm_ccr=left_pwm_ccr,
        right_pwm_ccr=right_pwm_ccr,
        left_dir=left_dir,
        right_dir=right_dir,
        guard_tripped=bool(flags3 & MOTOR_GUARD_TRIPPED),
        left_stall=bool(flags3 & MOTOR_LEFT_STALL),
        right_stall=bool(flags3 & MOTOR_RIGHT_STALL),
        left_budget=bool(flags3 & MOTOR_LEFT_BUDGET),
        right_budget=bool(flags3 & MOTOR_RIGHT_BUDGET),
        encoder_ready=bool(flags3 & MOTOR_ENCODER_READY),
        left_encoder_invalid=bool(flags3 & MOTOR_LEFT_ENCODER_INVALID),
        right_encoder_invalid=bool(flags3 & MOTOR_RIGHT_ENCODER_INVALID),
        link_stage=link_stage,
        link_stage_name=(LINK_STAGES[link_stage] if link_stage < len(LINK_STAGES)
                         else "stage-%d" % link_stage),
        left_rpm=left_rpm,
        right_rpm=right_rpm,
        left_enc_delta=left_enc_delta,
        right_enc_delta=right_enc_delta,
        left_enc_total=left_enc_total,
        right_enc_total=right_enc_total,
        left_stall_ms=left_stall_ms,
        right_stall_ms=right_stall_ms,
        shared_budget_ms=shared_budget_ms,
        left_setpoint_rpm=left_setpoint_rpm,
        right_setpoint_rpm=right_setpoint_rpm,
        left_loop_out=left_loop_out,
        right_loop_out=right_loop_out,
        left_loop_integral=left_loop_integral,
        right_loop_integral=right_loop_integral,
        loop_max_rpm=loop_max_rpm,
        reserved=(reserved0, reserved1),
        guard_mode=guard_mode,
        guard_mode_name=GUARD_MODES.get(guard_mode, "mode-%d" % guard_mode),
    )


def decode_build_info(frame) -> dict:
    """0x92: V1.5.4 full version / iteration string (layout 1, 16 bytes)."""
    if frame.kind != BUILD_INFO_REPLY:
        raise ValueError("invalid build info response")
    length = len(frame.payload)
    if length != BUILD_INFO_BYTES:
        raise ValueError("invalid build info length %d" % length)
    layout, text_length, raw, reserved = BUILD_INFO_LAYOUT.unpack(frame.payload)
    if layout != BUILD_INFO_LAYOUT_VERSION:
        raise ValueError("invalid build info layout %d" % layout)
    if text_length > BUILD_INFO_VERSION_MAX:
        raise ValueError("invalid build info version length %d" % text_length)
    try:
        # The declared length owns the string; the rest of the 12-byte field is
        # NUL padding and deliberately ignored on read.
        version = raw[:text_length].decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError("invalid build info version text") from exc
    return dict(layout=layout, length=text_length,
                version=version.rstrip("\x00"), reserved=reserved)
