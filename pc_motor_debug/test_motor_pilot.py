"""Pure-Python tests for the V1.5.4.4 wired motor pilot.

No serial port or board is touched. Run from this directory:
    python -m unittest -v test_motor_pilot
or from the repo root:
    python -m unittest discover -s pc_motor_debug -p 'test_*.py' -v
"""
from __future__ import annotations

from pathlib import Path
import sys
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "pc_host"))

from protocol import Decoder, Frame  # noqa: E402
from motor_pilot import MotorPilot, decode_motor_diag, diag_text  # noqa: E402


def status(owner="pc", state="remote", motion=True):
    return {"state": state, "owner": owner, "motion_permitted": motion,
            "faults": 0, "estop": False, "left_cmd": 0, "right_cmd": 0,
            "left_out": 0, "right_out": 0, "bus_mv": 14800,
            "rpm_left": 0, "rpm_right": 0}


class Recorder:
    def __init__(self):
        self.data = bytearray()
        self.fail = False

    def write(self, payload):
        if self.fail:
            raise OSError("fake serial write failure")
        self.data.extend(payload)
        return len(payload)

    def frames(self):
        dec = Decoder()
        return list(dec.feed(bytes(self.data), 1))


class PilotTests(unittest.TestCase):
    def test_arm_and_diag_are_explicit(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write)
        self.assertTrue(pilot.arm())
        self.assertTrue(pilot.request_diag())
        frames = rec.frames()
        self.assertEqual([f.kind for f in frames], [0x06, 0x0F])

    def test_single_wheel_timed_payloads_and_release(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write, period=0.10, status_timeout=0.35)
        pilot.on_status(status(), 0.0)
        self.assertTrue(pilot.start_jog(300, 0, 300, now=0.01))
        pilot.tick(0.12)
        pilot.tick(0.32)  # timed release; status age still under timeout
        frames = rec.frames()
        motions = [f for f in frames if f.kind == 0x08]
        self.assertGreaterEqual(len(motions), 3)
        self.assertEqual(int.from_bytes(motions[0].payload[0:2], "little"), 300)
        self.assertEqual(int.from_bytes(motions[0].payload[2:4], "little"), 0)
        self.assertEqual(int.from_bytes(motions[-1].payload[0:2], "little"), 0)
        self.assertEqual(int.from_bytes(motions[-1].payload[2:4], "little"), 0)
        self.assertIsNone(pilot.intent)

    def test_hold_max_bound_and_stop(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write, period=0.10, max_hold=2.0)
        pilot.on_status(status(), 0.0)
        self.assertTrue(pilot.start_jog(0, 300, 0, hold=True, now=0.01))
        pilot.on_status(status(), 1.80)
        pilot.tick(1.9)
        pilot.on_status(status(), 1.95)
        pilot.tick(2.02)  # max hold releases with zero
        self.assertIsNone(pilot.intent)
        motions = [f for f in rec.frames() if f.kind == 0x08]
        self.assertEqual(int.from_bytes(motions[-1].payload[0:2], "little"), 0)
        self.assertEqual(int.from_bytes(motions[-1].payload[2:4], "little"), 0)
        pilot.stop()
        self.assertIn(0x05, [f.kind for f in rec.frames()])

    def test_stale_status_forces_stop(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write, status_timeout=0.35)
        pilot.on_status(status(), 0.0)
        self.assertTrue(pilot.start_jog(300, 0, 2000, now=0.01))
        pilot.tick(0.40)
        self.assertIsNone(pilot.intent)
        self.assertIn("status_lost", pilot.last_reason)
        self.assertIn(0x05, [f.kind for f in rec.frames()])

    def test_not_permitted_refuses_and_owner_change_stops(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write)
        pilot.on_status(status(motion=False), 0.0)
        self.assertFalse(pilot.start_jog(300, 0, 300, now=0.01))
        self.assertIsNone(pilot.intent)
        pilot.on_status(status(owner="ble"), 0.02)
        self.assertFalse(pilot.start_jog(300, 0, 300, now=0.03))
        self.assertIsNone(pilot.intent)

    def test_write_failure_stops_and_never_retries(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write, period=0.10)
        pilot.on_status(status(), 0.0)
        rec.fail = True
        self.assertFalse(pilot.start_jog(300, 0, 300, now=0.01))
        self.assertIsNone(pilot.intent)
        self.assertEqual(pilot.last_reason, "write_failed")
        rec.fail = False
        pilot.tick(0.50)
        self.assertIsNone(pilot.intent)

    def test_no_auto_arm_or_auto_restart(self):
        rec = Recorder()
        pilot = MotorPilot(rec.write)
        pilot.on_status(status(owner="none", state="standby"), 0.0)
        pilot.tick(0.10)
        self.assertFalse(any(f.kind in (0x06, 0x08) for f in rec.frames()))
        self.assertFalse(pilot.start_jog(300, 0, 300, now=0.11))
        self.assertIsNone(pilot.intent)

    def test_diag_decode(self):
        p = bytearray(64)
        p[0] = 1
        p[1] = 3
        p[2] = 4
        p[3] = 3
        p[4:8] = (0x800).to_bytes(4, "little")
        p[8] = 8
        p[9] = 7
        p[10] = 0
        p[11] = 3
        p[12:14] = (42).to_bytes(2, "little")
        p[14:18] = (1234).to_bytes(4, "little")
        p[18:20] = (300).to_bytes(2, "little")
        p[20:22] = (0).to_bytes(2, "little")
        p[22:24] = (0).to_bytes(2, "little")
        p[24:26] = (0).to_bytes(2, "little")
        p[30:32] = (300).to_bytes(2, "little")
        p[32:34] = (0).to_bytes(2, "little")
        p[36] = 2
        p[37] = 0
        p[38] = 1
        p[39] = 1
        p[40:42] = (14800).to_bytes(2, "little")
        p[42:44] = (5).to_bytes(2, "little")
        p[44] = 0x01 | 0x02 | 0x04 | 0x20
        p[50] = 0x01 | 0x02 | 0x08
        p[52:56] = (9).to_bytes(4, "little")
        p[56:60] = (10).to_bytes(4, "little")
        p[60:64] = (1050404).to_bytes(4, "little")
        d = decode_motor_diag(bytes(p))
        self.assertEqual(d["cause"], 8)
        self.assertEqual(d["cause_name"], "estop")
        self.assertEqual(d["first_seq"], 42)
        self.assertEqual(d["left_req"], 300)
        self.assertEqual(d["left_ccr"], 300)
        self.assertTrue(d["gate_now"])
        self.assertTrue(d["diag_valid"])
        self.assertEqual(d["version_code"], 1050404)
        self.assertIn("estop", diag_text(d))


if __name__ == "__main__":
    unittest.main()
