#!/usr/bin/env python3
"""Exercise a Flipper and idle Wi-Fi board over USB. Never install firmware or start RF jobs."""
import argparse
import hashlib
import json
import math
import os
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

from acceptance import (
    COMMANDS,
    CYCLES,
    MAX_GAP_MS,
    ROUNDS,
    SOAK_SECONDS,
    candidate,
    external,
    new_report,
    require,
    validate_board,
)

APP = "/ext/apps/GPIO/fz_wifi_companion.fap"
CLI = b">: "
PROMPT = b"\r\n> "
IDLE = b"\r\nSD state=idle file=none id=0 packets=0 bytes=0 dropped=0" + PROMPT
BUSY = b"\r\nerror: HIL requires idle Home" + PROMPT
BENCH_COMMANDS = (b"sd hil", b"sd hil 63", b"sd hil 65", b"sd hil exit")
HEALTH = re.compile(
    rb"\r\nHIL git=([a-f0-9]{12}) src=(clean|dirty) tick=(\d{10}) heap=(\d{6})\r\n> "
)
APP_PATH = re.compile(r"/ext/(?:[\w-][\w.-]*/)*[\w-][\w.-]*\.fap", re.ASCII)


def utc():
    return datetime.now(timezone.utc).isoformat()


def flipper_port(name, ports):
    for port in ports:
        if (
            os.path.normcase(port.device) == os.path.normcase(name)
            and (port.vid, port.pid) == (0x0483, 0x5740)
            and (port.serial_number or "").startswith("FLIP_")
        ):
            return port.device
    raise ValueError("No matching Flipper on selected port")


class Bench:
    def __init__(self, port, report, app):
        self.port = port
        self.report = report
        self.hw = report["hardware"]
        self.device = report["device"]
        self.app = app
        version = report["version"].rsplit(".", 1)[0]
        self.banner = (
            f"\r\nFZ WiFi Companion {version} - use sd help or help\r\n".encode()
        )
        self.last_tick = None
        self.board_image = None

    def send(self, data):
        require(self.port.write(data) == len(data), "Short USB write")

    def receive(self, suffix, timeout, minimum=0):
        deadline = time.monotonic() + timeout
        data = bytearray()
        while time.monotonic() < deadline and len(data) < 8192:
            data.extend(self.port.read(max(1, self.port.in_waiting)))
            if (
                len(data) >= minimum
                and data.endswith(suffix)
                and time.monotonic() <= deadline
            ):
                return bytes(data)
        raise ValueError(f"Incomplete or excessive USB response ({len(data)} bytes)")

    def cli(self, command):
        self.send(command + b"\r")
        data = self.receive(CLI, 4)
        require(data.startswith(command + b"\r\n"), "Unexpected Flipper CLI echo")
        return data[len(command) + 2 : -len(CLI)]

    def terminal(self, command, minimum=0, timeout=1):
        self.send(command + b"\r")
        return self.receive(PROMPT, timeout, minimum)

    def preflight(self):
        self.receive(CLI, 4)
        self.loader_idle()
        info = self.cli(b"device_info")

        def field(name):
            match = re.search(rb"(?m)^" + name + rb" +: ([\d.]+)\r?$", info)
            require(match, "Missing firmware identity")
            return match[1].decode()

        self.device.update(
            target=field(b"hardware_target"),
            flipper=field(b"firmware_version"),
            api=field(b"firmware_api_major") + "." + field(b"firmware_api_minor"),
        )
        require(
            self.device["target"] == "7"
            and self.device["flipper"] == self.report["firmware"],
            "Use the f7 device with the pinned firmware",
        )

    def loader_idle(self):
        require(
            self.cli(b"loader info").strip() == b"No application is running",
            "Flipper loader is not idle",
        )

    def welcome(self):
        data = self.receive(PROMPT, 4)
        require(
            data.count(self.banner) == 1
            and b"error:" not in data
            and data.split(self.banner)[1].strip() == b">",
            "Missing or noisy startup prompt",
        )

    def launch(self):
        self.send(f'loader open "{self.app}" --hil\r'.encode())
        self.welcome()
        require(self.terminal(b"sd status") == IDLE, "Recorder must start idle")
        self.health()
        self.radio_idle()

    def exit(self, queued=False):
        self.send(b"sd hil\rsd hil exit\r" if queued else b"sd hil exit\r")
        data = self.receive(CLI, 5)
        if queued:
            self.check_health(data[:64])
            data = data[64:]
        require(
            data.startswith(b"\r\nHIL Back" + PROMPT), "Missing Back acknowledgement"
        )
        self.loader_idle()

    def radio_idle(self):
        data = self.terminal(b"status")
        require(
            re.findall(rb"(?m)^STATUS radio=(\w+)\b", data) == [b"idle"]
            and b"error:" not in data,
            "Board must report an idle radio",
        )

    def board_version(self):
        data = self.terminal(b"version")
        versions = [line for line in data.splitlines() if line.startswith(b"VERSION ")]
        require(len(versions) == 1 and b"error:" not in data, "Missing board version")
        fields = {}
        for token in versions[0].decode("ascii").split()[1:]:
            key, sep, value = token.partition("=")
            require(sep and key not in fields, "Malformed board version")
            fields[key] = value
        require(
            fields.get("schema") == "1" and fields.get("app") == "fz-wifi",
            "Unexpected board firmware",
        )
        board = {
            key: fields.get(field, "")
            for key, field in (
                ("board", "version"),
                ("board_git", "git"),
                ("board_state", "state"),
                ("board_profile", "profile"),
            )
        }
        validate_board(board)
        # Two locally modified images can report the same Git revision and state.
        image = tuple(fields.get(key) for key in ("idf", "built", "elf"))
        if self.board_image is None:
            self.board_image = image
        require(image == self.board_image, "Board image changed")
        for key, value in board.items():
            require(self.device.setdefault(key, value) == value, "Board build changed")

    def health(self, count=1):
        data = self.terminal(b"\r".join([b"sd hil"] * count), 64 * count)
        self.check_health(data, count)

    def check_health(self, data, count=1):
        require(len(data) == 64 * count, "Wrong CDC packet length")
        for offset in range(0, len(data), 64):
            packet = data[offset : offset + 64]
            require(
                not packet.startswith(b"\r\nerror: HIL health unavailable"),
                "HIL health unavailable. Check build identity and heap.",
            )
            sample = HEALTH.fullmatch(packet)
            require(sample, "Malformed HIL packet")
            git, source, tick, heap = sample.groups()
            require(git.decode() == self.report["commit"][:12], "Wrong app commit")
            require(
                source == b"clean" or self.report["mode"] == "smoke",
                "Dirty release build",
            )
            self.device.update(git=git.decode(), source=source.decode())
            now = int(tick)
            if self.last_tick is not None:
                # The device counter wraps after about 49 days.
                require(
                    (now - self.last_tick) % (1 << 32) < 30_000,
                    "Device tick discontinuity",
                )
            self.last_tick = now
            free = int(heap)
            require(free > 0, "No free heap reported")
            self.hw["min_heap"] = min(self.hw.get("min_heap", free), free)
            self.hw["max_heap"] = max(self.hw.get("max_heap", free), free)

    def boundaries(self):
        for length in (63, 65):
            probe = self.terminal(f"sd hil {length}".encode())
            require(
                probe == b"\r\n" + b"X" * (length - 6) + PROMPT,
                f"Wrong {length}-byte CDC reply",
            )
        self.health(2)
        help_text = self.terminal(b"sd help")
        require(
            help_text.startswith(b"\r\nsd info |") and help_text.count(b"\r\n") == 6,
            "Malformed SD help",
        )
        for length in (63, 64, 65, 127, 128):
            reply = self.terminal(b"sd " + b"x" * (length - 3))
            expected = (
                help_text
                if length < 128
                else b"error: invalid or overlong command" + PROMPT
            )
            require(reply == expected, f"Input boundary {length} failed")
        self.send(b"sd stax\x08tus\r")
        require(self.receive(PROMPT, 1) == IDLE, "Backspace editing failed")
        self.send(b"\nsd status\n")
        require(self.receive(PROMPT, 1) == IDLE, "Split CRLF failed")

    def reconnect(self):
        self.send(b"sd stat")
        time.sleep(0.1)
        self.port.dtr = False
        time.sleep(0.15)
        self.port.dtr = True
        self.welcome()
        require(self.terminal(b"sd status") == IDLE, "Partial input survived reconnect")

    def record(self, index):
        info = self.terminal(b"sd info")
        size = re.fullmatch(rb"\r\nSD total=(\d+) free=(\d+) bytes\r\n> ", info)
        require(size and 0 < int(size[2]) <= int(size[1]), "SD unavailable or full")
        path = self.terminal(b"sd log on", timeout=5)[2 : -len(PROMPT)]
        require(
            re.fullmatch(rb"/ext/apps_data/fz_wifi/logs/session_\d{6}\.log", path),
            "Could not create an exclusive session log",
        )
        try:
            for command in BENCH_COMMANDS:
                require(
                    self.terminal(command) == BUSY,
                    "HIL control accepted with an open log",
                )
            for _ in range(index):
                require(
                    self.terminal(b"sd status") == IDLE,
                    "Recorder changed while logging",
                )
        finally:
            require(
                self.terminal(b"sd log off", timeout=5)
                == b"\r\nSession logging disabled" + PROMPT,
                "Could not close session log",
            )
        return path

    def readback(self, path, index):
        refusals = b"".join(b"> " + command + BUSY[:-2] for command in BENCH_COMMANDS)
        expected = (
            path
            + b"\r\n"
            + refusals
            + (b"> sd status" + IDLE[:-2]) * index
            + b"> sd log off\r\n"
        )
        data = self.cli(b'storage read "' + path + b'"')
        header = f"Size: {len(expected)}\r\n".encode()
        require(
            data == header + expected + b"\r\n\r\n",
            "SD readback size or contents differ",
        )
        return hashlib.sha256(expected).hexdigest()

    def regression(self, index):
        result = dict.fromkeys(("UART-01", "USB-01", "REC-01", "SD-01"), "untested")
        result["round"] = index
        self.hw["rounds"].append(result)
        result["UART-01"] = "failed"
        self.launch()
        self.board_version()
        result["UART-01"] = "passed"
        result["USB-01"] = "failed"
        self.boundaries()
        result["USB-01"] = "passed"
        result["REC-01"] = "failed"
        self.reconnect()
        self.radio_idle()
        result["REC-01"] = "passed"
        result["SD-01"] = "failed"
        path = self.record(index)
        self.exit(queued=True)
        result["log_sha256"] = self.readback(path, index)
        result["SD-01"] = "passed"

    def stress(self, count):
        # Python 3.12 on Windows uses a coarse tick counter for monotonic().
        start = time.perf_counter()
        self.hw["max_reply_us"] = 0
        for i in range(count):
            sent = time.perf_counter()
            if i % 2:
                self.health()
            else:
                require(self.terminal(b"sd status") == IDLE, "Invalid stress reply")
            elapsed = math.ceil((time.perf_counter() - sent) * 1_000_000)
            require(elapsed <= 1_000_000, "USB reply took over a second")
            self.hw["max_reply_us"] = max(self.hw["max_reply_us"], elapsed)
            self.hw["commands"] += 1
        self.hw["stress_ms"] = math.ceil((time.perf_counter() - start) * 1000)

    def soak(self, seconds):
        self.board_version()
        self.health()
        start = last = time.monotonic()
        self.hw.update(samples=1, max_gap_ms=0, soak_ms=0)
        while last - start < seconds:
            time.sleep(1)
            if self.hw["samples"] % 60 == 0:
                self.radio_idle()
                print("Soak elapsed", int(last - start), "seconds", flush=True)
            require(self.terminal(b"sd status") == IDLE, "Recorder changed during soak")
            previous = self.last_tick
            self.health()
            now = time.monotonic()
            device_ms = (self.last_tick - previous) % (1 << 32)
            gap = max(math.ceil((now - last) * 1000), device_ms)
            require(
                device_ms and gap <= MAX_GAP_MS,
                "Soak heartbeat gap or frozen device tick",
            )
            self.hw["max_gap_ms"] = max(self.hw["max_gap_ms"], gap)
            self.hw["samples"] += 1
            self.hw["soak_ms"] = int((now - start) * 1000)
            last = now
        self.radio_idle()
        self.board_version()

    def run(self):
        smoke = self.report["mode"] == "smoke"
        rounds = 1 if smoke else ROUNDS
        cycles = 2 if smoke else CYCLES
        self.preflight()
        self.hw["status"] = "failed"
        for index in range(1, rounds + 1):
            self.regression(index)
            print("Passed hardware round", index, flush=True)
        print(
            "Board profile",
            self.device["board_profile"],
            "source",
            self.device["board_state"],
            flush=True,
        )
        for index in range(1, cycles + 1):
            self.launch()
            if index == 1:
                self.stress(100 if smoke else COMMANDS)
                print("Verified consecutive commands", self.hw["commands"], flush=True)
            if index == cycles:
                self.soak(5 if smoke else SOAK_SECONDS)
            self.exit()
            self.hw["cycles"] = index
            if index % 10 == 0:
                print("Verified launch/exit cycles", index, flush=True)
        self.hw["status"] = "passed"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--port", required=True, help="Flipper USB serial device, for example COM5"
    )
    parser.add_argument(
        "--report", required=True, type=Path, help="New private JSON file outside Git"
    )
    parser.add_argument(
        "--app", default=APP, help="Path of candidate FAP on the Flipper SD card"
    )
    parser.add_argument(
        "--smoke", action="store_true", help="Short check, never accepted for release"
    )
    args = parser.parse_args()
    try:
        import serial
        from serial.tools import list_ports

        require(APP_PATH.fullmatch(args.app), "Use an absolute app path on /ext")
        report = new_report(candidate(clean=not args.smoke), args.smoke)
        with external(args.report).open("x", encoding="utf-8") as output:
            report["started_utc"] = utc()
            report["hardware"]["status"] = "blocked"
            try:
                name = flipper_port(args.port, list_ports.comports())
                with serial.Serial(
                    name, 115200, timeout=0.025, write_timeout=1
                ) as port:
                    Bench(port, report, args.app).run()
            except BaseException as exc:
                report["interruption"] = str(exc) or type(exc).__name__
                raise
            finally:
                report["finished_utc"] = utc()
                json.dump(report, output, indent=2)
        print(
            "Smoke only. Release blocked."
            if args.smoke
            else "HIL passed. Complete private review."
        )
    except (OSError, ImportError, ValueError, KeyboardInterrupt) as exc:
        sys.exit(
            f'HIL incomplete. {exc or "Interrupted"}. Check device state before retrying.'
        )


if __name__ == "__main__":
    main()
