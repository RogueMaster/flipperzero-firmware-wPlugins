#!/usr/bin/env python3
"""Stream the Flipper's log over USB, surviving the reboot a crash causes.

Two things a plain terminal attachment gets wrong:

  * Attaching to /dev/ttyACM0 shows the CLI, not the log. Logs reach USB only
    while the CLI's `log` command is running, because that command is what
    registers a log handler (applications/services/cli/cli_main_commands.c).
    So we send `log <level>` first, every time we attach.
  * A crash reboots the device, so the port disappears and comes back under a
    new name. We reattach and re-send the command.

Timestamps are monotonic seconds since start, so the last lines before a
reboot are visible even when the reboot truncates the crash report.
"""
import sys
import time
import glob
import argparse

import serial
from serial.tools import list_ports

FLIPPER_VID = 0x0483
FLIPPER_PID = 0x5740


def find_port():
    for p in list_ports.comports():
        if p.vid == FLIPPER_VID and p.pid == FLIPPER_PID:
            return p.device
    for dev in sorted(glob.glob("/dev/ttyACM*")):
        return dev
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "level",
        nargs="?",
        default="info",
        help="log level: none|error|warn|info|debug|trace (default: info)",
    )
    ap.add_argument("--out", default="scratch/crash.txt")
    ap.add_argument("--baud", type=int, default=230400)
    args = ap.parse_args()

    out = open(args.out, "a", buffering=1)
    t0 = time.monotonic()

    def emit(text):
        for line in text.splitlines():
            msg = f"[{time.monotonic() - t0:8.2f}] {line}"
            print(msg, flush=True)
            out.write(msg + "\n")

    emit(f"--- watching for log level {args.level!r}; Ctrl+C quits ---")

    while True:
        port = find_port()
        if port is None:
            time.sleep(0.3)
            continue
        try:
            with serial.Serial(port, args.baud, timeout=0.2) as ser:
                emit(f"--- attached to {port} ---")
                # Let the CLI settle, then ask it to stream the log. The
                # command blocks that pipe until we close the port.
                time.sleep(0.2)
                ser.write(f"log {args.level}\r".encode())
                ser.flush()
                buf = b""
                while True:
                    chunk = ser.read(4096)
                    if not chunk:
                        continue
                    buf += chunk
                    # Hold back a trailing partial line so CRLF is not split.
                    if b"\n" in buf:
                        head, _, buf = buf.rpartition(b"\n")
                        emit(head.decode("utf-8", "replace").replace("\r", ""))
        except KeyboardInterrupt:
            emit("--- stopped by user ---")
            return
        except (serial.SerialException, OSError) as exc:
            # Expected on crash: the device resets and the port re-enumerates.
            emit(f"--- port gone ({exc.__class__.__name__}: {exc}); reattaching ---")
            time.sleep(0.5)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
