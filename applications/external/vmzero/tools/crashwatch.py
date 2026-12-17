#!/usr/bin/env python3
"""Keep one raw serial session open, launch the app, and log everything through
the fault and reboot. The MCP transport and logwatch both take the port
exclusively, so this does the whole sequence itself.

    uv run python tools/crashwatch.py [seconds]
"""
import re
import serial
import sys
import time

PORT = "/dev/ttyACM0"
BAUD = 230400  # device console baud, not 115200
APP = "/ext/apps/Games/vmzero.fap"
DURATION = int(sys.argv[1]) if len(sys.argv) > 1 else 90

FAULT = re.compile(rb"furi_check|furi_assert|fault|HardFault|Halt|panic|abort", re.I)


def drain(ser, seconds, sink):
    end = time.time() + seconds
    while time.time() < end:
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            sink.write(chunk)
            sink.flush()
        else:
            time.sleep(0.02)


def main() -> int:
    out = open("scratch/crashwatch.log", "wb")
    try:
        ser = serial.Serial(PORT, BAUD, timeout=1, write_timeout=3)
    except Exception as exc:
        print(f"cannot open {PORT}: {exc}")
        return 1

    ser.reset_input_buffer()
    ser.write(b"\r\n")
    drain(ser, 0.6, out)
    ser.write(b"log trace\r\n")
    drain(ser, 1.5, out)
    ser.write(b"loader close\r\n")
    drain(ser, 1.0, out)
    print("launching", APP)
    ser.write(f"loader open {APP}\r\n".encode())
    drain(ser, DURATION, out)

    ser.close()
    out.close()

    raw = open("scratch/crashwatch.log", "rb").read().replace(b"\x00", b"")
    text = raw.decode("utf-8", "replace")
    hits = [l for l in text.splitlines() if FAULT.search(l.encode())]
    print(f"\ncaptured {len(raw)} bytes; {len(hits)} fault-ish lines")
    for line in hits[:40]:
        print("  ", line.strip())
    return 0


if __name__ == "__main__":
    sys.exit(main())
