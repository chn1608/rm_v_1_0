"""V1.5.3M1 PC display and UI regression tests (no serial hardware).

The UART receive worker is covered in test_m1_receive.py.  This file covers
display units, the real Tk App's command handlers, latest-snapshot coalescing,
key-event logging, stale-session clearing and close/STOP behavior.
"""
import struct
import time
import tkinter as tk
import unittest
from unittest import mock

from protocol import (ACK, Frame, MSG_ARM, MSG_DISARM, MSG_MOTION, MSG_SERVO,
                      MSG_STOP, Decoder, decode_ack, decode_status)
import gui
from test_m1_receive import ack_frame, status_frame


class AngleDisplayTests(unittest.TestCase):
    def test_positive_angle(self):
        self.assertEqual(gui.format_angle_deg(23400), "+23.4°")

    def test_negative_angle(self):
        self.assertEqual(gui.format_angle_deg(-17100), "-17.1°")
        self.assertEqual(gui.format_angle_deg(-4500), "-4.5°")

    def test_zero_angle(self):
        self.assertEqual(gui.format_angle_deg(0), "0.0°")
        self.assertEqual(gui.format_angle_deg(-40), "0.0°")

    def test_missing_angle(self):
        self.assertEqual(gui.format_angle_deg(None), "--")

    def test_field_titles_make_units_and_nature_explicit(self):
        fields = {key: label for key, label, _unit in gui.App.FIELDS}
        self.assertEqual(fields["servo_mdeg"], "舵机指令角度 (°)")
        self.assertEqual(fields["servo_us"], "舵机输出脉宽 (µs，软件计算)")

    def test_pc_identity_is_m1(self):
        self.assertEqual(gui.PC_VERSION, "V1.5.3M1")
        self.assertIn("V1.5.3M1", gui.WINDOW_TITLE)


class CaptureLink:
    """Frame-capturing serial link; no worker is started in these tests."""

    def __init__(self):
        self.writes = []
        self.closed = False

    def write(self, payload):
        self.writes.append(bytes(payload))
        return len(payload)

    def read(self, capacity=64):
        time.sleep(0.005)
        return b""

    def close(self):
        self.closed = True

    def frames(self):
        decoder = Decoder()
        result = []
        for payload in self.writes:
            result.extend(decoder.feed(payload, 0))
        return result


class DummyWorker:
    def __init__(self):
        self.stopped = False

    def stop(self):
        self.stopped = True

    def join(self, timeout=None):
        return None


class GuiTests(unittest.TestCase):
    def setUp(self):
        try:
            self.root = tk.Tk()
        except tk.TclError as exc:                         # pragma: no cover
            self.skipTest("Tk display unavailable: %s" % exc)
        self.root.withdraw()
        self.apps = []

    def tearDown(self):
        for app in self.apps:
            try:
                app._cancel_keepalive()
            except Exception:                              # noqa: BLE001
                pass
        try:
            self.root.destroy()
        except Exception:                                  # noqa: BLE001
            pass

    def make_app(self):
        app = gui.App(self.root, demo=False)
        self.apps.append(app)
        return app

    @staticmethod
    def row(**overrides):
        frame = status_frame(**overrides)
        return decode_status(frame)

    @staticmethod
    def motion(frames):
        return [f for f in frames if f.kind == MSG_MOTION]

    @staticmethod
    def payload_pair(frame):
        return struct.unpack("<hh", frame.payload)

    def test_apply_formats_angle_degrees_and_missing(self):
        app = self.make_app()
        app._apply(self.row(servo_us=1760, servo_decideg=2340))
        self.assertEqual(app.vars["servo_mdeg"].get(), "+23.4°")
        self.assertEqual(app.vars["servo_us"].get(), "1760 µs")
        self.assertEqual(app.state_var.get(), "远程")
        self.assertEqual(app.owner_var.get(), "PC")

        app._apply(self.row(servo_us=1290, servo_decideg=-2100))
        self.assertEqual(app.vars["servo_mdeg"].get(), "-21.0°")

        app._apply(self.row(servo_us=1500, servo_decideg=0))
        self.assertEqual(app.vars["servo_mdeg"].get(), "0.0°")

        missing = self.row()
        missing.pop("servo_mdeg")
        missing.pop("servo_us")
        app._apply(missing)
        self.assertEqual(app.vars["servo_mdeg"].get(), "--")
        self.assertEqual(app.vars["servo_us"].get(), "--")

    def test_servo_release_and_center_send_same_pulses(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        app.servo_scale.set(1760)
        # Moving the slider only updates the local target label; release is the
        # sole sender of SERVO.
        self.assertEqual(link.frames(), [])
        app._servo_release(None)
        center = app.servo_scale.get()
        self.assertEqual(center, 1760)
        frame = link.frames()[-1]
        self.assertEqual(frame.kind, MSG_SERVO)
        self.assertEqual(struct.unpack("<H", frame.payload)[0], 1760)
        self.assertEqual(app._labels[frame.sequence], "SERVO")

        app._servo_center()
        self.assertEqual(app.servo_scale.get(), 1500)
        self.assertEqual(app.servo_label.get(), "目标脉宽 1500 µs（松开发送）")
        frame = link.frames()[-1]
        self.assertEqual(frame.kind, MSG_SERVO)
        self.assertEqual(struct.unpack("<H", frame.payload)[0], 1500)

    def test_arm_ack_keepalive_motion_stop_disarm(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        app._remote_command(MSG_ARM, hint="已发送 ARM", label="ARM")
        arm = link.frames()[-1]
        self.assertEqual(arm.kind, MSG_ARM)
        self.assertEqual(app._labels[arm.sequence], "ARM")

        ack = decode_ack(ack_frame(arm.sequence, ACK))
        app.queue.put(("ack", ack))
        app._drain()
        self.assertTrue(app._pc_armed)
        self.assertIsNotNone(app._motion_after)
        self.assertIn("ACK ARM", app.log.get("1.0", "end"))

        frames = link.frames()
        motions = self.motion(frames)
        self.assertEqual(len(motions), 1)
        self.assertEqual(self.payload_pair(motions[-1]), (0, 0))

        app._start_motion(1, 0)
        motions = self.motion(link.frames())
        self.assertEqual(self.payload_pair(motions[-1]), (300, 0))
        app._stop_motion()
        motions = self.motion(link.frames())
        self.assertEqual(self.payload_pair(motions[-1]), (0, 0))

        # New telemetry snapshots must not cause extra immediate control writes;
        # the 100 ms keepalive timer remains the only periodic writer.
        before = len(self.motion(link.frames()))
        remote = self.row(state="remote", owner="pc", servo_us=1760)
        for i in range(6):
            remote["good_frames"] = i
            app.latest.update(remote, time.monotonic())
            app._drain()
        self.assertEqual(len(self.motion(link.frames())), before)

        app._remote_stop()
        self.assertFalse(app._pc_armed)
        self.assertIsNone(app._motion_after)
        self.assertEqual(link.frames()[-1].kind, MSG_STOP)
        app._remote_disarm()
        self.assertFalse(app._pc_armed)
        self.assertEqual(link.frames()[-1].kind, MSG_DISARM)

    def test_latest_snapshot_coalescing_and_key_events(self):
        app = self.make_app()
        original = app._apply
        applied = []

        def tracking_apply(row):
            applied.append(row)
            original(row)

        app._apply = tracking_apply
        app.queue.put(("warn", "warn-test"))
        app.queue.put(("status_event", {"kind": "fault", "faults": 8,
                                        "names": ["timeout"], "previous": 0}))
        app.queue.put(("status_event", {"kind": "state", "state": "standby",
                                         "owner": "none", "previous_state": "remote",
                                         "previous_owner": "pc"}))
        app.queue.put(("status_event", {"kind": "ble", "connected": True,
                                         "previous": False}))
        app.latest.update(self.row(good=1, servo_us=1600, servo_decideg=900),
                          time.monotonic())
        app.latest.update(self.row(good=2, servo_us=1760, servo_decideg=2340),
                          time.monotonic())

        app._drain()
        self.assertEqual(len(applied), 1)
        self.assertEqual(applied[0]["good_frames"], 2)
        self.assertEqual(app.vars["servo_mdeg"].get(), "+23.4°")
        log = app.log.get("1.0", "end")
        self.assertIn("warn-test", log)
        self.assertIn("故障 0x00000008 (timeout)", log)
        self.assertIn("状态：远程/PC → 待机/无控制权", log)
        self.assertIn("蓝牙已连接", log)
        self.assertTrue(app.queue.empty())
        self.assertEqual(app.queue.maxsize, gui.EVENT_QUEUE_MAX)

    def test_open_clears_old_state_then_disconnect_clears_session(self):
        app = self.make_app()
        app.latest.update(self.row(), time.monotonic())
        app.queue.put(("warn", "stale"))
        app._labels[999] = "ARM"
        app._pc_armed = True
        link = CaptureLink()
        app._on_opened("SIM", link)
        self.assertIsNone(app.latest.snapshot()[0])
        self.assertTrue(app.queue.empty())
        self.assertEqual(app._labels, {})
        self.assertFalse(app._pc_armed)
        self.assertIs(app.link, link)

        app._disconnect()
        self.assertIsNone(app.link)
        self.assertTrue(link.closed)
        self.assertEqual(link.frames()[-1].kind, MSG_STOP)
        self.assertIsNone(app.latest.snapshot()[0])
        self.assertTrue(app.queue.empty())
        self.assertEqual(app.state_var.get(), "--")
        self.assertEqual(app.owner_var.get(), "--")
        self.assertEqual(app.vars["servo_mdeg"].get(), "--")
        self.assertEqual(app.ble_var.get(), "状态未知")
        self.assertEqual(app.fw_version.get(), "固件 --")

    def test_event_drain_is_bounded_per_tick(self):
        app = self.make_app()
        for i in range(20):
            app.queue.put(("warn", "event-%d" % i))
        with mock.patch.multiple(gui, MAX_EVENTS_PER_TICK=5):
            app._drain()
        self.assertEqual(app.queue.qsize(), 15)
        log = app.log.get("1.0", "end")
        self.assertIn("event-0", log)
        self.assertIn("event-4", log)
        self.assertNotIn("event-5", log)

    def test_close_sends_stop_and_resets(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        app.worker = DummyWorker()
        app._pc_armed = True
        app._on_close()
        self.assertTrue(app.worker is None)
        self.assertTrue(link.closed)
        self.assertEqual(link.frames()[-1].kind, MSG_STOP)
        self.assertFalse(app._pc_armed)
        self.assertEqual(app.state_var.get(), "--")

    def test_repeated_snapshot_updates_are_bounded(self):
        app = self.make_app()
        for i in range(200):
            app._apply(self.row(good=i, state="standby", owner="none",
                                servo_us=1500, servo_decideg=0))
        self.assertLessEqual(len(app.history), gui.HISTORY)
        self.assertEqual(app.vars["servo_us"].get(), "1500 µs")
        self.assertEqual(app.vars["servo_mdeg"].get(), "0.0°")


if __name__ == "__main__":
    unittest.main()
