#!/usr/bin/env python3
"""Measure SD write+sync latency on the Flipper, beyond the card's write cache."""

import argparse
import json
import struct
import sys
import time

from hardware_exerciser_capture import build_escape_frame, lrc

OPCODE_SD_BENCHMARK = 0x60
RESULT_LEN = 49


def read_exact(port, length, deadline):
    data = bytearray()
    next_notice = time.monotonic() + 30
    while len(data) < length:
        now = time.monotonic()
        if now >= deadline:
            raise TimeoutError("SD benchmark response timed out")
        chunk = port.read(length - len(data))
        data.extend(chunk)
        if not chunk and now >= next_notice:
            print("SD benchmark still running on device", file=sys.stderr, flush=True)
            next_notice = now + 30
    return bytes(data)


def parse_response(frame):
    if len(frame) < 18 or frame[0:3] != b"\x03\x06\x83" or lrc(frame) != 0:
        raise ValueError("Invalid Hardware Exerciser response frame")
    payload_len = struct.unpack_from("<I", frame, 3)[0]
    if len(frame) != 12 + payload_len + 1:
        raise ValueError("Truncated Hardware Exerciser response")
    payload = frame[12:-1]
    if payload[:4] != b"HX\x01\x60":
        raise ValueError("Unexpected Hardware Exerciser opcode")
    body = payload[5:]
    if len(body) != RESULT_LEN:
        raise ValueError(f"Unexpected benchmark result length {len(body)}")
    flags = body[0]
    free_before = struct.unpack_from("<Q", body, 1)[0]

    def phase(offset, complete):
        bytes_written, elapsed_ms, p50_ms, p99_ms, max_ms = struct.unpack_from(
            "<5I", body, offset
        )
        return {
            "complete": bool(flags & complete),
            "bytes": bytes_written,
            "elapsed_ms": elapsed_ms,
            "p50_ms_upper_bound": p50_ms,
            "p99_ms_upper_bound": p99_ms,
            "max_ms": max_ms,
            "mib_per_s": (
                round(bytes_written * 1000 / elapsed_ms / (1024 * 1024), 3)
                if elapsed_ms
                else 0
            ),
        }

    return {
        "hx_status": payload[4],
        "free_before_bytes": free_before,
        "small_4k_append_sync": phase(9, 1),
        "merge_128k_read_write_sync": phase(29, 2),
    }


def main():
    import serial

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Hardware Exerciser CDC0 port")
    parser.add_argument("--output", help="Write JSON result to this path")
    parser.add_argument("--timeout-s", type=int, default=1260)
    args = parser.parse_args()
    if args.timeout_s < 30:
        parser.error("--timeout-s must be at least 30")

    with serial.Serial(args.port, 115200, timeout=1) as port:
        port.write(build_escape_frame(1, OPCODE_SD_BENCHMARK))
        deadline = time.monotonic() + args.timeout_s
        header = read_exact(port, 12, deadline)
        payload_len = struct.unpack_from("<I", header, 3)[0]
        if payload_len > 512:
            raise ValueError("Benchmark response exceeds protocol limit")
        frame = header + read_exact(port, payload_len + 1, deadline)
    result = parse_response(frame)
    output = json.dumps(result, indent=2, sort_keys=True)
    print(output)
    if args.output:
        with open(args.output, "x", encoding="utf-8") as file:
            file.write(output + "\n")
    return 0 if result["hx_status"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
