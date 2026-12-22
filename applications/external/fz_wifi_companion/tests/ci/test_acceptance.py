"""Exercise the release gate and HIL protocol without a serial driver or hardware."""

import contextlib
import io
import json
import ntpath
import re
import subprocess
import sys
import tempfile
import unittest
from copy import deepcopy
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import acceptance as gate
import hil

IDENTITY = {
    "profile": gate.PROFILE,
    "plan": "a" * 64,
    "commit": "b" * 40,
    "version": "1.2.0",
    "firmware": "1.5.1",
}


class Fixture:
    """A virtual clock plus fragmented USB replies for one synthetic device."""

    def __init__(self):
        self.now = 0.0
        self.buffer = b">: "
        self.log = b""
        self.logging = False
        self.logs = 0
        self.launches = 0
        self.exits = 0
        self.banner = b"\r\nFZ WiFi Companion 1.2 - use sd help or help\r\n> "
        self.commands = []
        self.drop_health = False
        self.drop_ack = False
        self.board = b"profile=wifi state=clean"
        self.corrupt_log = False
        self.log_delay = 0
        self.reply_at = 0
        self.allow_busy_probe = False

    def monotonic(self):
        return self.now

    def perf_counter(self):
        return self.now

    def sleep(self, duration):
        self.now += duration

    @property
    def in_waiting(self):
        return min(17, len(self.buffer))

    def read(self, size):
        if self.now < self.reply_at:
            self.sleep(0.025)
            return b""
        self.sleep(0.0005 if self.buffer else 0.025)
        data, self.buffer = self.buffer[:size], self.buffer[size:]
        return data

    @property
    def dtr(self):
        return True

    @dtr.setter
    def dtr(self, value):
        if value:
            self.buffer += self.banner

    def write(self, data):
        self.commands.append(data)
        if data == b"sd stat":
            return len(data)
        command = data.rstrip(b"\r")
        if command == b"loader info":
            self.buffer += command + b"\r\nNo application is running\r\n\r\n>: "
        elif command == b"device_info":
            self.buffer += (
                command + b"\r\nhardware_target : 7\r\nfirmware_version : 1.5.1\r\n"
                b"firmware_api_major : 88\r\nfirmware_api_minor : 2\r\n>: "
            )
        elif command.startswith(b"loader open ") and command.endswith(b" --hil"):
            self.launches += 1
            self.buffer += self.banner
        elif (
            self.logging and command.startswith(b"sd hil") and not self.allow_busy_probe
        ):
            self.buffer += b"\r\nerror: HIL requires idle Home\r\n> "
            self.log += b"> " + command + b"\r\nerror: HIL requires idle Home\r\n"
        elif command in (b"sd hil exit", b"sd hil\rsd hil exit"):
            if command.startswith(b"sd hil\r"):
                self.write(b"sd hil\r")
            self.exits += 1
            if not self.drop_ack:
                self.buffer += b"\r\nHIL Back\r\n> "
            self.buffer += b"Hello\r\n>: "
        elif command in (b"sd hil 63", b"sd hil 65"):
            self.buffer += (
                b"\r\n" + b"X" * (57 if command.endswith(b"63") else 59) + b"\r\n> "
            )
        elif command in (b"sd hil", b"sd hil\rsd hil"):
            # Start close to the 32-bit device tick wrap.
            tick = (2**32 - 200 + int(self.now * 1000)) % 2**32
            if not self.drop_health:
                packet = (
                    b"\r\nHIL git=bbbbbbbbbbbb src=clean tick=%010d heap=025001\r\n> "
                    % tick
                )
                self.buffer += packet * command.count(b"sd hil")
        elif command in (b"sd status", b"\nsd status\n", b"sd stax\x08tus"):
            self.buffer += hil.IDLE
            if self.logging:
                self.log += b"> sd status\r\nSD state=idle file=none id=0 packets=0 bytes=0 dropped=0\r\n"
        elif command == b"status":
            self.buffer += b"\r\nSTATUS radio=idle aps=0\r\n> "
        elif command == b"version":
            self.buffer += (
                b"\r\nVERSION schema=1 app=fz-wifi version=1.2 git=unknown "
                + self.board
                + b"\r\n> "
            )
        elif command == b"sd info":
            self.buffer += b"\r\nSD total=2048 free=1024 bytes\r\n> "
        elif command == b"sd log on":
            self.reply_at = self.now + self.log_delay
            self.logging = True
            self.logs += 1
            self.log = b"/ext/apps_data/fz_wifi/logs/session_%06d.log\r\n" % self.logs
            self.buffer += b"\r\n" + self.log + b"> "
        elif command == b"sd log off":
            self.reply_at = self.now + self.log_delay
            self.logging = False
            self.log += b"> sd log off\r\n"
            self.buffer += b"\r\nSession logging disabled\r\n> "
        elif command.startswith(b"storage read "):
            payload = (
                self.log.replace(b"idle", b"FAIL") if self.corrupt_log else self.log
            )
            self.buffer += (
                command + b"\r\nSize: %d\r\n" % len(payload) + payload + b"\r\n\r\n>: "
            )
            self.log = b""
        elif command == b"sd help" or command.startswith(b"sd xxx"):
            self.buffer += (
                b"\r\nsd info |\r\n2\r\n3\r\n4\r\n5\r\n> "
                if len(command) <= 127
                else b"error: invalid or overlong command\r\n> "
            )
        else:
            raise AssertionError("Unexpected command in test")
        return len(data)


def simulate(port, report):
    with patch.object(hil, "time", port), contextlib.redirect_stdout(io.StringIO()):
        hil.Bench(port, report, hil.APP).run()


class HardwareTests(unittest.TestCase):
    def test_device_selection_and_versioned_fap_paths(self):
        port = SimpleNamespace(
            device="COM5", vid=0x0483, pid=0x5740, serial_number="FLIP_mock"
        )
        with patch.object(hil.os, "path", ntpath):
            self.assertEqual(hil.flipper_port("com5", [port]), "COM5")
            port.vid = 0
            with self.assertRaises(ValueError):
                hil.flipper_port("COM5", [port])
        self.assertTrue(hil.APP_PATH.fullmatch("/ext/test.1/companion-1.0.0.fap"))
        for path in ("/ext/../other.fap", "/ext/app.fap\r", '/ext/foo" --hil.fap'):
            self.assertFalse(hil.APP_PATH.fullmatch(path))

    def test_missing_exit_ack_fails_even_if_cli_returns(self):
        port = Fixture()
        port.drop_ack = True
        with self.assertRaisesRegex(ValueError, "acknowledgement"):
            simulate(port, gate.new_report(IDENTITY, False))
        self.assertIn(b"sd hil\rsd hil exit\r", port.commands)
        self.assertEqual(port.exits, 1)

    def test_board_identity_changes_and_ambiguous_fields_fail(self):
        port = Fixture()
        port.buffer = b""
        bench = hil.Bench(port, gate.new_report(IDENTITY, False), hil.APP)
        bench.board_version()
        for value in (
            b"profile=wifi_legacy state=clean",
            b"profile=wifi state=dirty",
            b"profile=wifi state=clean state=clean",
            b"profile=wifi",
        ):
            port.board = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                bench.board_version()

    def test_smoke_is_always_ineligible(self):
        port = Fixture()
        report = gate.new_report(IDENTITY, True)
        simulate(port, report)
        self.assertEqual(port.exits, 3)
        self.assertEqual(report["hardware"]["commands"], 100)
        self.assertEqual(report["mode"], "smoke")

    def test_log_open_and_sync_have_separate_bounded_timeouts(self):
        port = Fixture()
        port.log_delay = 2
        simulate(port, gate.new_report(IDENTITY, True))
        self.assertIn(b"sd hil 63\r", port.commands)
        port = Fixture()
        port.log_delay = 6
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            simulate(port, gate.new_report(IDENTITY, True))
        self.assertEqual(port.commands[-1], b"sd log on\r")

    def test_accepted_busy_probe_fails_and_closes_log(self):
        port = Fixture()
        port.allow_busy_probe = True
        with self.assertRaisesRegex(ValueError, "open log"):
            simulate(port, gate.new_report(IDENTITY, True))
        self.assertEqual(port.commands[-2:], [b"sd hil\r", b"sd log off\r"])
        self.assertEqual(port.exits, 0)

    def test_unavailable_health_fails_without_a_followup_write(self):
        port = Fixture()
        port.drop_health = True
        port.buffer = b"\r\n" + b"error: HIL health unavailable".ljust(58) + hil.PROMPT
        with self.assertRaisesRegex(ValueError, "health unavailable"):
            hil.Bench(port, gate.new_report(IDENTITY, True), hil.APP).health()
        self.assertEqual(port.commands, [b"sd hil\r"])

    def test_dirty_image_change_with_same_git_and_profile(self):
        port = Fixture()
        port.buffer = b""
        port.board = b"profile=wifi state=dirty elf=0123456789abcdef"
        bench = hil.Bench(port, gate.new_report(IDENTITY, False), hil.APP)
        bench.board_version()
        self.assertEqual(bench.device["board_state"], "dirty")
        port.board = b"profile=wifi state=dirty elf=fedcba9876543210"
        with self.assertRaisesRegex(ValueError, "image changed"):
            bench.board_version()

    def test_missing_terminator_does_not_send_a_followup(self):
        port = Fixture()
        port.drop_health = True
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            simulate(port, gate.new_report(IDENTITY, False))
        self.assertEqual(port.commands[-1], b"sd hil\r")

    def test_wrong_commit_and_dirty_build(self):
        for packet in (b"git=aaaaaaaaaaaa src=clean", b"git=bbbbbbbbbbbb src=dirty"):
            port = Fixture()
            port.buffer = b"\r\nHIL " + packet + b" tick=0000000000 heap=000001\r\n> "
            port.drop_health = True
            with self.assertRaises(ValueError):
                hil.Bench(port, gate.new_report(IDENTITY, False), hil.APP).health()

    def test_readback_corruption_stops_on_first_round(self):
        port = Fixture()
        port.corrupt_log = True
        report = gate.new_report(IDENTITY, False)
        with self.assertRaisesRegex(ValueError, "SD readback"):
            simulate(port, report)
        self.assertEqual(port.launches, 1)
        self.assertEqual(report["hardware"]["status"], "failed")

    def test_host_sleep_cannot_complete_soak(self):
        port = Fixture()
        port.buffer = b""
        normal_sleep = port.sleep
        port.sleep = lambda seconds: normal_sleep(6 if seconds == 1 else seconds)
        with patch.object(hil, "time", port), self.assertRaisesRegex(
            ValueError, "heartbeat"
        ):
            hil.Bench(port, gate.new_report(IDENTITY, False), hil.APP).soak(5)

    def test_device_tick_must_advance_even_when_transport_responds(self):
        port = Fixture()
        port.buffer = b""
        bench = hil.Bench(port, gate.new_report(IDENTITY, False), hil.APP)
        bench.last_tick = 123
        with patch.object(hil, "time", port), patch.object(
            bench, "health"
        ), self.assertRaisesRegex(ValueError, "frozen device tick"):
            bench.soak(5)

    def test_stress_records_sub_tick_replies(self):
        port = Fixture()
        port.buffer = b""
        bench = hil.Bench(port, gate.new_report(IDENTITY, True), hil.APP)
        with patch.object(hil, "time", port), patch.object(
            port, "monotonic", lambda: int(port.now * 64) / 64
        ):
            bench.stress(2)
        self.assertGreater(bench.hw["max_reply_us"], 0)
        self.assertLess(bench.hw["max_reply_us"], 15625)

    def test_missing_flipper_leaves_a_blocked_report(self):
        serial_tools = SimpleNamespace(list_ports=SimpleNamespace(comports=list))
        modules = {"serial": SimpleNamespace(), "serial.tools": serial_tools}
        with tempfile.TemporaryDirectory() as temp, patch.dict(
            sys.modules, modules
        ), patch.object(hil, "candidate", return_value=IDENTITY):
            output = Path(temp) / "blocked.json"
            args = ["hil.py", "--port", "COM5", "--report", str(output)]
            with patch.object(sys, "argv", args), self.assertRaisesRegex(
                SystemExit, "No matching"
            ):
                hil.main()
            report = json.loads(output.read_text())
            self.assertEqual(report["hardware"]["status"], "blocked")
            self.assertEqual(report["review"]["REG-01"]["status"], "untested")
            self.assertIn("interruption", report)


class ReleaseGateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.port = Fixture()
        cls.report = gate.new_report(IDENTITY, False)
        simulate(cls.port, cls.report)
        cls.report.update(
            started_utc="2026-01-01T10:00:00+00:00",
            finished_utc="2026-01-01T11:10:00+00:00",
            approved_by="Private tester",
        )
        for item in cls.report["review"].values():
            item.update(
                status="passed",
                actual="Private observation",
                evidence="Private reference",
            )
        cls.report["incidents"] = dict.fromkeys(gate.INCIDENTS, 0)
        cls.summary = gate.attest(cls.report, IDENTITY)

    def test_full_workload_and_privacy(self):
        self.assertEqual(self.port.launches, 103)
        self.assertEqual(self.port.exits, 103)
        self.assertEqual(self.port.logs, 3)
        hw = self.summary["hardware"]
        self.assertEqual(hw["commands"], 10_000)
        self.assertGreaterEqual(hw["soak_ms"], 3_600_000)
        message = gate.tag_message(self.summary)
        for text in ("Private", "/ext", "session_", "approved_by"):
            self.assertNotIn(text, message)
        self.assertRaises(ValueError, gate.external, ROOT / "result.json")

    def test_every_critical_case_has_a_plan_entry(self):
        plan = (ROOT / "docs/acceptance.md").read_text(encoding="utf-8")
        cases = re.findall(r"(?m)^\| ([A-Z]+-\d+) \|", plan)
        self.assertCountEqual(
            cases,
            [
                *gate.REVIEW,
                "HOST-01",
                "UART-01",
                "USB-01",
                "REC-01",
                "SD-01",
                "ROUND-01",
                "STRESS-01",
                "LIFE-01",
                "SOAK-01",
            ],
        )

    def test_each_gate_is_required_on_hosted_runner(self):
        for key, value in (
            ("status", "failed"),
            ("commands", 9999),
            ("cycles", 99),
            ("soak_ms", 3_599_999),
            ("samples", 3),
            ("max_gap_ms", 5001),
            ("max_reply_us", 1_000_001),
            ("rounds", []),
            ("min_heap", False),
            ("unexpected", "Private text"),
        ):
            with self.subTest(key=key), self.assertRaises(ValueError):
                summary = deepcopy(self.summary)
                summary["hardware"][key] = value
                gate.validate(summary, IDENTITY)
        for key in (
            "commit",
            "plan",
            "profile",
            "version",
            "firmware",
            "mode",
            "report_sha256",
        ):
            with self.subTest(key=key), self.assertRaises(ValueError):
                gate.validate(dict(self.summary, **{key: "smoke"}), IDENTITY)
        for key in gate.INCIDENTS:
            for value in (1, None, False):
                with self.subTest(key=key), self.assertRaises(ValueError):
                    summary = deepcopy(self.summary)
                    summary["incidents"][key] = value
                    gate.validate(summary, IDENTITY)

    def test_missing_or_repeated_round_cannot_pass(self):
        for key, value in (
            ("round", 1),
            ("USB-01", "failed"),
            ("UART-01", "blocked"),
            ("SD-01", "untested"),
            ("REC-01", "failed"),
            ("log_sha256", self.summary["hardware"]["rounds"][0]["log_sha256"]),
        ):
            with self.subTest(key=key), self.assertRaises(ValueError):
                summary = deepcopy(self.summary)
                summary["hardware"]["rounds"][1][key] = value
                gate.validate(summary, IDENTITY)

    def test_incomplete_review_or_device_identity(self):
        for case in gate.REVIEW:
            for key, value in (
                ("actual", " "),
                ("evidence", ""),
                ("status", "untested"),
                ("status", "blocked"),
                ("status", "failed"),
            ):
                with self.subTest(case=case, key=key), self.assertRaises(ValueError):
                    report = deepcopy(self.report)
                    report["review"][case][key] = value
                    gate.attest(report, IDENTITY)
        for field in self.report["device"]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                report = deepcopy(self.report)
                report["device"][field] = ""
                gate.attest(report, IDENTITY)
        with self.assertRaises(ValueError):
            gate.attest(dict(self.report, approved_by=""), IDENTITY)
        for changes in ({"unexpected": "extra"}, {"actual": 1}, {"evidence": []}):
            with self.assertRaises(ValueError):
                report = deepcopy(self.report)
                report["review"]["REG-01"].update(changes)
                gate.attest(report, IDENTITY)
        with self.assertRaises(ValueError):
            gate.attest(
                dict(self.report, device=dict(self.report["device"], extra="x")),
                IDENTITY,
            )
        for invalid in (None, [], "invalid", {}):
            with self.subTest(invalid=invalid):
                with self.assertRaisesRegex(ValueError, "device fields"):
                    gate.attest(dict(self.report, device=invalid), IDENTITY)
                report = deepcopy(self.report)
                report["review"]["MENU-01"] = invalid
                with self.assertRaisesRegex(ValueError, "MENU-01 fields"):
                    gate.attest(report, IDENTITY)
        for field, value in (
            ("mode", "smoke"),
            ("interruption", "disconnect"),
            ("finished_utc", "2026-01-01T10:59:59+00:00"),
        ):
            with self.subTest(field=field), self.assertRaises(ValueError):
                gate.attest(dict(self.report, **{field: value}), IDENTITY)

    def test_annotated_tag_round_trip_in_an_isolated_repository(self):
        with tempfile.TemporaryDirectory() as temp, patch.object(
            gate, "ROOT", Path(temp) / "repo"
        ):

            def git(*args):
                return subprocess.check_output(
                    [
                        "git",
                        "-c",
                        "user.name=Fixture",
                        "-c",
                        "user.email=test@example.invalid",
                        "-c",
                        "tag.gpgSign=false",
                        "-c",
                        "commit.gpgSign=false",
                        *args,
                    ],
                    cwd=gate.ROOT,
                    text=True,
                    stderr=subprocess.PIPE,
                ).strip()

            (gate.ROOT / "docs").mkdir(parents=True)
            (gate.ROOT / "docs/acceptance.md").write_text("Synthetic plan")
            (gate.ROOT / "release.json").write_text(
                '{"version":"1.2.0","firmware_sdk":"1.5.1"}'
            )
            git("init")
            git("add", "docs/acceptance.md", "release.json")
            git("commit", "-m", "fixture")
            expected = gate.candidate()
            tag = "v1.2.0"
            git("tag", tag)
            with self.assertRaisesRegex(ValueError, "annotated"):
                gate.verify_tag(tag, expected)
            git("tag", "-fa", tag, "-m", "Release v1.2.0")
            with self.assertRaisesRegex(ValueError, "summary"):
                gate.verify_tag(tag, expected)
            report = deepcopy(self.report)
            report.update(expected)
            report["device"]["git"] = expected["commit"][:12]
            private = Path(temp) / "results.json"
            private.write_text(json.dumps(report))
            with patch.object(
                sys, "argv", ["acceptance.py", "--report", str(private)]
            ), contextlib.redirect_stdout(io.StringIO()):
                gate.main()
            git("tag", "-fa", tag, "-F", str(private.with_suffix(".tag.txt")))
            gate.verify_tag(tag, expected)
            annotation = private.with_suffix(".tag.txt").read_text()
            for kind in ("SSH", "PGP"):
                # Exercise Git's signature boundary, independent of key availability.
                block = f"-----BEGIN {kind} SIGNATURE-----\nfixture\n-----END {kind} SIGNATURE-----"
                git("tag", "-fa", tag, "-m", annotation + block)
                gate.verify_tag(tag, expected)
                git("tag", "-fa", tag, "-m", annotation + block + "\nextra text")
                with self.assertRaises(ValueError):
                    gate.verify_tag(tag, expected)
            with self.assertRaises(ValueError):
                gate.verify_tag(tag, IDENTITY)
            (gate.ROOT / "docs/acceptance.md").write_text("Changed")
            with self.assertRaisesRegex(ValueError, "clean"):
                gate.candidate()


if __name__ == "__main__":
    unittest.main()
