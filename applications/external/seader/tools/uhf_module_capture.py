#!/usr/bin/env python3
"""Capture M100 replies through Hardware Exerciser CDC1.

Capture files stay in the ignored build directory. Radio setup is optional; tag
commands only select, inventory, and read public memory.
"""

import argparse
from datetime import datetime, timezone
import json
import os
import time

import serial


def frame(command: int, data: bytes = b"") -> bytes:
    body = bytes((0, command, len(data) >> 8, len(data) & 255)) + data
    return b"\xbb" + body + bytes((sum(body) & 255, 0x7E))


def exchange(
    port: serial.Serial, command: int, data: bytes = b"", timeout: float = 0.8
) -> list[str]:
    port.reset_input_buffer()
    port.write(frame(command, data))
    replies = []
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        first = port.read(1)
        if first != b"\xbb":
            continue
        header = port.read(4)
        if len(header) != 4:
            break
        length = (header[2] << 8) | header[3]
        tail = port.read(length + 2)
        if len(tail) == length + 2:
            replies.append((first + header + tail).hex())
    return replies


def payload(reply: str, command: int, frame_type: int = 1) -> bytes:
    raw = bytes.fromhex(reply)
    if (
        len(raw) < 7
        or raw[0] != 0xBB
        or raw[1] != frame_type
        or raw[2] != command
        or raw[-1] != 0x7E
        or len(raw) != 7 + (raw[3] << 8 | raw[4])
        or raw[-2] != (sum(raw[1:-2]) & 255)
    ):
        raise RuntimeError(f"invalid reply to {command:02x}")
    return raw[5:-2]


def require_reply(port: serial.Serial, command: int, data: bytes = b"") -> bytes:
    replies = exchange(port, command, data)
    if len(replies) != 1:
        raise RuntimeError(f"expected one reply to {command:02x}, got {len(replies)}")
    return payload(replies[0], command)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("port")
    parser.add_argument("--output")
    parser.add_argument("--configure-us", action="store_true")
    parser.add_argument("--poll", action="store_true")
    parser.add_argument("--classify-poll", action="store_true")
    parser.add_argument("--read-public", action="store_true")
    args = parser.parse_args()
    with serial.Serial(args.port, 115200, timeout=0.05) as port:
        if args.configure_us:
            hardware = require_reply(port, 0x03, b"\x00")
            software = require_reply(port, 0x03, b"\x01")
            if not hardware.startswith(b"\x00M100 ") or software != b"\x01V2.3.5":
                raise RuntimeError("module version does not match the supplied SDK")
            try:
                if require_reply(port, 0xB0, b"\x00") != b"\x00":
                    raise RuntimeError("RF off failed")
                for command, data in (
                    (0x07, b"\x02"),
                    (0xAD, b"\xff"),
                    (0xB6, b"\x07\xd0"),
                ):
                    if require_reply(port, command, data) != b"\x00":
                        raise RuntimeError(
                            f"configuration command {command:02x} failed"
                        )
                if require_reply(port, 0x08) != b"\x02":
                    raise RuntimeError("US region readback failed")
                if require_reply(port, 0xB7) != b"\x07\xd0":
                    raise RuntimeError("20 dBm readback failed")
            finally:
                require_reply(port, 0xB0, b"\x00")
        captured = {
            "hardware_version": exchange(port, 0x03, b"\x00"),
            "software_version": exchange(port, 0x03, b"\x01"),
            "region": exchange(port, 0x08),
            "power": exchange(port, 0xB7),
        }
        if args.poll or args.read_public or args.classify_poll:
            if (
                len(captured["region"]) != 1
                or payload(captured["region"][0], 0x08) != b"\x02"
            ):
                raise RuntimeError("refusing to poll outside the configured US region")
            try:
                if require_reply(port, 0xB0, b"\xff") != b"\x00":
                    raise RuntimeError("RF on failed")
                captured["poll"] = exchange(port, 0x22, timeout=1.2)
                if args.classify_poll:
                    notifications = [
                        payload(reply, 0x22, 2)
                        for reply in captured["poll"]
                        if bytes.fromhex(reply)[1:3] == b"\x02\x22"
                    ]
                    captured["classified"] = []
                    seen = set()
                    for notification in notifications:
                        epc = notification[3:-2]
                        if epc in seen:
                            continue
                        seen.add(epc)
                        select = bytes((1, 0, 0, 0, 0x20, len(epc) * 8, 0)) + epc
                        selected = exchange(port, 0x0C, select)
                        if len(selected) != 1 or payload(selected[0], 0x0C) != b"\x00":
                            raise RuntimeError("select public EPC failed")
                        read_tid = bytes((0, 0, 0, 0, 2, 0, 0, 0, 2))
                        captured["classified"].append(
                            {
                                "select": selected,
                                "public_tid": exchange(port, 0x39, read_tid),
                            }
                        )
                if args.read_public:
                    notifications = [
                        payload(reply, 0x22, 2)
                        for reply in captured["poll"]
                        if bytes.fromhex(reply)[1:3] == b"\x02\x22"
                    ]
                    if len(notifications) != 1 or len(notifications[0]) != 17:
                        raise RuntimeError("expected one 12-byte public EPC")
                    epc = notifications[0][3:-2]
                    select = bytes((1, 0, 0, 0, 0x20, len(epc) * 8, 0)) + epc
                    captured["select_public_epc"] = exchange(port, 0x0C, select)
                    if (
                        len(captured["select_public_epc"]) != 1
                        or payload(captured["select_public_epc"][0], 0x0C) != b"\x00"
                    ):
                        raise RuntimeError("select public EPC failed")
                    read_tid = bytes((0, 0, 0, 0, 2, 0, 0, 0, 2))
                    captured["public_tid"] = exchange(port, 0x39, read_tid)
            finally:
                require_reply(port, 0xB0, b"\x00")
    output_path = args.output or (
        "build/uhf_vectors/capture-"
        + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
        + ".json"
    )
    output_dir = os.path.dirname(output_path)
    if output_dir:
        os.makedirs(output_dir, exist_ok=True)
    fd = os.open(output_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w") as output:
        json.dump(captured, output, indent=2)
        output.write("\n")
    print(output_path)


if __name__ == "__main__":
    main()
