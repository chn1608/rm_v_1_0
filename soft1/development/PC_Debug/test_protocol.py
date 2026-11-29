"""Golden-vector tests for the V1.0 framing used by every platform.

These run without hardware and without any serial dependency, so they can be the
shared regression gate for STM32, Android and the PC tool.
"""
import struct
import unittest

from protocol import Decoder, Frame, STATUS, STATUS_REPLY, decode_status, STATUS_LAYOUT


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

    def test_crc_matches_reference(self):
        body = bytes([0x10, STATUS, 0x00, 0x00, 0x00])
        self.assertEqual(crc16(body), 0xF83E)


class DecoderTests(unittest.TestCase):
    def test_round_trip(self):
        wire = Frame(STATUS_REPLY, 42, bytes(range(STATUS_LAYOUT.size))).encode()
        frames = list(Decoder().feed(wire, 0))
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0].sequence, 42)

    def test_corrupted_crc_rejected(self):
        wire = bytearray(Frame(STATUS_REPLY, 1, bytes(STATUS_LAYOUT.size)).encode())
        wire[-1] ^= 0xFF
        self.assertEqual(list(Decoder().feed(bytes(wire), 0)), [])

    def test_status_layout_units(self):
        payload = STATUS_LAYOUT.pack(1, 4, 2, 0x2B, 120, -80, 100, -60,
                                     1520, 45, 14800, 0, 0x10, 42, 17, 0, 1800, 2, 5)
        row = decode_status(Frame(STATUS_REPLY, 1, payload))
        self.assertEqual(row["servo_us"], 1520)
        self.assertEqual(row["servo_mdeg"], 450)      # decideg -> millideg
        self.assertEqual(row["bus_mv"], 14800)


if __name__ == "__main__":
    unittest.main()
