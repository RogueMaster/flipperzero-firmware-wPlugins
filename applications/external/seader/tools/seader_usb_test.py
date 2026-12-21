#!/usr/bin/env python3
"""Inline USB broker for a SEADER_USB_TEST_MODE build.

CDC0 is the Seader side; CDC1 is the physical UART side. Traces contain raw
SAM and UHF bytes, including credential data and test passwords.
"""

import argparse
import array
import fcntl
import json
import os
import select
import sys
import termios
import time

MAGIC = b"ST"
VERSION = 1
MAX_PAYLOAD = 384
VIRTUAL_TX, VIRTUAL_RX, PHYSICAL_TX, PHYSICAL_RX = 1, 2, 3, 4
CONTROL = 5
COMMANDS = {"sio": 1, "epc": 2, "tid": 3, "relock": 4}


class SerialPort:
    def __init__(self, path):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        self.original = termios.tcgetattr(self.fd)
        settings = termios.tcgetattr(self.fd)
        settings[0] = 0
        settings[1] = 0
        settings[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        settings[3] = 0
        settings[4] = termios.B115200
        settings[5] = termios.B115200
        settings[6][termios.VMIN] = 0
        settings[6][termios.VTIME] = 1
        termios.tcsetattr(self.fd, termios.TCSANOW, settings)
        fcntl.ioctl(self.fd, termios.TIOCMBIS, array.array("i", [termios.TIOCM_DTR]))

    def fileno(self):
        return self.fd

    @property
    def in_waiting(self):
        count = array.array("i", [0])
        fcntl.ioctl(self.fd, termios.FIONREAD, count, True)
        return count[0]

    def read(self, count):
        if not select.select([self], [], [], 0.1)[0]:
            return b""
        try:
            return os.read(self.fd, count)
        except BlockingIOError:
            return b""

    def write(self, data):
        remaining = memoryview(data)
        deadline = time.monotonic() + 1.0
        while remaining:
            if (
                time.monotonic() >= deadline
                or not select.select([], [self], [], 0.1)[1]
            ):
                raise TimeoutError("USB CDC write stalled")
            try:
                remaining = remaining[os.write(self.fd, remaining) :]
            except BlockingIOError:
                continue

    def __enter__(self):
        return self

    def __exit__(self, *_):
        try:
            try:
                termios.tcsetattr(self.fd, termios.TCSANOW, self.original)
            except termios.error:
                pass
        finally:
            os.close(self.fd)


def crc16(data):
    value = 0xFFFF
    for byte in data:
        value ^= byte << 8
        for _ in range(8):
            value = ((value << 1) ^ (0x1021 if value & 0x8000 else 0)) & 0xFFFF
    return value


def encode(kind, port, sequence, payload):
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("frame exceeds device buffer")
    body = (
        MAGIC
        + bytes((VERSION, kind, port))
        + sequence.to_bytes(2, "little")
        + len(payload).to_bytes(2, "little")
        + (0).to_bytes(4, "little")
        + payload
    )
    return body + crc16(body).to_bytes(2, "little")


class Parser:
    def __init__(self):
        self.pending = bytearray()

    def feed(self, data):
        self.pending.extend(data)
        while len(self.pending) >= 2:
            if self.pending[:2] != MAGIC:
                del self.pending[0]
                continue
            if len(self.pending) < 13:
                break
            length = int.from_bytes(self.pending[7:9], "little")
            if self.pending[2] != VERSION or length > MAX_PAYLOAD:
                del self.pending[0]
                raise ValueError("invalid frame header")
            size = 13 + length + 2
            if len(self.pending) < size:
                break
            packet = bytes(self.pending[:size])
            del self.pending[:size]
            if crc16(packet[:-2]) != int.from_bytes(packet[-2:], "little"):
                raise ValueError(f"frame CRC mismatch: {packet.hex()}")
            yield dict(
                kind=packet[3],
                port=packet[4],
                sequence=int.from_bytes(packet[5:7], "little"),
                tick_ms=int.from_bytes(packet[9:13], "little"),
                payload=packet[13:-2],
            )


def open_trace(path):
    descriptor = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    return os.fdopen(descriptor, "w", buffering=1)


def replay_board_class(trace):
    inferred = 2
    with open(trace, encoding="utf-8") as stream:
        for line in stream:
            entry = json.loads(line)
            if (
                entry.get("side") == "app"
                and entry.get("kind") == 6
                and entry.get("payload") in ("0702", "0703")
            ):
                return int(entry["payload"][-2:], 16)
            if entry.get("port") == 2 and entry.get("side") == "app":
                inferred = 3
    return inferred


def record(file, side, frame):
    if file:
        file.write(
            json.dumps(
                dict(
                    t_ns=time.monotonic_ns(),
                    side=side,
                    kind=frame["kind"],
                    port=frame["port"],
                    sequence=frame["sequence"],
                    tick_ms=frame.get("tick_ms", 0),
                    payload=frame["payload"].hex(),
                )
            )
            + "\n"
        )


def classify_result(payload, command):
    if payload[:1] != b"\x03" or len(payload) < 5:
        raise ValueError("not a result event")
    success, relocked, warning = payload[1], payload[3], payload[4]
    error = payload[5:].decode("utf-8", "replace")
    if warning or (command == "relock" and not relocked):
        return 2, f"Read result: success={success}, public state unconfirmed. {error}"
    if not success:
        return 1, f"Read failed: {error}"
    return 0, (
        "Read succeeded; public state confirmed"
        if command in ("sio", "relock")
        else "Read succeeded"
    )


def status_memory(payload):
    if payload[:1] != b"\x02" or len(payload) < 20:
        return None
    return (
        int.from_bytes(payload[12:16], "little"),
        int.from_bytes(payload[16:20], "little"),
    )


def status_poll_interval(
    command, probe, command_sent, memory_interval, last_scene, resume_after_result=False
):
    # Scene 7 is ReadUhf. Keep status traffic out of the credential exchange.
    if command_sent or (last_scene == 7 and not resume_after_result):
        return 0.0
    return 0.5 if command or probe else memory_interval


def run_live(app, hardware, trace, command, ready_timeout, probe, memory_interval=0.0):
    parsers = {app: Parser(), hardware: Parser()}
    sequence = [0, 0]
    with open_trace(trace) as output:
        output.write(json.dumps(dict(format="seader-usb-test", version=1)) + "\n")
        app.write(encode(CONTROL, 3, 0, b"\x10"))
        hardware.write(encode(CONTROL, 3, 0, b"\x12"))
        started = time.monotonic()
        last_status = 0.0
        command_sent = False
        saw_frame = False
        last_handshake = time.monotonic()
        last_scene = None
        resume_after_result = False
        while True:
            if (
                not saw_frame
                and time.monotonic() - started < 10.0
                and time.monotonic() - last_handshake >= 0.5
            ):
                app.write(encode(CONTROL, 3, 0, b"\x10"))
                hardware.write(encode(CONTROL, 3, 0, b"\x12"))
                last_handshake = time.monotonic()
            if (
                (command or probe)
                and not command_sent
                and time.monotonic() - started > ready_timeout
            ):
                app.write(encode(CONTROL, 3, sequence[0], b"\x06"))
                raise TimeoutError(
                    "Seader did not finish SAM setup before the read command"
                )
            status_interval = status_poll_interval(
                command,
                probe,
                command_sent,
                memory_interval,
                last_scene,
                resume_after_result,
            )
            if status_interval and time.monotonic() - last_status >= status_interval:
                payload = b"\x05"
                app.write(encode(CONTROL, 3, sequence[0], payload))
                record(
                    output,
                    "host",
                    dict(kind=CONTROL, port=3, sequence=sequence[0], payload=payload),
                )
                sequence[0] = (sequence[0] + 1) & 0xFFFF
                last_status = time.monotonic()
            for source in select.select([app, hardware], [], [], 0.1)[0]:
                data = source.read(source.in_waiting or 1)
                for frame in parsers[source].feed(data):
                    saw_frame = True
                    side = "app" if source is app else "hardware"
                    record(output, side, frame)
                    if (
                        source is app
                        and frame["kind"] == 6
                        and frame["payload"][:1] == b"\x02"
                        and len(frame["payload"]) >= 2
                    ):
                        last_scene = frame["payload"][1]
                        if last_scene != 7:
                            resume_after_result = False
                    if (
                        source is app
                        and frame["kind"] == 6
                        and frame["payload"][:1] == b"\x03"
                    ):
                        resume_after_result = True
                        last_status = time.monotonic()
                    if memory_interval and source is app and frame["kind"] == 6:
                        memory = status_memory(frame["payload"])
                        if memory:
                            print(
                                f"Memory scene={frame['payload'][1]} "
                                f"mode={frame['payload'][4]} free={memory[0]} "
                                f"max_block={memory[1]}"
                            )
                    if (
                        probe
                        and source is app
                        and frame["kind"] == 6
                        and frame["payload"][:1] == b"\x02"
                        and len(frame["payload"]) >= 4
                        and frame["payload"][3] in (8, 9)
                    ):
                        memory = status_memory(frame["payload"])
                        print(f"Seader status: {frame['payload'][1:].hex()}")
                        if memory:
                            print(f"Memory: free={memory[0]} max_block={memory[1]}")
                        app.write(encode(CONTROL, 3, sequence[0], b"\x06"))
                        time.sleep(0.2)
                        return 0
                    if (
                        command_sent
                        and source is app
                        and frame["kind"] == 6
                        and frame["payload"][:1] == b"\x03"
                        and len(frame["payload"]) >= 5
                    ):
                        code, message = classify_result(frame["payload"], command)
                        print(message)
                        # The result event precedes the scene change. Check that the
                        # reader overlay has been released once the result is visible.
                        time.sleep(0.2)
                        app.write(encode(CONTROL, 3, sequence[0], b"\x05"))
                        sequence[0] = (sequence[0] + 1) & 0xFFFF
                        status_deadline = time.monotonic() + 15.0
                        while time.monotonic() < status_deadline:
                            status_frames = parsers[app].feed(
                                app.read(app.in_waiting or 1)
                            )
                            status = next(
                                (
                                    item["payload"]
                                    for item in status_frames
                                    if item["kind"] == 6
                                    and len(item["payload"]) >= 5
                                    and item["payload"][:1] == b"\x02"
                                ),
                                None,
                            )
                            if status is not None:
                                if status[1] == 7:
                                    time.sleep(0.1)
                                    app.write(encode(CONTROL, 3, sequence[0], b"\x05"))
                                    sequence[0] = (sequence[0] + 1) & 0xFFFF
                                    continue
                                if status[1] not in (8, 10):
                                    raise RuntimeError(
                                        "Seader did not enter a result scene"
                                    )
                                memory = status_memory(status)
                                if memory:
                                    print(
                                        f"Result scene={status[1]} mode={status[4]} "
                                        f"free={memory[0]} max_block={memory[1]}"
                                    )
                                if status[4] != 0:
                                    # The scene id changes before its previous scene finishes
                                    # restoring the radio and unloading the reader plugin.
                                    time.sleep(0.1)
                                    app.write(encode(CONTROL, 3, sequence[0], b"\x05"))
                                    sequence[0] = (sequence[0] + 1) & 0xFFFF
                                    continue
                                break
                        else:
                            raise TimeoutError(
                                "Reader plugin did not unload after result transition"
                            )
                        if code != 2:
                            app.write(encode(CONTROL, 3, sequence[0], b"\x06"))
                            time.sleep(0.2)
                        return code
                    if (
                        command
                        and not command_sent
                        and source is app
                        and frame["kind"] == 6
                        and frame["payload"][:1] == b"\x02"
                    ):
                        if len(frame["payload"]) >= 4 and frame["payload"][3] == 8:
                            payload = bytes((COMMANDS[command],))
                            app.write(encode(CONTROL, 3, sequence[0], payload))
                            record(
                                output,
                                "host",
                                dict(
                                    kind=CONTROL,
                                    port=3,
                                    sequence=sequence[0],
                                    payload=payload,
                                ),
                            )
                            sequence[0] = (sequence[0] + 1) & 0xFFFF
                            command_sent = True
                        elif len(frame["payload"]) >= 4 and frame["payload"][3] == 9:
                            raise RuntimeError("SAM UHF configuration failed")
                    if source is app and frame["kind"] == VIRTUAL_TX:
                        target, kind, index = hardware, PHYSICAL_TX, 1
                    elif source is hardware and frame["kind"] == PHYSICAL_RX:
                        target, kind, index = app, VIRTUAL_RX, 0
                    else:
                        continue
                    target.write(
                        encode(kind, frame["port"], sequence[index], frame["payload"])
                    )
                    record(
                        output,
                        "host",
                        dict(
                            kind=kind,
                            port=frame["port"],
                            sequence=sequence[index],
                            payload=frame["payload"],
                        ),
                    )
                    sequence[index] = (sequence[index] + 1) & 0xFFFF


def run_replay(app, trace, speed, verbose=False):
    with open(trace, encoding="utf-8") as stream:
        entries = [json.loads(line) for line in stream]
    if not entries or entries[0] != dict(format="seader-usb-test", version=1):
        raise ValueError("wrong trace format")
    parser = Parser()
    pending = []
    observed_events = []
    trace_anchor = None
    observed_anchor = None
    for entry in entries[1:]:
        if entry["side"] == "app" and entry["kind"] == VIRTUAL_TX:
            deadline = time.monotonic() + 30.0
            while not pending and time.monotonic() < deadline:
                for frame in parser.feed(app.read(app.in_waiting or 1)):
                    if frame["kind"] == VIRTUAL_TX:
                        if verbose:
                            print(
                                f"app TX {frame['port']}: {frame['payload'].hex()}",
                                flush=True,
                            )
                        pending.append(frame)
                    elif frame["kind"] == 6:
                        if verbose:
                            print(f"app event: {frame['payload'].hex()}", flush=True)
                        observed_events.append(frame)
            if not pending:
                app.write(encode(CONTROL, 3, 0, b"\x05"))
                status = None
                status_deadline = time.monotonic() + 0.5
                while time.monotonic() < status_deadline and status is None:
                    for frame in parser.feed(app.read(app.in_waiting or 1)):
                        if frame["kind"] == 6 and frame["payload"][:1] == b"\x02":
                            status = frame["payload"].hex()
                        elif frame["kind"] == VIRTUAL_TX:
                            pending.append(frame)
                if pending:
                    actual = pending.pop(0)
                    raise ValueError(
                        f"late app TX at recorded sequence {entry['sequence']}: "
                        f"{actual['payload'].hex()}"
                    )
                raise TimeoutError(
                    f"no app TX for recorded sequence {entry['sequence']} "
                    f"after {entry['payload'][:32]}, status={status}"
                )
            actual = pending.pop(0)
            if (
                actual["kind"] != VIRTUAL_TX
                or actual["port"] != entry["port"]
                or actual["payload"].hex() != entry["payload"]
            ):
                raise ValueError(
                    f"replay diverged at app TX sequence {entry['sequence']}"
                )
            trace_anchor = entry["t_ns"]
            observed_anchor = time.monotonic_ns()
        elif entry["side"] == "host" and entry["kind"] in (VIRTUAL_RX, CONTROL):
            if (
                entry["kind"] == CONTROL
                and int(entry["payload"], 16) in COMMANDS.values()
            ):
                deadline = time.monotonic() + 30.0
                while not any(
                    event["payload"][:1] == b"\x02"
                    and len(event["payload"]) >= 4
                    and event["payload"][3] == 8
                    for event in observed_events
                ):
                    if time.monotonic() >= deadline:
                        raise TimeoutError("Seader never reported SAM UHF readiness")
                    for frame in parser.feed(app.read(app.in_waiting or 1)):
                        if frame["kind"] == VIRTUAL_TX:
                            pending.append(frame)
                        elif frame["kind"] == 6:
                            observed_events.append(frame)
            if speed and trace_anchor is not None:
                target_ns = observed_anchor + int(
                    (entry["t_ns"] - trace_anchor) / speed
                )
                time.sleep(max(0, target_ns - time.monotonic_ns()) / 1e9)
            app.write(
                encode(
                    entry["kind"],
                    entry["port"],
                    entry["sequence"],
                    bytes.fromhex(entry["payload"]),
                )
            )
    expected_results = [
        entry
        for entry in entries[1:]
        if entry["side"] == "app"
        and entry["kind"] == 6
        and entry["payload"].startswith("03")
    ]
    if not expected_results:
        raise ValueError("trace has no terminal Seader result")
    deadline = time.monotonic() + 30.0
    while (
        len([event for event in observed_events if event["payload"][:1] == b"\x03"])
        < len(expected_results)
        and time.monotonic() < deadline
    ):
        for frame in parser.feed(app.read(app.in_waiting or 1)):
            if frame["kind"] == 6:
                observed_events.append(frame)
    actual_results = [
        event["payload"].hex()
        for event in observed_events
        if event["payload"][:1] == b"\x03"
    ]
    if actual_results != [entry["payload"] for entry in expected_results]:
        raise ValueError(f"app result differs: {actual_results}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("live", "replay"))
    parser.add_argument("--app-port", required=True)
    parser.add_argument("--hardware-port", required=True)
    parser.add_argument("--trace", required=True)
    parser.add_argument("--speed", type=float, default=1.0)
    parser.add_argument("--command", choices=tuple(COMMANDS))
    parser.add_argument(
        "--probe", action="store_true", help="report app status without reading a tag"
    )
    parser.add_argument("--ready-timeout", type=float, default=30.0)
    parser.add_argument(
        "--memory-interval",
        type=float,
        default=0.0,
        help="request memory status every N seconds, including manual mode",
    )
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    if args.probe and args.mode != "live":
        parser.error("--probe is only supported in live mode")
    if args.memory_interval and args.memory_interval < 1.0:
        parser.error("--memory-interval must be at least 1 second")
    with SerialPort(args.app_port) as app, SerialPort(args.hardware_port) as hardware:
        if args.mode == "live":
            return run_live(
                app,
                hardware,
                args.trace,
                args.command,
                args.ready_timeout,
                args.probe,
                args.memory_interval,
            )
        else:
            mode = bytes((0x11, replay_board_class(args.trace)))
            app.write(encode(CONTROL, 3, 0, mode))
            hardware.write(encode(CONTROL, 3, 0, b"\x12"))
            try:
                run_replay(app, args.trace, args.speed, args.verbose)
            finally:
                try:
                    app.write(encode(CONTROL, 3, 0, b"\x06"))
                    time.sleep(0.2)
                except (OSError, TimeoutError):
                    pass
            print("Replay matched")
            return 0


if __name__ == "__main__":
    sys.exit(main())
