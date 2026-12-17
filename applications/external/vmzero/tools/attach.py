#!/usr/bin/env python3
"""Attach to the *already running* app and log until the fault, without touching
the loader (so the game the user started keeps running).

    uv run python tools/attach.py [seconds]
"""
import re
import serial
import sys
import time

PORT, BAUD = "/dev/ttyACM0", 230400
DURATION = int(sys.argv[1]) if len(sys.argv) > 1 else 60
FAULT = re.compile(rb"furi_check|furi_assert|fault|HardFault|panic|abort|assert", re.I)

out = open("scratch/attach.log", "wb")
try:
    ser = serial.Serial(PORT, BAUD, timeout=1, write_timeout=3)
except Exception as exc:
    print(f"cannot open {PORT}: {exc}")
    raise SystemExit(1)

ser.reset_input_buffer()
ser.write(b"log trace\r\n")
end = time.time() + DURATION
while time.time() < end:
    chunk = ser.read(ser.in_waiting or 1)
    if chunk:
        out.write(chunk)
        out.flush()
    else:
        time.sleep(0.02)
ser.close()
out.close()

raw = open("scratch/attach.log", "rb").read().replace(b"\x00", b"")
text = raw.decode("utf-8", "replace")
print(f"captured {len(raw)} bytes")
for line in text.splitlines():
    if FAULT.search(line.encode()):
        print("  !!", line.strip())
