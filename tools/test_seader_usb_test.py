import json
import tempfile
import unittest
from pathlib import Path

import seader_usb_test as sut


class FakePort:
    def __init__(self, incoming, on_write=None):
        self.incoming = bytearray(incoming)
        self.written = bytearray()
        self.on_write = on_write

    @property
    def in_waiting(self):
        return len(self.incoming)

    def read(self, count):
        part = self.incoming[:count]
        del self.incoming[:count]
        return bytes(part)

    def write(self, data):
        self.written.extend(data)
        if self.on_write:
            self.incoming.extend(self.on_write(data))


class ProtocolTests(unittest.TestCase):
    def test_split_frame_and_embedded_magic(self):
        wire = sut.encode(sut.VIRTUAL_TX, 2, 7, b"\x7eST\x00")
        parser = sut.Parser()
        self.assertEqual(list(parser.feed(wire[:5])), [])
        frames = list(parser.feed(wire[5:]))
        self.assertEqual(frames[0]["payload"], b"\x7eST\x00")
        self.assertEqual(frames[0]["sequence"], 7)

    def test_corrupt_frame_rejected(self):
        wire = bytearray(sut.encode(sut.VIRTUAL_RX, 2, 0, b"\x2e"))
        wire[-3] ^= 1
        with self.assertRaises(ValueError):
            list(sut.Parser().feed(wire))

    def test_result_distinguishes_data_from_relock_failure(self):
        payload = b"\x03\x01\x01\x00\x01Public state unclear"
        self.assertEqual(sut.classify_result(payload, "sio")[0], 2)
        self.assertEqual(sut.classify_result(b"\x03\x00\x01\x00\x00Read failed", "sio")[0], 1)
        self.assertEqual(sut.classify_result(b"\x03\x01\x01\x01\x00", "sio")[0], 0)

    def test_status_decodes_heap_and_largest_block(self):
        payload = b"\x02" + bytes(11) + (40000).to_bytes(4, "little") + \
            (24000).to_bytes(4, "little")
        self.assertEqual(sut.status_memory(payload), (40000, 24000))
        self.assertIsNone(sut.status_memory(payload[:12]))

    def test_status_polling_pauses_during_uhf_read(self):
        self.assertEqual(sut.status_poll_interval(None, False, False, 1.0, 7), 0)
        self.assertEqual(sut.status_poll_interval(None, False, False, 1.0, 7, True), 1.0)
        self.assertEqual(sut.status_poll_interval("sio", False, True, 1.0, 6), 0)
        self.assertEqual(sut.status_poll_interval(None, False, False, 1.0, 6), 1.0)

    def test_replay_board_class_follows_captured_uart(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.jsonl"
            path.write_text(json.dumps({"side": "app", "port": 1}) + "\n")
            self.assertEqual(sut.replay_board_class(path), 2)
            path.write_text(json.dumps({"side": "app", "port": 2}) + "\n")
            self.assertEqual(sut.replay_board_class(path), 3)
            path.write_text(json.dumps({"side": "app", "port": 2}) + "\n" +
                            json.dumps({"side": "app", "kind": 6, "payload": "0702"}) + "\n")
            self.assertEqual(sut.replay_board_class(path), 2)

    def test_replay_rejects_wrong_app_command(self):
        entries = [
            {"format": "seader-usb-test", "version": 1},
            {"side": "app", "kind": sut.VIRTUAL_TX, "port": 2,
             "sequence": 0, "payload": "bb00220000227e", "t_ns": 1},
        ]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.jsonl"
            path.write_text("".join(json.dumps(entry) + "\n" for entry in entries))
            port = FakePort(sut.encode(sut.VIRTUAL_TX, 2, 0, b"wrong"))
            with self.assertRaisesRegex(ValueError, "diverged"):
                sut.run_replay(port, path, 0)

    def test_replay_rejects_capture_without_final_result(self):
        entries = [
            {"format": "seader-usb-test", "version": 1},
            {"side": "app", "kind": sut.VIRTUAL_TX, "port": 2,
             "sequence": 0, "payload": "22", "t_ns": 1},
        ]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.jsonl"
            path.write_text("".join(json.dumps(entry) + "\n" for entry in entries))
            port = FakePort(sut.encode(sut.VIRTUAL_TX, 2, 0, b"\x22"))
            with self.assertRaisesRegex(ValueError, "no terminal"):
                sut.run_replay(port, path, 0)

    def test_replay_supplies_recorded_reply_and_checks_relock_warning(self):
        result = b"\x03\x01\x01\x00\x01Public state unclear"
        entries = [
            {"format": "seader-usb-test", "version": 1},
            {"side": "app", "kind": sut.VIRTUAL_TX, "port": 2,
             "sequence": 0, "payload": "bb00e50008", "t_ns": 1},
            {"side": "host", "kind": sut.VIRTUAL_RX, "port": 2,
             "sequence": 0, "payload": "bb01ff00012e2f7e", "t_ns": 10000001},
            {"side": "app", "kind": 6, "port": 4,
             "sequence": 1, "payload": result.hex(), "t_ns": 20000001},
        ]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "trace.jsonl"
            path.write_text("".join(json.dumps(entry) + "\n" for entry in entries))
            port = FakePort(
                sut.encode(sut.VIRTUAL_TX, 2, 0, b"\xbb\x00\xe5\x00\x08"),
                on_write=lambda _: sut.encode(6, 4, 1, result),
            )
            sut.run_replay(port, path, 0)
            forwarded = list(sut.Parser().feed(port.written))
            self.assertEqual(forwarded[0]["payload"], bytes.fromhex("bb01ff00012e2f7e"))


if __name__ == "__main__":
    unittest.main()
