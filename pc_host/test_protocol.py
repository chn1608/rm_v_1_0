"""Golden-vector tests for the V1.0 framing and the V1.5.0 status layout.

These run without hardware and without any serial dependency, so they are the
shared regression gate for STM32, Android and the PC tool.
"""
import struct
import unittest

from protocol import (Decoder, Frame, STATUS, STATUS_REPLY, STATUS_BYTES,
                      STATUS_BYTES_V1, STATUS_LAYOUT, ABSENT_MV, decode_status,
                      decode_version, decode_ack, NAK)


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


class AckTests(unittest.TestCase):
    def test_nak_reason(self):
        info = decode_ack(Frame(NAK, 5, bytes([7, 0, 0, 0, 0])))
        self.assertFalse(info["ok"])
        self.assertEqual(info["reason"], "reenable")
        self.assertEqual(info["sequence"], 5)


if __name__ == "__main__":
    unittest.main()
