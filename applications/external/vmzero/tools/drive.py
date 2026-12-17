#!/usr/bin/env python3
"""One serial session: relaunch the app, navigate into a game, then keep reading
the log through whatever happens. Keeps the port so nothing else steals it.

    uv run python tools/drive.py [seconds-to-watch]
"""
import re
import serial
import sys
import time

PORT, BAUD = "/dev/ttyACM0", 230400
APP = "/ext/apps/Games/vmzero.fap"
WATCH = int(sys.argv[1]) if len(sys.argv) > 1 else 120
FAULT = re.compile(rb"furi_check|furi_assert|assert|fault|HardFault|panic|abort", re.I)

ser = serial.Serial(PORT, BAUD, timeout=1, write_timeout=3)
log = open("scratch/drive.log", "wb")


def pump(seconds: float) -> None:
    end = time.time() + seconds
    while time.time() < end:
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            log.write(chunk)
            log.flush()
        else:
            time.sleep(0.02)


def cmd(line: str, settle: float = 0.6) -> None:
    ser.write(f"{line}\r\n".encode())
    pump(settle)


ser.reset_input_buffer()
ser.write(b"\r\n")
pump(0.6)
cmd("log trace", 1.2)
cmd("loader close", 1.0)
cmd(f"loader open {APP}", 4.0)  # splash is ~0.8 s
# menu: "Select a game..." is the first option, already selected
cmd("input send ok short", 1.5)  # -> file browser
cmd("input send down short", 0.3)
cmd("input send down short", 0.3)
cmd("input send down short", 0.3)
cmd("input send ok short", 2.5)  # -> load and play
print("navigated; watching", WATCH, "s")
pump(WATCH)
ser.close()
log.close()

raw = open("scratch/drive.log", "rb").read().replace(b"\x00", b"")
text = raw.decode("utf-8", "replace")
print(f"captured {len(raw)} bytes")
hits = [l for l in text.splitlines() if FAULT.search(l.encode())]
print(f"{len(hits)} fault-ish lines")
for line in hits[:30]:
    print("  !!", line.strip())
for line in text.splitlines():
    if "[VMZero]" in line:
        print("  vmzero:", line.strip())
