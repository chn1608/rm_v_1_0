"""Validate Python framing against the shared wire vectors."""
from pathlib import Path
import unittest
from protocol import Decoder, Frame

VECTORS = Path(__file__).resolve().parent / "vectors.txt"

# The five pre-V1.5.4 rows are shared with the Android vector test and must
# stay byte-identical; V1.5.4 only appends the two read-only query requests.
LEGACY_ROWS = (
    "02 1234 - a55a10020034121c03",
    "03 ffff 01 a55a100301ffff014f50",
    "04 0000 013200 a55a10040300000132006b57",
    "90 abcd 0403 a55a109002cdab04037a77",
    "02 beef 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f "
    "a55a100240efbe000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f693c",
)
V154_ROWS = (
    "0f 1234 - a55a100f0034129a3a",
    "12 5678 - a55a10120078565a58",
)


class ProtocolVectors(unittest.TestCase):
    def test_gold_frames(self):
        rows = [line.split() for line in VECTORS.read_text().splitlines()
                if line and not line.startswith("#")]
        self.assertGreater(len(rows), 0)
        for command, sequence, payload, wire in rows:
            with self.subTest(command=command, sequence=sequence):
                frame = Frame(int(command, 16), int(sequence, 16),
                              bytes.fromhex(payload) if payload != "-" else b"")
                binary = bytes.fromhex(wire)
                self.assertEqual(frame.encode(), binary)
                d = Decoder()
                self.assertEqual(list(d.feed(binary[:4], 0)), [])
                self.assertEqual(list(d.feed(binary[4:] + binary, 10)), [frame, frame])
                self.assertEqual(list(d.feed(binary[:-1] + bytes([binary[-1] ^ 0x10]), 11)), [])
                self.assertEqual(d.bad, 1)

    def test_legacy_rows_unchanged_and_v154_requests_appended(self):
        rows = [line.strip() for line in VECTORS.read_text().splitlines()
                if line.strip() and not line.lstrip().startswith("#")]
        self.assertEqual(tuple(rows[:5]), LEGACY_ROWS)
        for row in V154_ROWS:
            self.assertIn(row, rows[5:])


if __name__ == "__main__":
    unittest.main()
