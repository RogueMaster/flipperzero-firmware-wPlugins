#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Screenshots of the app on a real Flipper, the way qFlipper takes them, from a list.

qFlipper's screenshot is a frame of the Flipper's own screen stream (its RPC protocol over
USB), saved four times the size in orange and black. This does the same, and presses the
buttons in between, so the catalog's screenshots can be taken again after every change:

    tools/screenshots.py --port /dev/cu.usbmodemflip_XXXX [--list tools/screenshots.txt]
                         [--out screenshots/catalog] [--no-launch] [--only NAME,...]

The list (tools/screenshots.txt) is a tour from the app's home screen: each line is
`name: keys`, the keys pressed and then the screen saved as name.png; `_` as the name
presses the keys and saves nothing. Keys: up, down, left, right, ok, back (a short press),
ok:long (held, and so on), sleep:S (seconds). Each shot waits --settle seconds after its
keys, for plugins to load and the map to draw.

The app is started first (the Flipper must be on its desktop, no app open), unless
--no-launch: then the tour starts from whatever is on the screen. qFlipper must not be
connected at the same time. Needs pyserial only.
"""
import argparse
import pathlib
import struct
import sys
import threading
import time
import zlib

import serial

APP_PATH = "/ext/apps/GPIO/meshtastic.fap"
SCALE = 4  # qFlipper's: 512x256
ORANGE, BLACK = (255, 130, 0), (0, 0, 0)  # qFlipper's colors

# flipperzero-protobuf: flipper.proto (Main) and gui.proto
MAIN_COMMAND_ID, MAIN_STATUS, MAIN_HAS_NEXT = 1, 2, 3
MAIN_STOP_SESSION = 19
MAIN_APP_START = 16
MAIN_GUI_START_STREAM, MAIN_GUI_STOP_STREAM = 20, 21
MAIN_GUI_FRAME, MAIN_GUI_INPUT = 22, 23
KEYS = {"up": 0, "down": 1, "right": 2, "left": 3, "ok": 4, "back": 5}
PRESS, RELEASE, SHORT, LONG = 0, 1, 2, 3
STATUS_APP_SYSTEM_LOCKED = 17


# ---- protobuf, by hand: the few messages this needs


def varint(n: int) -> bytes:
    out = bytearray()
    while True:
        b = n & 0x7F
        n >>= 7
        out.append(b | (0x80 if n else 0))
        if not n:
            return bytes(out)


def field_varint(number: int, value: int) -> bytes:
    return varint(number << 3) + varint(value)


def field_bytes(number: int, value: bytes) -> bytes:
    return varint(number << 3 | 2) + varint(len(value)) + value


def read_varint(buf: bytes, i: int):
    n = shift = 0
    while True:
        b = buf[i]
        i += 1
        n |= (b & 0x7F) << shift
        shift += 7
        if not b & 0x80:
            return n, i


def fields(buf: bytes):
    """(number, value) for each field: an int for a varint, bytes for the rest."""
    i = 0
    while i < len(buf):
        key, i = read_varint(buf, i)
        number, wire = key >> 3, key & 7
        if wire == 0:
            value, i = read_varint(buf, i)
        elif wire == 2:
            length, i = read_varint(buf, i)
            value, i = buf[i : i + length], i + length
        elif wire == 5:
            value, i = buf[i : i + 4], i + 4
        elif wire == 1:
            value, i = buf[i : i + 8], i + 8
        else:
            raise ValueError(f"wire type {wire}")
        yield number, value


# ---- the RPC session


class Flipper:
    def __init__(self, port: str):
        self.s = serial.Serial(port, 230400, timeout=0.2)
        self.next_id = 1
        self.lock = threading.Condition()
        self.frame = None  # the newest screen, 1024 bytes
        self.frame_at = 0.0
        self.statuses = {}  # command_id -> status
        self.running = True
        self._start_rpc()
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _start_rpc(self):
        self.s.reset_input_buffer()
        self.s.write(b"\r")
        self._read_until(b">: ", 3)
        self.s.write(b"start_rpc_session\r")
        self._read_until(b"\n", 3)  # the command's echo; protobuf from here on

    def _read_until(self, marker: bytes, seconds: float):
        got, end = b"", time.time() + seconds
        while marker not in got and time.time() < end:
            got += self.s.read(256)
        if marker not in got:
            raise RuntimeError(
                f"no {marker!r} from the Flipper's CLI (is qFlipper connected?)"
            )

    def _read(self):
        buf = b""
        while self.running:
            buf += self.s.read(4096)
            while buf:
                try:
                    length, i = read_varint(buf, 0)
                except IndexError:
                    break
                if len(buf) < i + length:
                    break
                self._handle(buf[i : i + length])
                buf = buf[i + length :]

    def _handle(self, msg: bytes):
        command_id = status = 0
        frame = None
        for number, value in fields(msg):
            if number == MAIN_COMMAND_ID:
                command_id = value
            elif number == MAIN_STATUS:
                status = value
            elif number == MAIN_GUI_FRAME:
                frame = dict(fields(value)).get(1)
        with self.lock:
            if frame is not None:
                self.frame, self.frame_at = frame, time.time()
            elif command_id:
                self.statuses[command_id] = status
            self.lock.notify_all()

    def call(self, content_field: int, content: bytes = b"", wait: bool = True) -> int:
        command_id = self.next_id
        self.next_id += 1
        msg = field_varint(MAIN_COMMAND_ID, command_id) + field_bytes(
            content_field, content
        )
        self.s.write(varint(len(msg)) + msg)
        if not wait:
            return 0
        with self.lock:
            self.lock.wait_for(lambda: command_id in self.statuses, timeout=5)
            return self.statuses.pop(command_id, -1)

    def launch(self, path: str) -> int:
        return self.call(MAIN_APP_START, field_bytes(1, path.encode()))

    def key(self, name: str, held: bool = False):
        k = KEYS[name]
        for kind in (PRESS, LONG if held else SHORT, RELEASE):
            self.call(MAIN_GUI_INPUT, field_varint(1, k) + field_varint(2, kind))
            time.sleep(0.6 if held and kind == PRESS else 0.05)
        time.sleep(0.25)

    def start_stream(self):
        self.call(MAIN_GUI_START_STREAM)

    def screen_after(self, t: float, seconds: float = 3.0) -> bytes:
        """The newest frame, once one is newer than t (a still screen sends no new one)."""
        end = time.time() + seconds
        with self.lock:
            self.lock.wait_for(
                lambda: self.frame_at > t, timeout=max(0.0, end - time.time())
            )
            return self.frame

    def close(self):
        try:
            self.call(MAIN_GUI_STOP_STREAM)
            self.call(MAIN_STOP_SESSION, wait=False)
            time.sleep(0.3)
        finally:
            self.running = False
            self.reader.join(timeout=1)
            self.s.close()


# ---- the picture


def png(path: pathlib.Path, frame: bytes):
    """The 128x64 screen (8 rows a byte, low bit at the top) as qFlipper saves it."""
    w, h = 128 * SCALE, 64 * SCALE
    rows = []
    for y in range(64):
        line = bytearray()
        for x in range(128):
            lit = frame[(y // 8) * 128 + x] >> (y % 8) & 1
            line += bytes(BLACK if lit else ORANGE) * SCALE
        rows.extend([b"\0" + bytes(line)] * SCALE)

    def chunk(kind: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + kind
            + data
            + struct.pack(">I", zlib.crc32(kind + data))
        )

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
        + chunk(b"IEND", b"")
    )


# ---- the tour


def parse(path: pathlib.Path):
    shots = []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        name, sep, keys = line.partition(":")
        if not sep:
            raise SystemExit(f"{path}:{n}: expected 'name: keys'")
        steps = keys.split()
        for step in steps:
            k, _, arg = step.partition(":")
            if k != "sleep" and (k not in KEYS or arg not in ("", "long")):
                raise SystemExit(f"{path}:{n}: unknown key {step!r}")
        shots.append((name.strip(), steps))
    return shots


def main() -> int:
    here = pathlib.Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--port", required=True, help="the Flipper's USB port")
    ap.add_argument("--list", type=pathlib.Path, default=here / "screenshots.txt")
    ap.add_argument(
        "--out", type=pathlib.Path, default=here.parent / "screenshots" / "catalog"
    )
    ap.add_argument(
        "--settle", type=float, default=1.5, help="seconds after a shot's keys"
    )
    ap.add_argument(
        "--no-launch", action="store_true", help="the app is open on its home screen"
    )
    ap.add_argument(
        "--only", help="save only these shots (the tour still runs in full)"
    )
    args = ap.parse_args()

    shots = parse(args.list)
    only = set(args.only.split(",")) if args.only else None
    args.out.mkdir(parents=True, exist_ok=True)
    flipper = Flipper(args.port)
    try:
        if not args.no_launch:
            status = flipper.launch(APP_PATH)
            if status == STATUS_APP_SYSTEM_LOCKED:
                raise SystemExit(
                    "an app is open on the Flipper: close it, or use --no-launch"
                )
            if status != 0:
                raise SystemExit(f"could not start {APP_PATH} (status {status})")
            print(f"started {APP_PATH}")
        flipper.start_stream()
        for name, steps in shots:
            for step in steps:
                k, _, arg = step.partition(":")
                if k == "sleep":
                    print(f"  waiting {arg} s")
                    time.sleep(float(arg))
                else:
                    flipper.key(k, held=arg == "long")
            if name == "_":
                continue
            time.sleep(args.settle)
            frame = flipper.screen_after(time.time() - args.settle)
            if frame is None or len(frame) != 1024:
                raise SystemExit(f"{name}: no screen from the Flipper")
            if only is None or name in only:
                path = args.out / f"{name}.png"
                png(path, frame)
                print(f"{path}")
    finally:
        flipper.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
