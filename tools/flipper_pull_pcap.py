#!/usr/bin/env python3
"""Robustly download the newest on-device PCAP over the Flipper CLI.

Keeps a persistent receive buffer and uses deadlines, so it cannot hang and
cannot drop bytes that arrive in the same USB packet as a marker.
"""

import os
import re
import sys
import time

import serial

PORT = "COM3"
PCAP_DIR = "/ext/apps_data/gotchiflip/pcap"
LOCAL_DIR = os.path.join(os.environ.get("TEMP", "."), "opencode")


def log(msg):
    print(msg, flush=True)


class Cli:
    def __init__(self, port):
        self.ser = serial.Serial(port, 115200, timeout=0.3)
        self.buf = bytearray()

    def close(self):
        self.ser.close()

    def read_until(self, marker, timeout):
        if isinstance(marker, str):
            marker = marker.encode()
        end = time.time() + timeout
        while time.time() < end:
            i = self.buf.find(marker)
            if i >= 0:
                out = bytes(self.buf[: i + len(marker)])
                del self.buf[: i + len(marker)]
                return out
            n = self.ser.in_waiting
            if n:
                self.buf.extend(self.ser.read(n))
            else:
                time.sleep(0.02)
        out = bytes(self.buf)
        self.buf.clear()
        return out

    def read_exact(self, n, timeout):
        end = time.time() + timeout
        while len(self.buf) < n and time.time() < end:
            chunk = self.ser.read(n - len(self.buf))
            if chunk:
                self.buf.extend(chunk)
        out = bytes(self.buf[:n])
        del self.buf[:n]
        return out

    def command(self, text, timeout=5.0):
        # Drop any stale prompt/echo so we don't match it before the command
        # output arrives.
        self.buf.clear()
        self.ser.reset_input_buffer()
        self.ser.write(text.encode("ascii") + b"\r")
        self.ser.flush()
        return self.read_until(b">: ", timeout)


def main():
    os.makedirs(LOCAL_DIR, exist_ok=True)
    cli = Cli(PORT)
    # Sync past the CLI banner: device_info is printed only after the banner,
    # so waiting for its "hardware_model" field guarantees a clean session.
    time.sleep(0.8)
    cli.ser.reset_input_buffer()
    for _ in range(4):
        cli.ser.write(b"device_info\r")
        cli.ser.flush()
        resp = cli.read_until(b"hardware_model", 2.5)
        if b"hardware_model" in resp:
            cli.read_until(b">: ", 2.5)
            break
        cli.buf.clear()
        time.sleep(0.3)
    cli.buf.clear()
    cli.ser.reset_input_buffer()

    listing = cli.command(f'storage list "{PCAP_DIR}"').decode("ascii", "replace")
    files = []
    for line in listing.splitlines():
        m = re.match(r"\s*\[F\]\s+(.+?)\s+(\d+)b\s*$", line)
        if m and m.group(1).lower().endswith(".pcap"):
            files.append((m.group(1), int(m.group(2))))
    if not files:
        log("No PCAP files on SD")
        log(listing[-300:])
        return 2

    for name, size in sorted(files):
        log(f"  {name}  {size} bytes")
    def ts_key(item):
        m = re.search(r"(\d{8})_(\d{6})", item[0])
        return (m.group(1) + m.group(2)) if m else item[0]

    wanted = sys.argv[1] if len(sys.argv) > 1 else None
    if wanted:
        matches = [f for f in files if wanted in f[0]]
        name, size = matches[0] if matches else max(files, key=ts_key)
    else:
        name, size = max(files, key=ts_key)
    path = f"{PCAP_DIR}/{name}"
    log(f"Newest: {path} ({size} bytes)")

    cli.buf.clear()
    cli.ser.reset_input_buffer()
    cli.ser.write(f'storage read_chunks "{path}" 4096\r'.encode("ascii"))
    cli.ser.flush()
    head = cli.read_until(b"Ready?", 6.0)
    log(f"  resp: {head.decode('ascii', 'replace').strip()!r}")
    m = re.search(r"Size:\s*(\d+)", head.decode("ascii", "replace"))
    if not m:
        log("Unexpected read_chunks response")
        return 3
    total = int(m.group(1))

    def trim_eol():
        while cli.buf[:1] in (b"\r", b"\n"):
            del cli.buf[:1]

    data = bytearray()
    ready_seen = b"Ready?" in head
    while len(data) < total:
        if not ready_seen:
            got = cli.read_until(b"Ready?", 5.0)
            if b"Ready?" not in got:
                log(f"No Ready? at {len(data)}/{total}")
                return 4
        trim_eol()
        cli.ser.write(b"y")
        cli.ser.flush()
        need = min(4096, total - len(data))
        chunk = cli.read_exact(need, 5.0)
        if len(chunk) != need:
            log(f"Short chunk {len(chunk)}/{need} at {len(data)}")
            return 5
        data.extend(chunk)
        log(f"  {len(data)}/{total}")
        ready_seen = False

    cli.read_until(b">: ", 5.0)
    cli.close()

    local = os.path.join(LOCAL_DIR, name)
    with open(local, "wb") as f:
        f.write(data)
    log(f"Saved: {local} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
