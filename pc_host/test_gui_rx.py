"""V1.5.4 PC display and UI regression tests (no serial hardware).

The UART receive worker is covered in test_m1_receive.py.  This file covers
display units, the real Tk App's command handlers, latest-snapshot coalescing,
key-event logging, stale-session clearing, close/STOP behavior and the V1.5.4
feature-gated MOTOR_DIAG / BUILD_INFO display.
"""
import struct
import time
import tkinter as tk
import unittest
from unittest import mock

from protocol import (ACK, NAK, Frame, MSG_ARM, MSG_DISARM, MSG_MOTION,
                      MSG_SERVO, MSG_STOP, MSG_MOTOR_DIAG, MSG_BUILD_INFO,
                      MSG_SYS_DIAG,
                      Decoder, decode_ack, decode_status, decode_version,
                      decode_build_info, decode_motor_diag)
import gui
from test_m1_receive import (ack_frame, build_info_frame, motor_diag_frame,
                             status_frame, version_frame)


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
        units = {key: unit for key, _label, unit in gui.App.FIELDS}
        self.assertEqual(fields["servo_mdeg"], "舵机指令角度 (°)")
        self.assertEqual(fields["servo_us"], "舵机输出脉宽 (µs，软件计算)")
        self.assertEqual(fields["left_cmd"], "左轮指令")
        self.assertEqual(fields["right_cmd"], "右轮指令")
        self.assertEqual(units["left_cmd"], "‰")
        self.assertEqual(units["right_cmd"], "‰")

    def test_pc_identity_is_v154(self):
        self.assertEqual(gui.PC_VERSION, "V1.5.4.2")
        self.assertEqual(gui.WINDOW_TITLE, "chen_bot V1.5.4.2 上位机")
        # Old windows can still be focused by the single-instance guard.
        self.assertIn("chen_bot V1.5.3M1 上位机", gui.LEGACY_WINDOW_TITLES)
        self.assertIn("chen_bot V1.5.3 上位机", gui.LEGACY_WINDOW_TITLES)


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

    def test_apply_shows_left_and_right_commands(self):
        app = self.make_app()
        app._apply(self.row(left_cmd=120, right_cmd=-80, servo_us=1760,
                            servo_decideg=2340))
        self.assertEqual(app.vars["left_cmd"].get(), "120‰")
        self.assertEqual(app.vars["right_cmd"].get(), "-80‰")
        self.assertEqual(app.vars["left_out"].get(), "0‰")
        self.assertEqual(app.vars["right_out"].get(), "0‰")
        app._apply(self.row(left_cmd=-300, right_cmd=250))
        self.assertEqual(app.vars["left_cmd"].get(), "-300‰")
        self.assertEqual(app.vars["right_cmd"].get(), "250‰")

    def test_v154_version_queries_once_and_enables_diagnostics(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        version = decode_version(version_frame(version=(1, 5, 4),
                                               features=0x7F37))
        app.queue.put(("version", version))
        app._drain()
        frames = link.frames()
        kinds = [frame.kind for frame in frames]
        self.assertEqual(kinds.count(MSG_MOTOR_DIAG), 1)
        self.assertEqual(kinds.count(MSG_BUILD_INFO), 1)
        diag = next(frame for frame in frames if frame.kind == MSG_MOTOR_DIAG)
        build = next(frame for frame in frames if frame.kind == MSG_BUILD_INFO)
        self.assertEqual(diag.payload, b"")
        self.assertEqual(build.payload, b"")
        self.assertEqual(app._labels[diag.sequence], "MOTOR_DIAG")
        self.assertEqual(app._labels[build.sequence], "BUILD_INFO")
        self.assertIn("固件 1.5.4", app.fw_version.get())
        self.assertIn("motor-diag", app.fw_version.get())
        self.assertIn("build-info", app.fw_version.get())
        self.assertEqual(str(app.diag_btn["state"]), "normal")
        self.assertIn("等待应答", app.diag_var.get())

        # A duplicate VERSION must not re-issue the one-shot diagnostics.
        app.queue.put(("version", version))
        app._drain()
        kinds = [frame.kind for frame in link.frames()]
        self.assertEqual(kinds.count(MSG_MOTOR_DIAG), 1)
        self.assertEqual(kinds.count(MSG_BUILD_INFO), 1)

    def test_v1542_sys_diag_query_is_bit15_gated(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        app.queue.put(("version", decode_version(
            version_frame(version=(1, 5, 4), features=0xFF37))))
        app._drain()
        kinds = [frame.kind for frame in link.frames()]
        self.assertEqual(kinds.count(MSG_SYS_DIAG), 1)
        self.assertIn("sys-diag", app.fw_version.get())
        # A duplicate VERSION must not re-issue the one-shot SYS_DIAG.
        app.queue.put(("version", decode_version(
            version_frame(version=(1, 5, 4), features=0xFF37))))
        app._drain()
        kinds = [frame.kind for frame in link.frames()]
        self.assertEqual(kinds.count(MSG_SYS_DIAG), 1)

    def test_v154_partial_feature_gating(self):
        # Feature bits are gated independently: bit13 alone enables only
        # MOTOR_DIAG, bit14 alone enables only BUILD_INFO.
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        app.queue.put(("version", decode_version(
            version_frame(version=(1, 5, 4), features=0x3F37))))
        app._drain()
        kinds = [frame.kind for frame in link.frames()]
        self.assertEqual(kinds, [MSG_MOTOR_DIAG])
        self.assertEqual(str(app.diag_btn["state"]), "normal")
        self.assertIn("motor-diag", app.fw_version.get())
        self.assertNotIn("build-info", app.fw_version.get())
        self.assertNotIn("固件完整版本", app.footer_var.get())

        # A later VERSION with only bit14 on: BUILD_INFO is requested once and
        # the motor-diagnostic button is disabled again.
        app.queue.put(("version", decode_version(
            version_frame(version=(1, 5, 4), features=0x5F37))))
        app._drain()
        kinds = [frame.kind for frame in link.frames()]
        self.assertEqual(kinds.count(MSG_MOTOR_DIAG), 1)
        self.assertEqual(kinds.count(MSG_BUILD_INFO), 1)
        self.assertEqual(str(app.diag_btn["state"]), "disabled")
        self.assertIn("当前固件不支持", app.diag_var.get())
        app._request_motor_diag()
        self.assertEqual([frame.kind for frame in link.frames()].count(MSG_MOTOR_DIAG), 1)

    def test_v154_policy_hint_uses_interlock_not_relaxed(self):
        # 1.5.2/1.5.3 were the relaxed bench builds; 1.5.4 restored PE2/PE3.
        app = self.make_app()
        app.fw_tuple = (1, 5, 4)
        self.assertFalse(app._fw_relaxed())
        app._apply(self.row(state="standby", owner="none"))
        hint = app.remote_hint.get()
        self.assertIn("普通 STOP/软故障可直接 ARM", hint)
        self.assertIn("PE3", hint)
        app._apply(self.row(state="estop", owner="none", estop=True))
        self.assertIn("急停触发（联锁）", app.ble_var.get())

        old = self.make_app()
        old.fw_tuple = (1, 5, 3)
        self.assertTrue(old._fw_relaxed())
        old._apply(self.row(state="standby", owner="none"))
        self.assertIn("无需 PE3", old.remote_hint.get())

    def test_v153_version_disables_new_queries_and_degrades(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        version = decode_version(version_frame(version=(1, 5, 3),
                                               features=0x1F37))
        app.queue.put(("version", version))
        app._drain()
        self.assertEqual(link.frames(), [])
        self.assertIn("固件 1.5.3", app.fw_version.get())
        self.assertNotIn("motor-diag", app.fw_version.get())
        self.assertEqual(str(app.diag_btn["state"]), "disabled")
        self.assertIn("当前固件不支持", app.diag_var.get())
        self.assertIn("已跳过", app.log.get("1.0", "end"))

        # The button handler also refuses to send when bit13 is absent.
        app._request_motor_diag()
        self.assertEqual(link.frames(), [])
        self.assertIn("当前固件不支持电机诊断", app.log.get("1.0", "end"))

        # Old firmware NAK(UNKNOWN) for a new command must degrade visibly.
        app._labels[99] = "MOTOR_DIAG"
        app.queue.put(("ack", decode_ack(ack_frame(99, NAK, code=3))))
        app._drain()
        log = app.log.get("1.0", "end")
        self.assertIn("NAK MOTOR_DIAG：未知命令（code 3）", log)
        self.assertIn("固件拒绝", app.diag_var.get())

    def test_build_info_updates_footer_and_log(self):
        app = self.make_app()
        self.assertIn("上位机 V1.5.4.2", app.footer_var.get())
        self.assertNotIn("固件完整版本", app.footer_var.get())
        app.queue.put(("build_info",
                       decode_build_info(build_info_frame(version="1.5.4.1"))))
        app._drain()
        self.assertIn("固件完整版本 1.5.4.1 ·", app.footer_var.get())
        self.assertIn("上位机 V1.5.4.2", app.footer_var.get())
        self.assertIn("固件完整版本：1.5.4.1", app.log.get("1.0", "end"))

        app.queue.put(("build_info",
                       decode_build_info(build_info_frame(version="1.5.4"))))
        app._drain()
        self.assertIn("固件完整版本 1.5.4 ·", app.footer_var.get())

    def test_motor_diag_event_updates_label_and_log(self):
        app = self.make_app()
        frame = motor_diag_frame(
            seq=1234, left_cmd=120, right_cmd=-80, left_out=100, right_out=-60,
            left_pwm_ccr=500, right_pwm_ccr=420, left_dir=1, right_dir=-1,
            left_rpm=-90, right_rpm=118, left_setpoint_rpm=-150,
            right_setpoint_rpm=-200, left_loop_out=40, right_loop_out=-30,
            flags=0xF0, flags3=0x77, last_deny=5, link_stage=1, guard_mode=2,
            shared_budget_ms=70, loop_max_rpm=300)
        app.queue.put(("motor_diag", decode_motor_diag(frame)))
        app._drain()
        diag = app.diag_var.get()
        self.assertIn("电机诊断：L 指令+120‰ 输出+100‰ PWM500 转速-90rpm 堵转0ms",
                      diag)
        self.assertIn("R 指令-80‰ 输出-60‰ PWM420 转速+118rpm 堵转35ms", diag)
        self.assertIn("共用预算70ms", diag)
        self.assertIn("守卫触发", diag)
        self.assertIn("闭环开/介入", diag)
        self.assertIn("链路降级", diag)
        log = app.log.get("1.0", "end")
        self.assertIn("电机诊断：左 指令+120‰", log)
        self.assertIn("右 指令-80‰", log)
        self.assertIn("设定-150rpm", log)
        self.assertIn("设定-200rpm", log)
        self.assertIn("last_deny=5(not-armed)", log)
        self.assertIn("owner=PC", log)
        self.assertIn("速度闭环=使能/介入", log)
        self.assertIn("共用预算=70ms", log)
        self.assertIn("循环上限=300rpm", log)

    def test_auto_queries_reset_on_reconnect_and_disconnect(self):
        app = self.make_app()
        link = CaptureLink()
        app.link = link
        version = decode_version(version_frame(version=(1, 5, 4),
                                               features=0x7F37))
        app.queue.put(("version", version))
        app._drain()
        self.assertEqual([f.kind for f in link.frames()].count(MSG_MOTOR_DIAG), 1)
        app.queue.put(("build_info",
                       decode_build_info(build_info_frame(version="1.5.4"))))
        app._drain()
        self.assertIn("固件完整版本 1.5.4", app.footer_var.get())

        # A fresh connection clears old firmware/build state and re-arms the
        # one-shot V1.5.4 queries for the new session.
        link2 = CaptureLink()
        app._on_opened("SIM", link2)
        self.assertIs(app.link, link2)
        self.assertEqual(app.fw_version.get(), "固件 --")
        self.assertNotIn("固件完整版本", app.footer_var.get())
        self.assertEqual(str(app.diag_btn["state"]), "disabled")
        self.assertIn("电机诊断：--", app.diag_var.get())
        app.queue.put(("version", version))
        app._drain()
        kinds = [frame.kind for frame in link2.frames()]
        self.assertEqual(kinds.count(MSG_MOTOR_DIAG), 1)
        self.assertEqual(kinds.count(MSG_BUILD_INFO), 1)

        app._disconnect()
        self.assertEqual(app.fw_version.get(), "固件 --")
        self.assertNotIn("固件完整版本", app.footer_var.get())
        self.assertEqual(str(app.diag_btn["state"]), "disabled")
        self.assertIn("电机诊断：--", app.diag_var.get())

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

        # The coalescing assertions need every queued transition handled in
        # one tick; lift only the wall-clock budget so a busy CI host cannot
        # stop after the first couple of log inserts.
        with mock.patch.multiple(gui, EVENT_BUDGET_S=1.0):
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
        with mock.patch.multiple(gui, MAX_EVENTS_PER_TICK=5, EVENT_BUDGET_S=1.0):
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
