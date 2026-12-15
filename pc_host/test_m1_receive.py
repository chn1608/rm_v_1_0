"""V1.5.4 receive-worker and ordering regression tests (no serial hardware).

These tests exercise the real DataWorker against a fake byte stream.  The
scenario is a virtual MCU; no COM port or actuator is touched.
"""
import queue
import threading
import time
import unittest
from unittest import mock

from protocol import (Decoder, Frame, STATUS, STATUS_REPLY, MSG_VERSION,
                      MSG_HEALTH, MSG_ARM, MSG_STOP, MSG_MOTION, MSG_SERVO,
                      VERSION_REPLY, HEALTH_REPLY, ACK, NAK, STATUS_LAYOUT,
                      STATUS_LAYOUT_V1, MOTOR_DIAG_REPLY, BUILD_INFO_REPLY,
                      MSG_MOTOR_DIAG, MSG_BUILD_INFO, capabilities, ABSENT_MV,
                      STATES, OWNERS, FLAG_MOTION, FLAG_BATTERY, FLAG_POWER,
                      FLAG_PC, FLAG_BLE, FLAG2_ESTOP, FLAG2_LINK_DEGRADED,
                      FLAG2_LINK_LOST, FLAG2_ENCODER)
import gui
from test_protocol import build_info_payload, motor_diag_payload


FAST = dict(
    INITIAL_QUERY_DELAY_S=0.03,
    FALLBACK_INTERVAL_S=0.03,
    ACTIVE_TIMEOUT_S=0.15,
    HEALTH_FIRST_S=10.0,
    HEALTH_INTERVAL_S=10.0,
    VERSION_RETRY_S=10.0,
    QUERY_MATCH_WINDOW_S=2.0,
)


def status_frame(seq=0, good=1, state="remote", owner="pc", servo_us=1760,
                 servo_decideg=2340, faults=0, estop=False, ble_link=False,
                 link_degraded=False, link_lost=False, left_cmd=0, right_cmd=0):
    active = state == "remote" and owner == "pc"
    flags = FLAG_BATTERY | FLAG_PC
    if state == "remote":
        flags |= FLAG_POWER
    if active:
        flags |= FLAG_MOTION
    if ble_link:
        flags |= FLAG_BLE
    flags2 = FLAG2_ENCODER
    if estop:
        flags2 |= FLAG2_ESTOP
    if link_degraded:
        flags2 |= FLAG2_LINK_DEGRADED
    if link_lost:
        flags2 |= FLAG2_LINK_LOST
    values = dict(layout=2, state=STATES.index(state), owner=OWNERS.index(owner),
                  flags=flags, left_cmd=left_cmd, right_cmd=right_cmd,
                  left_out=0, right_out=0,
                  servo_us=servo_us, servo_decideg=servo_decideg,
                  battery_mv=14800, current_ma=0, faults=faults, uptime_s=1,
                  good=good, bad=0, loop_us=120,
                  battery_src=1, current_src=5, rpm_left=0, rpm_right=0,
                  k1_mv=ABSENT_MV, k2_mv=ABSENT_MV, stall_ms=0,
                  flags2=flags2, health=0x1F)
    return Frame(STATUS_REPLY, seq, STATUS_LAYOUT.pack(*values.values()))


def status_frame_v1(seq=0, good=1, state="remote", owner="pc"):
    """36-byte layout-1 STATUS (pre-V1.5.0 firmware) for compatibility tests."""
    flags = FLAG_MOTION | FLAG_BATTERY | FLAG_POWER | FLAG_PC
    payload = STATUS_LAYOUT_V1.pack(
        1, STATES.index(state), OWNERS.index(owner), flags,
        120, -80, 100, -60, 1760, 2340, 14800, 0, 0, 5,
        good, 0, 900, 1, 5)
    return Frame(STATUS_REPLY, seq, payload)


def version_frame(seq=0, version=(1, 5, 3), features=0x1F37):
    major, minor, patch = version
    payload = bytes([major, minor, patch, 3, 0x10]) + (2).to_bytes(4, "little") + \
              features.to_bytes(3, "little")
    return Frame(VERSION_REPLY, seq, payload)


def motor_diag_frame(seq=0, **overrides):
    return Frame(MOTOR_DIAG_REPLY, seq, motor_diag_payload(**overrides))


def build_info_frame(seq=0, version="1.5.4"):
    return Frame(BUILD_INFO_REPLY, seq, build_info_payload(version))


def health_frame(pins=0x02):
    payload = bytearray(20)
    payload[15] = pins
    return Frame(HEALTH_REPLY, 0, bytes(payload))


def ack_frame(seq, kind=ACK, code=0, detail=0):
    payload = bytes([code]) + (detail & 0xFFFFFFFF).to_bytes(4, "little")
    return Frame(kind, seq, payload)


class FakeLink:
    """Small serial-link substitute with optional STATUS-query auto-reply."""

    def __init__(self, auto_respond=False):
        self._buf = bytearray()
        self._cv = threading.Condition()
        self._closed = False
        self._write_decoder = Decoder()
        self._auto = auto_respond
        self._auto_marker = 0
        self._read_error = None
        self.writes = []

    def write(self, payload):
        now = time.monotonic()
        self.writes.append(bytes(payload))
        if self._auto:
            for frame in self._write_decoder.feed(bytes(payload), int(now * 1000)):
                if frame.kind == STATUS:
                    self._auto_marker += 1
                    self.feed(status_frame(seq=frame.sequence,
                                           good=self._auto_marker))
        return len(payload)

    def feed(self, frame_or_bytes):
        data = frame_or_bytes.encode() if isinstance(frame_or_bytes, Frame) \
            else bytes(frame_or_bytes)
        with self._cv:
            self._buf.extend(data)
            self._cv.notify_all()

    def read(self, capacity=64):
        if self._read_error is not None:
            raise self._read_error
        with self._cv:
            if not self._buf:
                self._cv.wait(timeout=0.02)
                if not self._buf:
                    return b""
            n = min(len(self._buf), max(1, capacity))
            data = bytes(self._buf[:n])
            del self._buf[:n]
            return data

    def close(self):
        with self._cv:
            self._closed = True
            self._cv.notify_all()

    def frames(self):
        decoder = Decoder()
        result = []
        for payload in self.writes:
            result.extend(decoder.feed(payload, 0))
        return result


def wait_until(predicate, timeout=1.0, interval=0.005):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if predicate():
            return True
        time.sleep(interval)
    return bool(predicate())


def start_worker(link, out_size=256):
    out = queue.Queue(maxsize=out_size)
    latest = gui.LatestStatus()
    worker = gui.DataWorker(link, out, latest, gui.SequenceSource())
    worker.start()
    return worker, out, latest


def stop_worker(worker):
    worker.stop()
    worker.join(timeout=2.0)


def drain(out):
    items = []
    while True:
        try:
            items.append(out.get_nowait())
        except queue.Empty:
            return items


def count_status_queries(link):
    return sum(1 for f in link.frames() if f.kind == STATUS)


class SequenceTests(unittest.TestCase):
    def test_sequence_source_skips_zero_and_wraps(self):
        source = gui.SequenceSource()
        self.assertEqual([source.next() for _ in range(4)], [1, 2, 3, 4])
        seen = set()
        for _ in range(65536):
            value = source.next()
            self.assertNotEqual(value, 0)
            seen.add(value)
        self.assertEqual(len(seen), 65535)

    def test_sequence_source_is_thread_safe(self):
        source = gui.SequenceSource()
        values = []
        lock = threading.Lock()

        def worker():
            local = [source.next() for _ in range(1000)]
            with lock:
                values.extend(local)

        threads = [threading.Thread(target=worker) for _ in range(4)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        self.assertEqual(len(values), 4000)
        self.assertEqual(len(set(values)), 4000)
        self.assertNotIn(0, values)


class ReceiveTests(unittest.TestCase):
    def test_same_chunk_mixed_frames_are_all_parsed(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            for frame in (
                status_frame(seq=0, good=11, servo_us=1600, servo_decideg=900),
                ack_frame(77, ACK),
                status_frame(seq=0, good=12, servo_us=1760, servo_decideg=2340),
                ack_frame(78, NAK, code=5),
                version_frame(),
                health_frame(0x02),
            ):
                link.feed(frame)
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 12), "last status not processed")
            stop_worker(worker)
            events = drain(out)
            kinds = [kind for kind, _payload in events]
            self.assertNotIn("error", kinds)
            self.assertEqual(latest.snapshot()[0]["servo_mdeg"], 23400)
            self.assertEqual(latest.snapshot()[0]["servo_us"], 1760)
            acks = [payload for kind, payload in events if kind == "ack"]
            self.assertEqual({a["sequence"] for a in acks}, {77, 78})
            self.assertEqual([a["ok"] for a in acks], [True, False])
            self.assertIn("version", kinds)
            self.assertIn("blepin", kinds)
            self.assertTrue(any(kind == "status_event" and payload.get("kind") == "ble"
                                for kind, payload in events))
            self.assertEqual(link.frames()[0].kind, MSG_VERSION)

    def test_v154_frames_and_features_are_decoded(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            for frame in (
                version_frame(version=(1, 5, 4), features=0x7F37),
                motor_diag_frame(seq=1234, left_cmd=120, right_cmd=-80,
                                 left_rpm=-90, right_rpm=118,
                                 left_setpoint_rpm=-150, right_setpoint_rpm=-200,
                                 last_deny=5, flags3=0x77),
                build_info_frame(seq=5678, version="1.5.4.1"),
                status_frame(seq=0, good=31),
            ):
                link.feed(frame)
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 31))
            stop_worker(worker)
            events = drain(out)
            kinds = [kind for kind, _payload in events]
            self.assertNotIn("error", kinds)
            self.assertIn("motor_diag", kinds)
            self.assertIn("build_info", kinds)

            version = next(payload for kind, payload in events if kind == "version")
            self.assertEqual(version["version"], "1.5.4")
            self.assertEqual(version["features"], 0x7F37)
            self.assertIn("motor-diag", version["feature_names"])
            self.assertIn("build-info", version["feature_names"])
            self.assertTrue(capabilities(version["features"])["motor_diag"])
            self.assertTrue(capabilities(version["features"])["build_info"])

            diag = next(payload for kind, payload in events if kind == "motor_diag")
            self.assertEqual((diag["left_cmd"], diag["right_cmd"]), (120, -80))
            self.assertEqual((diag["left_rpm"], diag["right_rpm"]), (-90, 118))
            self.assertEqual((diag["left_setpoint_rpm"], diag["right_setpoint_rpm"]),
                             (-150, -200))
            self.assertEqual(diag["last_deny"], 5)
            self.assertEqual(diag["last_deny_reason"], "not-armed")
            self.assertEqual(diag["guard_mode_name"], "per-wheel+shared")

            build = next(payload for kind, payload in events if kind == "build_info")
            self.assertEqual(build["version"], "1.5.4.1")
            # The worker only answers; the UI owns the feature-gated queries.
            sent = {frame.kind for frame in link.frames()}
            self.assertNotIn(MSG_MOTOR_DIAG, sent)
            self.assertNotIn(MSG_BUILD_INFO, sent)

    def test_v153_features_do_not_advertise_v154_queries(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            link.feed(version_frame())          # 1.5.3, features 0x1F37
            link.feed(status_frame(seq=0, good=41))
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 41))
            stop_worker(worker)
            events = drain(out)
            version = next(payload for kind, payload in events if kind == "version")
            self.assertEqual(version["version"], "1.5.3")
            self.assertEqual(version["features"], 0x1F37)
            self.assertNotIn("motor-diag", version["feature_names"])
            self.assertNotIn("build-info", version["feature_names"])
            self.assertEqual(capabilities(version["features"]),
                             {"motor_diag": False, "build_info": False, "sys_diag": False})
            sent = {frame.kind for frame in link.frames()}
            self.assertNotIn(MSG_MOTOR_DIAG, sent)
            self.assertNotIn(MSG_BUILD_INFO, sent)
            self.assertNotIn("error", [kind for kind, _payload in events])

    def test_bad_motor_diag_and_build_info_do_not_kill_worker(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            # Valid framing, wrong payload lengths / wrong layout magic.
            link.feed(Frame(MOTOR_DIAG_REPLY, 0, bytes(63)))
            link.feed(Frame(BUILD_INFO_REPLY, 0, bytes(15)))
            link.feed(Frame(MOTOR_DIAG_REPLY, 0, motor_diag_payload(layout=2)))
            link.feed(Frame(BUILD_INFO_REPLY, 0, build_info_payload(layout=2)))
            link.feed(status_frame(seq=0, good=51))
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 51))
            self.assertTrue(worker.is_alive())
            stop_worker(worker)
            events = drain(out)
            warnings = [str(payload) for kind, payload in events if kind == "warn"]
            self.assertTrue(any("MOTOR_DIAG 帧解码失败" in w for w in warnings), warnings)
            self.assertTrue(any("BUILD_INFO 帧解码失败" in w for w in warnings), warnings)
            self.assertNotIn("error", [kind for kind, _payload in events])
            self.assertFalse(any(kind in ("motor_diag", "build_info")
                                 for kind, _payload in events))

    def test_legacy_36b_status_still_received(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            link.feed(status_frame_v1(seq=0, good=61))
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 61))
            stop_worker(worker)
            row = latest.snapshot()[0]
            self.assertEqual(row["layout"], 1)
            self.assertEqual(row["good_frames"], 61)
            self.assertEqual(row["state"], "remote")
            self.assertEqual(row["servo_mdeg"], 23400)
            self.assertEqual(row["bus_mv"], 14800)
            self.assertIsNone(row["rpm_left"])
            self.assertIsNone(row["rpm_right"])
            self.assertNotIn("error", [kind for kind, _payload in drain(out)])

    def test_fragmented_frames_are_reassembled(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            data = (status_frame(seq=0, good=21, servo_us=1500).encode()
                    + status_frame(seq=0, good=22, servo_us=1760).encode()
                    + ack_frame(91, ACK).encode())
            worker, out, latest = start_worker(link)
            for chunk in (data[:10], data[10:37], data[37:90], data[90:]):
                link.feed(chunk)
                time.sleep(0.004)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 22))
            stop_worker(worker)
            events = drain(out)
            self.assertEqual(latest.snapshot()[0]["servo_us"], 1760)
            acks = [payload for kind, payload in events if kind == "ack"]
            self.assertEqual(acks[0]["sequence"], 91)
            self.assertNotIn("error", [kind for kind, _payload in events])

    def test_active_stream_suppresses_status_queries(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            for i in range(1, 4):
                link.feed(status_frame(seq=0, good=i, servo_us=1500 + i * 10))
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(lambda: latest.snapshot()[0] is not None))
            for i in range(4, 15):
                link.feed(status_frame(seq=0, good=i, servo_us=1500 + i * 10))
                time.sleep(0.02)
            stop_worker(worker)
            self.assertEqual(count_status_queries(link), 0)
            self.assertEqual(latest.snapshot()[0]["good_frames"], 14)
            self.assertNotIn("error", [kind for kind, _p in drain(out)])

    def test_query_only_firmware_falls_back_without_storm(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink(auto_respond=True)
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] >= 3, timeout=1.5))
            stop_worker(worker)
            queries = count_status_queries(link)
            self.assertGreaterEqual(queries, 2)
            self.assertLessEqual(queries, 20)
            events = drain(out)
            self.assertNotIn("error", [kind for kind, _p in events])
            self.assertFalse(any(kind == "warn" and "主动遥测超时" in str(p)
                                 for kind, p in events))

    def test_active_stall_switches_to_fallback_and_recovers(self):
        settings = dict(FAST, ACTIVE_TIMEOUT_S=0.1, FALLBACK_INTERVAL_S=0.03)
        with mock.patch.multiple(gui, **settings):
            link = FakeLink(auto_respond=True)
            worker, out, latest = start_worker(link)
            for i in range(1, 5):
                link.feed(status_frame(seq=0, good=i, servo_us=1500 + i * 10))
                time.sleep(0.02)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] >= 4))
            before = count_status_queries(link)
            self.assertTrue(wait_until(
                lambda: count_status_queries(link) > before, timeout=1.5),
                "fallback STATUS query did not start")
            link.feed(status_frame(seq=0, good=99, servo_us=1760))
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 99, timeout=1.0),
                "recovered active status was not processed")
            stop_worker(worker)
            messages = [str(p) for kind, p in drain(out) if kind == "warn"]
            self.assertTrue(any("主动遥测超时" in m for m in messages), messages)
            self.assertTrue(any("主动遥测已恢复" in m for m in messages), messages)

    def test_key_transitions_survive_coalescing(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            for frame in (
                status_frame(seq=0, good=1, state="remote", owner="pc", faults=0x08),
                status_frame(seq=0, good=2, state="standby", owner="none",
                             faults=0, estop=True, ble_link=True, link_degraded=True),
                ack_frame(55, ACK),
                ack_frame(56, NAK, code=5),
                status_frame(seq=0, good=3, state="remote", owner="pc",
                             faults=0, estop=False, ble_link=True),
            ):
                link.feed(frame)
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 3))
            stop_worker(worker)
            events = drain(out)
            status_events = [p for kind, p in events if kind == "status_event"]
            faults = [e for e in status_events if e["kind"] == "fault"]
            self.assertIn(0x08, [e["faults"] for e in faults])
            self.assertIn(0, [e["faults"] for e in faults])
            self.assertGreaterEqual(sum(1 for e in status_events if e["kind"] == "state"), 2)
            self.assertTrue(any(e["kind"] == "estop" and e["active"] for e in status_events))
            self.assertTrue(any(e["kind"] == "estop" and not e["active"] for e in status_events))
            self.assertTrue(any(e["kind"] == "link" and e["degraded"] for e in status_events))
            self.assertTrue(any(e["kind"] == "ble" and e["connected"] for e in status_events))
            self.assertTrue(any(e["kind"] == "ble" and not e["connected"] for e in status_events))
            acks = [p for kind, p in events if kind == "ack"]
            self.assertEqual({a["sequence"] for a in acks}, {55, 56})
            self.assertEqual(latest.snapshot()[0]["owner"], "pc")

    def test_bad_status_does_not_kill_worker(self):
        with mock.patch.multiple(gui, **FAST):
            link = FakeLink()
            # Correct CRC, wrong STATUS payload length: decoder yields, decoder
            # function rejects.  The following valid frame must still be used.
            link.feed(Frame(STATUS_REPLY, 0, bytes(10)))
            link.feed(status_frame(seq=0, good=5, servo_us=1760))
            worker, out, latest = start_worker(link)
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 5))
            self.assertTrue(worker.is_alive())
            stop_worker(worker)
            events = drain(out)
            warnings = [str(p) for kind, p in events if kind == "warn"]
            self.assertTrue(any("STATUS 帧解码失败" in w for w in warnings), warnings)
            self.assertNotIn("error", [kind for kind, _p in events])

    def test_read_exception_is_fatal_and_reported(self):
        link = FakeLink()
        link._read_error = OSError("simulated read failure")
        worker, out, _latest = start_worker(link)
        self.assertTrue(wait_until(lambda: not worker.is_alive(), timeout=1.5))
        worker.join(timeout=1.0)
        events = drain(out)
        self.assertIn("error", [kind for kind, _p in events])
        self.assertIn("simulated read failure",
                      [str(p) for kind, p in events if kind == "error"])

    def test_full_event_queue_does_not_block_latest_snapshot(self):
        link = FakeLink()
        link.feed(status_frame(seq=0, good=7, servo_us=1760))
        out = queue.Queue(maxsize=1)
        out.put(("warn", "occupied"))
        latest = gui.LatestStatus()
        with mock.patch.multiple(gui, **FAST):
            worker = gui.DataWorker(link, out, latest, gui.SequenceSource())
            worker.start()
            self.assertTrue(wait_until(
                lambda: latest.snapshot()[0] is not None
                and latest.snapshot()[0]["good_frames"] == 7))
            stop_worker(worker)
            self.assertGreater(worker.dropped_events, 0)
            self.assertEqual(latest.snapshot()[0]["servo_us"], 1760)


if __name__ == "__main__":
    unittest.main()
