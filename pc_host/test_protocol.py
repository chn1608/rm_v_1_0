"""Golden-vector tests for the V1.0 framing, V1.5.0 status layout and V1.5.4
motor-diagnostic / build-info replies.

These run without hardware and without any serial dependency, so they are the
shared regression gate for STM32, Android and the PC tool.
"""
import struct
import unittest

from protocol import (Decoder, Frame, STATUS, STATUS_REPLY, STATUS_BYTES,
                      STATUS_BYTES_V1, STATUS_LAYOUT, ABSENT_MV, decode_status,
                      decode_version, decode_ack, decode_motor_diag,
                      decode_build_info, decode_sys_diag, capabilities, NAK, ACK,
                      MSG_MOTOR_DIAG, MSG_BUILD_INFO, MOTOR_DIAG_REPLY,
                      BUILD_INFO_REPLY, MOTOR_DIAG_BYTES, BUILD_INFO_BYTES,
                      MOTOR_DIAG_LAYOUT, BUILD_INFO_LAYOUT, FEATURE_MOTOR_DIAG,
                      FEATURE_BUILD_INFO, FEATURE_SYS_DIAG, SYS_DIAG_REPLY,
                      SYS_DIAG_BYTES, SYS_DIAG_LAYOUT, MSG_SYS_DIAG)


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


class FrameTests(unittest.TestCase):
    def test_status_request_vector(self):
        # Same bytes the firmware and the Android app emit for STATUS seq 0.
        self.assertEqual(Frame(STATUS, 0).encode().hex(), "a55a10020000003ef8")

    def test_motion_vector(self):
        payload = struct.pack("<hh", 120, -80)
        self.assertEqual(Frame(0x08, 7, payload).encode().hex(), "a55a10080407007800b0ff9a9b")

    def test_servo_vector(self):
        payload = struct.pack("<H", 1500)
        self.assertEqual(Frame(0x09, 3, payload).encode().hex(), "a55a1009020300dc05e751")

    def test_param_save_vector(self):
        # V1.5.0 command: persist the parameter block, no payload.
        self.assertEqual(Frame(0x0D, 1).encode().hex(), "a55a100d000100e11f")

    def test_motor_diag_request_vector(self):
        # V1.5.4 read-only query, no payload; also in shared vectors.txt.
        self.assertEqual(Frame(MSG_MOTOR_DIAG, 0x1234).encode().hex(),
                         "a55a100f0034129a3a")
        body = bytes([0x10, MSG_MOTOR_DIAG, 0x00, 0x34, 0x12])
        self.assertEqual(crc16(body), 0x3A9A)

    def test_build_info_request_vector(self):
        # V1.5.4 read-only query, no payload; also in shared vectors.txt.
        self.assertEqual(Frame(MSG_BUILD_INFO, 0x5678).encode().hex(),
                         "a55a10120078565a58")
        body = bytes([0x10, MSG_BUILD_INFO, 0x00, 0x78, 0x56])
        self.assertEqual(crc16(body), 0x585A)

    def test_crc_matches_reference(self):
        body = bytes([0x10, STATUS, 0x00, 0x00, 0x00])
        self.assertEqual(crc16(body), 0xF83E)


class DecoderTests(unittest.TestCase):
    def test_round_trip(self):
        wire = Frame(STATUS_REPLY, 42, bytes(STATUS_BYTES)).encode()
        frames = list(Decoder().feed(wire, 0))
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0].sequence, 42)

    def test_corrupted_crc_rejected(self):
        wire = bytearray(Frame(STATUS_REPLY, 1, bytes(STATUS_BYTES)).encode())
        wire[-1] ^= 0xFF
        self.assertEqual(list(Decoder().feed(bytes(wire), 0)), [])


def status_payload(**overrides):
    values = dict(layout=2, state=4, owner=2, flags=0x3B, left_cmd=120, right_cmd=-80,
                  left_out=100, right_out=-60, servo_us=1520, servo_decideg=45,
                  battery_mv=14800, current_ma=0, faults=0, uptime_s=42,
                  good=17, bad=0, loop_us=1800, battery_src=2, current_src=5,
                  rpm_left=-120, rpm_right=118, k1_mv=5000, k2_mv=16200,
                  stall_ms=0, flags2=0x02, health=0x1F)
    values.update(overrides)
    return STATUS_LAYOUT.pack(*values.values())


def motor_diag_payload(**overrides):
    """Build a 0x8F layout-1 payload from the documented byte offsets.

    Written offset-by-offset (not with protocol.MOTOR_DIAG_LAYOUT) so the test
    independently pins the contract layout, including signed setpoint rpm at
    offsets 42/44 (reverse speed-loop targets are negative).
    """
    values = dict(
        layout=1, flags=0xC3, owner=3, last_deny=0xFF,
        left_cmd=120, right_cmd=-80, left_out=100, right_out=-60,
        left_pwm_ccr=500, right_pwm_ccr=420, left_dir=1, right_dir=-1,
        flags3=0x2A, link_stage=0,
        left_rpm=120, right_rpm=118,
        left_enc_delta=12, right_enc_delta=-9,
        left_enc_total=1000, right_enc_total=-1000,
        left_stall_ms=0, right_stall_ms=35, shared_budget_ms=70,
        left_setpoint_rpm=150, right_setpoint_rpm=-200,
        left_loop_out=40, right_loop_out=-30,
        left_loop_integral=-120, right_loop_integral=240,
        loop_max_rpm=300, reserved0=0, guard_mode=2, reserved1=0,
    )
    values.update(overrides)
    raw = bytearray(MOTOR_DIAG_BYTES)
    struct.pack_into("<BBBB", raw, 0, values["layout"], values["flags"],
                     values["owner"], values["last_deny"])
    struct.pack_into("<hhhh", raw, 4, values["left_cmd"], values["right_cmd"],
                     values["left_out"], values["right_out"])
    struct.pack_into("<HH", raw, 12, values["left_pwm_ccr"],
                     values["right_pwm_ccr"])
    struct.pack_into("<bb", raw, 16, values["left_dir"], values["right_dir"])
    struct.pack_into("<BB", raw, 18, values["flags3"], values["link_stage"])
    struct.pack_into("<hhhh", raw, 20, values["left_rpm"], values["right_rpm"],
                     values["left_enc_delta"], values["right_enc_delta"])
    struct.pack_into("<ii", raw, 28, values["left_enc_total"],
                     values["right_enc_total"])
    struct.pack_into("<HHH", raw, 36, values["left_stall_ms"],
                     values["right_stall_ms"], values["shared_budget_ms"])
    struct.pack_into("<hh", raw, 42, values["left_setpoint_rpm"],
                     values["right_setpoint_rpm"])
    struct.pack_into("<hh", raw, 46, values["left_loop_out"],
                     values["right_loop_out"])
    struct.pack_into("<ii", raw, 50, values["left_loop_integral"],
                     values["right_loop_integral"])
    struct.pack_into("<HH", raw, 58, values["loop_max_rpm"], values["reserved0"])
    struct.pack_into("<BB", raw, 62, values["guard_mode"], values["reserved1"])
    return bytes(raw)


def build_info_payload(version="1.5.4", layout=1, length=None, reserved=0):
    """Build a 0x92 layout-1 payload from the documented byte offsets."""
    if length is None:
        length = len(version)
    raw = bytearray(BUILD_INFO_BYTES)
    struct.pack_into("<BB", raw, 0, layout, length)
    text = version.encode("ascii")[:12]
    raw[2:2 + len(text)] = text
    struct.pack_into("<H", raw, 14, reserved)
    return bytes(raw)


class StatusTests(unittest.TestCase):
    def test_absent_relay_channels(self):
        # V3.2 C01: no PA4/PA6 sense channels; the firmware sends 0xFFFF.
        payload = status_payload(k1_mv=ABSENT_MV, k2_mv=ABSENT_MV)
        row = decode_status(Frame(STATUS_REPLY, 1, payload))
        self.assertIsNone(row["k1_mv"])
        self.assertIsNone(row["k2_mv"])

    def test_layout2_units(self):
        row = decode_status(Frame(STATUS_REPLY, 1, status_payload()))
        self.assertEqual(row["servo_us"], 1520)
        self.assertEqual(row["servo_mdeg"], 450)      # decideg -> millideg
        self.assertEqual(row["bus_mv"], 14800)
        self.assertEqual(row["rpm_left"], -120)
        self.assertEqual(row["rpm_right"], 118)
        self.assertEqual(row["k1_mv"], 5000)
        self.assertEqual(row["k2_mv"], 16200)
        self.assertTrue(row["power_enabled"])
        self.assertTrue(row["ble_link"])
        self.assertTrue(row["reenable_pending"])
        self.assertEqual(row["state"], "remote")
        self.assertEqual(row["owner"], "ble")

    def test_negative_servo_angle(self):
        row = decode_status(Frame(STATUS_REPLY, 1,
                                  status_payload(servo_us=1100, servo_decideg=-450)))
        self.assertEqual(row["servo_us"], 1100)
        self.assertEqual(row["servo_mdeg"], -4500)

    def test_layout1_still_decodes(self):
        payload = struct.pack("<BBBBhhhhHhHHIIHHHBB", 1, 2, 1, 0x0A, 0, 0, 0, 0,
                              1500, 0, 12000, 0, 0, 5, 1, 0, 900, 6, 5)
        row = decode_status(Frame(STATUS_REPLY, 1, payload))
        self.assertEqual(len(payload), STATUS_BYTES_V1)
        self.assertEqual(row["bus_mv"], 12000)
        self.assertIsNone(row["rpm_left"])          # layout 1 has no wheels
        self.assertTrue(row["power_enabled"])

    def test_fault_names(self):
        row = decode_status(Frame(STATUS_REPLY, 1, status_payload(faults=0x21)))
        self.assertEqual(row["fault_names"], ["self-test", "estop"])


class MotorDiagTests(unittest.TestCase):
    def decode(self, **overrides):
        return decode_motor_diag(Frame(MOTOR_DIAG_REPLY, 7,
                                       motor_diag_payload(**overrides)))

    def test_layout1_fields_and_units(self):
        self.assertEqual(MOTOR_DIAG_LAYOUT.size, 64)
        self.assertEqual(len(motor_diag_payload()), MOTOR_DIAG_BYTES)
        row = self.decode()
        self.assertEqual(row["layout"], 1)
        self.assertEqual(row["owner"], "pc")
        self.assertIsNone(row["last_deny"])
        self.assertEqual(row["last_deny_reason"], "none")
        self.assertEqual((row["left_cmd"], row["right_cmd"]), (120, -80))
        self.assertEqual((row["left_out"], row["right_out"]), (100, -60))
        self.assertEqual((row["left_pwm_ccr"], row["right_pwm_ccr"]), (500, 420))
        self.assertEqual((row["left_dir"], row["right_dir"]), (1, -1))
        self.assertEqual((row["left_rpm"], row["right_rpm"]), (120, 118))
        self.assertEqual((row["left_enc_delta"], row["right_enc_delta"]), (12, -9))
        self.assertEqual((row["left_enc_total"], row["right_enc_total"]),
                         (1000, -1000))
        self.assertEqual((row["left_stall_ms"], row["right_stall_ms"],
                          row["shared_budget_ms"]), (0, 35, 70))
        self.assertEqual((row["left_loop_out"], row["right_loop_out"]), (40, -30))
        self.assertEqual((row["left_loop_integral"], row["right_loop_integral"]),
                         (-120, 240))
        self.assertEqual(row["loop_max_rpm"], 300)
        self.assertEqual(row["reserved"], (0, 0))
        self.assertEqual(row["guard_mode"], 2)
        self.assertEqual(row["guard_mode_name"], "per-wheel+shared")
        self.assertEqual((row["link_stage"], row["link_stage_name"]), (0, "ok"))

    def test_signed_setpoint_rpm(self):
        # V1.5.4 contract correction: offsets 42/44 are i16, not u16.
        row = self.decode(left_setpoint_rpm=-150, right_setpoint_rpm=-200)
        self.assertEqual(row["left_setpoint_rpm"], -150)
        self.assertEqual(row["right_setpoint_rpm"], -200)
        row = self.decode(left_setpoint_rpm=-1, right_setpoint_rpm=-32768)
        self.assertEqual((row["left_setpoint_rpm"], row["right_setpoint_rpm"]),
                         (-1, -32768))
        self.assertEqual(self.decode()["left_setpoint_rpm"], 150)

    def test_flags_and_flags3_bits(self):
        row = self.decode(flags=0xC3, flags3=0x2A)
        self.assertTrue(row["motion_permitted"])
        self.assertTrue(row["motor_enabled"])
        self.assertFalse(row["k1_cmd"])
        self.assertFalse(row["k2_cmd"])
        self.assertFalse(row["speed_loop_enabled"])
        self.assertFalse(row["speed_loop_engaged"])
        self.assertTrue(row["left_rpm_valid"])
        self.assertTrue(row["right_rpm_valid"])
        self.assertFalse(row["guard_tripped"])
        self.assertTrue(row["left_stall"])
        self.assertFalse(row["right_stall"])
        self.assertTrue(row["left_budget"])
        self.assertFalse(row["right_budget"])
        self.assertTrue(row["encoder_ready"])
        self.assertFalse(row["left_encoder_invalid"])
        self.assertFalse(row["right_encoder_invalid"])

        row = self.decode(flags=0x3C, flags3=0xD5)
        self.assertFalse(row["motion_permitted"])
        self.assertFalse(row["motor_enabled"])
        self.assertTrue(row["k1_cmd"])
        self.assertTrue(row["k2_cmd"])
        self.assertTrue(row["speed_loop_enabled"])
        self.assertTrue(row["speed_loop_engaged"])
        self.assertFalse(row["left_rpm_valid"])
        self.assertFalse(row["right_rpm_valid"])
        self.assertTrue(row["guard_tripped"])
        self.assertFalse(row["left_stall"])
        self.assertTrue(row["right_stall"])
        self.assertFalse(row["left_budget"])
        self.assertTrue(row["right_budget"])
        self.assertFalse(row["encoder_ready"])
        self.assertTrue(row["left_encoder_invalid"])
        self.assertTrue(row["right_encoder_invalid"])

    def test_last_deny_maps_reason(self):
        row = self.decode(last_deny=5)
        self.assertEqual(row["last_deny"], 5)
        self.assertEqual(row["last_deny_reason"], "not-armed")
        row = self.decode(last_deny=7)
        self.assertEqual(row["last_deny_reason"], "reenable")
        row = self.decode(last_deny=0xFF)
        self.assertIsNone(row["last_deny"])
        self.assertEqual(row["last_deny_reason"], "none")

    def test_unknown_enum_values_fall_back_readably(self):
        row = self.decode(owner=9, link_stage=5, guard_mode=5, last_deny=42)
        self.assertEqual(row["owner"], "9")
        self.assertEqual(row["link_stage"], 5)
        self.assertEqual(row["link_stage_name"], "stage-5")
        self.assertEqual(row["guard_mode_name"], "mode-5")
        self.assertEqual(row["last_deny"], 42)
        self.assertEqual(row["last_deny_reason"], "code-42")

    def test_rejects_wrong_length(self):
        good = motor_diag_payload()
        for payload in (b"", good[:48], good[:63], good + b"\x00"):
            with self.subTest(length=len(payload)):
                with self.assertRaises(ValueError):
                    decode_motor_diag(Frame(MOTOR_DIAG_REPLY, 1, payload))

    def test_rejects_wrong_layout_magic_and_kind(self):
        for layout in (0, 2, 0xFF):
            with self.subTest(layout=layout):
                with self.assertRaises(ValueError):
                    self.decode(layout=layout)
        good = motor_diag_payload()
        for kind in (STATUS_REPLY, 0x8E, ACK, MSG_MOTOR_DIAG):
            with self.subTest(kind=kind):
                with self.assertRaises(ValueError):
                    decode_motor_diag(Frame(kind, 1, good))


class BuildInfoTests(unittest.TestCase):
    def decode(self, version="1.5.4", **kwargs):
        return decode_build_info(Frame(BUILD_INFO_REPLY, 3,
                                       build_info_payload(version, **kwargs)))

    def test_release_version(self):
        self.assertEqual(BUILD_INFO_LAYOUT.size, 16)
        self.assertEqual(len(build_info_payload("1.5.4")), BUILD_INFO_BYTES)
        row = self.decode("1.5.4")
        self.assertEqual(row["layout"], 1)
        self.assertEqual(row["length"], 5)
        self.assertEqual(row["version"], "1.5.4")
        self.assertEqual(row["reserved"], 0)

    def test_iteration_suffix_and_max_length(self):
        self.assertEqual(self.decode("1.5.4.1")["version"], "1.5.4.1")
        self.assertEqual(self.decode("1.5.4.123456")["version"], "1.5.4.123456")
        self.assertEqual(len("1.5.4.123456"), 12)
        self.assertEqual(self.decode("")["version"], "")

    def test_nul_padding_after_declared_length_is_ignored(self):
        # length=8 with only "1.5.4" followed by NULs still reads "1.5.4".
        row = self.decode("1.5.4", length=8)
        self.assertEqual(row["length"], 8)
        self.assertEqual(row["version"], "1.5.4")

    def test_rejects_wrong_length(self):
        good = build_info_payload()
        for payload in (b"", good[:15], good + b"\x00"):
            with self.subTest(length=len(payload)):
                with self.assertRaises(ValueError):
                    decode_build_info(Frame(BUILD_INFO_REPLY, 1, payload))

    def test_rejects_wrong_layout_magic_and_kind(self):
        with self.assertRaises(ValueError):
            self.decode(layout=2)
        with self.assertRaises(ValueError):
            self.decode(layout=0)
        good = build_info_payload()
        for kind in (MOTOR_DIAG_REPLY, 0x8B, ACK, MSG_BUILD_INFO):
            with self.subTest(kind=kind):
                with self.assertRaises(ValueError):
                    decode_build_info(Frame(kind, 1, good))

    def test_rejects_bad_declared_length_and_non_ascii_text(self):
        raw = bytearray(build_info_payload("1.5.4"))
        raw[1] = 13
        with self.assertRaises(ValueError):
            decode_build_info(Frame(BUILD_INFO_REPLY, 1, bytes(raw)))
        raw = bytearray(build_info_payload("1.5.4"))
        raw[2] = 0xFF
        with self.assertRaises(ValueError):
            decode_build_info(Frame(BUILD_INFO_REPLY, 1, bytes(raw)))


class CapabilityTests(unittest.TestCase):
    def test_feature_bits(self):
        self.assertEqual(capabilities(0),
                         {"motor_diag": False, "build_info": False, "sys_diag": False})
        self.assertEqual(capabilities(None),
                         {"motor_diag": False, "build_info": False, "sys_diag": False})
        self.assertEqual(capabilities(FEATURE_MOTOR_DIAG),
                         {"motor_diag": True, "build_info": False, "sys_diag": False})
        self.assertEqual(capabilities(FEATURE_BUILD_INFO),
                         {"motor_diag": False, "build_info": True, "sys_diag": False})
        self.assertEqual(capabilities(0x7F37),
                         {"motor_diag": True, "build_info": True, "sys_diag": False})
        self.assertEqual(capabilities(0x1F37),
                         {"motor_diag": False, "build_info": False, "sys_diag": False})
        self.assertEqual(capabilities(0xFF37),
                         {"motor_diag": True, "build_info": True, "sys_diag": True})


class VersionTests(unittest.TestCase):
    def test_version_reply(self):
        payload = bytes([1, 5, 0, 3, 0x10]) + (7).to_bytes(4, "little") + (0x3B).to_bytes(3, "little")
        info = decode_version(Frame(0x8B, 1, payload))
        self.assertEqual(info["version"], "1.5.0")
        self.assertEqual(info["profile"], "RUN")
        self.assertEqual(info["params_revision"], 7)
        self.assertIn("actuation", info["feature_names"])
        self.assertIn("encoder", info["feature_names"])
        self.assertNotIn("current", info["feature_names"])

    def test_v154_features_and_capabilities(self):
        payload = bytes([1, 5, 4, 3, 0x10]) + (9).to_bytes(4, "little") + \
            (0x7F37).to_bytes(3, "little")
        info = decode_version(Frame(0x8B, 1, payload))
        self.assertEqual(info["version"], "1.5.4")
        self.assertEqual(info["features"], 0x7F37)
        self.assertIn("motor-diag", info["feature_names"])
        self.assertIn("build-info", info["feature_names"])
        self.assertTrue(capabilities(info["features"])["motor_diag"])
        self.assertTrue(capabilities(info["features"])["build_info"])
        self.assertFalse(capabilities(info["features"])["sys_diag"])

    def test_v153_version_has_no_v154_features(self):
        payload = bytes([1, 5, 3, 3, 0x10]) + (2).to_bytes(4, "little") + \
            (0x1F37).to_bytes(3, "little")
        info = decode_version(Frame(0x8B, 1, payload))
        self.assertEqual(info["version"], "1.5.3")
        self.assertEqual(info["features"], 0x1F37)
        self.assertNotIn("motor-diag", info["feature_names"])
        self.assertNotIn("build-info", info["feature_names"])
        self.assertEqual(capabilities(info["features"]),
                         {"motor_diag": False, "build_info": False, "sys_diag": False})

    def test_pre_u24_version_has_no_capabilities(self):
        payload = bytes([1, 4, 2, 3, 0x10]) + (1).to_bytes(4, "little")
        info = decode_version(Frame(0x8B, 1, payload))
        self.assertEqual(info["version"], "1.4.2")
        self.assertEqual(info["features"], 0)
        self.assertEqual(capabilities(info["features"]),
                         {"motor_diag": False, "build_info": False, "sys_diag": False})


class AckTests(unittest.TestCase):
    def test_nak_reason(self):
        info = decode_ack(Frame(NAK, 5, bytes([7, 0, 0, 0, 0])))
        self.assertFalse(info["ok"])
        self.assertEqual(info["reason"], "reenable")
        self.assertEqual(info["sequence"], 5)


class SysDiagTests(unittest.TestCase):
    def test_v1542_sys_diag_capability(self):
        self.assertTrue(capabilities(FEATURE_SYS_DIAG)["sys_diag"])
        self.assertEqual(MSG_SYS_DIAG, 0x13)
        self.assertEqual(SYS_DIAG_REPLY, 0x93)
        self.assertEqual(SYS_DIAG_BYTES, 64)

    def test_sys_diag_decode(self):
        # Same layout as snapshot_encode_sys_diag, layout 1.
        body = SYS_DIAG_LAYOUT.pack(
            1, 0x53, 0x08, 6, 5, 2, 3, 4,
            603, 2000, 1, 2, 3, 4,
            8864, 0, 5350, 5400,
            5, 0x20, 0x20, 1, 7,
            12000, 17400, 17400, 0x20, 0)
        info = decode_sys_diag(Frame(SYS_DIAG_REPLY, 1, body))
        self.assertEqual(info["raw_bus"], 603)
        self.assertEqual(info["computed_mv"], 5350)
        self.assertEqual(info["adc_gain_milli"], 8864)
        self.assertEqual(info["adc_timeout_count"], 1)
        self.assertEqual(info["adc_rank_error_count"], 4)
        self.assertEqual(info["nvm_load_status"], 2)
        self.assertEqual(info["first_fault"], 0x20)
        self.assertEqual(info["first_fault_names"], ["estop"])
        self.assertEqual(info["faults"], 0x20)
        self.assertEqual(info["trip_count"], 1)
        self.assertTrue(info["power_bad"])
        self.assertFalse(info["power_stable"])


if __name__ == "__main__":
    unittest.main()
