#!/usr/bin/env python3
"""Capture read-only RadioSol418 screenshots from a connected Flipper Zero.

Uses only the Python standard library (POSIX termios + Flipper protobuf RPC).
Backs up /ext/apps_data/radiosol418/{devices,settings}.cfg on the Flipper SD
card, installs a placeholder Demo House (0xAA) config, navigates strictly
read-only screens (never triggering RF TX), writes 4x-scaled Flipper-orange
PNGs into docs/screenshots/, and restores the original config files.
"""

import argparse
import glob
import os
import select
import struct
import sys
import termios
import time
import zlib
from pathlib import Path

DATA_DIR = "/ext/apps_data/radiosol418"
FAP_PATH = "/ext/apps/Sub-GHz/radiosol418.fap"

DEMO_DEVICES_CFG = (
    "version=1\n"
    "H,AA,Demo House\n"
    "D,AA,00,Kitchen\n"
    "S,AA,20,Porch\n"
    "M,AA,16,Wall Keypad\n"
    "R,AA,07,Main Rptr\n"
).encode()

KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT, KEY_OK, KEY_BACK = 0, 1, 2, 3, 4, 5
TYPE_PRESS, TYPE_RELEASE, TYPE_SHORT = 0, 1, 2


def header_strip(frame: bytes) -> bytes:
    """Top-left title area (x=0..119, y=0..11) excluding selection highlight and scrollbar."""
    return frame[:120] + bytes(b & 0x0F for b in frame[128:248])


def enc_varint(v: int) -> bytes:
    b = bytearray()
    while True:
        byte = v & 0x7F
        v >>= 7
        if v:
            b.append(byte | 0x80)
        else:
            b.append(byte)
            return bytes(b)


def dec_varint(buf: bytearray, pos: int):
    val = 0
    shift = 0
    while pos < len(buf):
        b = buf[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, pos
        shift += 7
    return None, pos


def detect_port() -> str:
    candidates = sorted(glob.glob("/dev/cu.usbmodemflip_*") + glob.glob("/dev/ttyACM*"))
    if not candidates:
        raise RuntimeError(
            "No Flipper Zero serial port found (/dev/cu.usbmodemflip_* or /dev/ttyACM*)"
        )
    return candidates[0]


def parse_main_for_screen(msg: bytes):
    pos = 0
    while pos < len(msg):
        tag, pos = dec_varint(msg, pos)
        if tag is None:
            break
        field, wt = tag >> 3, tag & 7
        if wt == 0:
            _, pos = dec_varint(msg, pos)
        elif wt == 2:
            ln, pos = dec_varint(msg, pos)
            if ln is None or pos + ln > len(msg):
                break
            sub = msg[pos : pos + ln]
            pos += ln
            if field == 22:  # gui_screen_frame
                spos = 0
                while spos < len(sub):
                    stag, spos = dec_varint(sub, spos)
                    if stag is None:
                        break
                    sfield, swt = stag >> 3, stag & 7
                    if swt == 0:
                        _, spos = dec_varint(sub, spos)
                    elif swt == 2:
                        sln, spos = dec_varint(sub, spos)
                        if sfield == 1 and sln == 1024:
                            return bytes(sub[spos : spos + sln])
                        spos += sln
                    else:
                        break
        elif wt == 5:
            pos += 4
        elif wt == 1:
            pos += 8
        else:
            break
    return None


def save_png(frame: bytes, path: Path, scale: int = 4) -> None:
    w, h = 128, 64
    sw, sh = w * scale, h * scale
    bg = bytes([0xFF, 0x8C, 0x29])
    fg = bytes([0x11, 0x11, 0x11])
    rows = bytearray()
    for y in range(h):
        page = y // 8
        bit = 1 << (y % 8)
        row_px = bytearray()
        for x in range(w):
            row_px.extend((fg if (frame[page * 128 + x] & bit) else bg) * scale)
        for _ in range(scale):
            rows.append(0)
            rows.extend(row_px)

    def chunk(ctype: bytes, data: bytes) -> bytes:
        c = ctype + data
        return (
            struct.pack(">I", len(data))
            + c
            + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", sw, sh, 8, 2, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png)
    print(f"Saved {path.name} ({len(png)} bytes)")


class FlipperSession:
    def __init__(self, port: str):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B230400
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        self.cmd_id = 1
        self.rx_buf = bytearray()
        self.last_frame = None

    def close(self) -> None:
        os.close(self.fd)

    def drain(self, wait: float = 0.25) -> bytes:
        end = time.time() + wait
        out = bytearray()
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], 0.05)
            if r:
                try:
                    out.extend(os.read(self.fd, 8192))
                except BlockingIOError:
                    pass
        return bytes(out)

    def cli(self, cmd: str, wait: float = 0.4) -> str:
        os.write(self.fd, (cmd + "\r").encode())
        return self.drain(wait).decode(errors="replace")

    def _next_id(self) -> int:
        c = self.cmd_id
        self.cmd_id += 1
        return c

    def _send_rpc(self, payload: bytes) -> None:
        os.write(self.fd, enc_varint(len(payload)) + payload)

    def start_rpc(self) -> None:
        os.write(self.fd, b"start_rpc_session\r")
        self.drain(0.35)
        self.rx_buf.clear()
        self._send_rpc(b"\x08" + enc_varint(self._next_id()) + b"\xa2\x01\x00")
        self.pump_frames(0.55)
        if self.last_frame is None:
            raise RuntimeError("Did not receive initial Flipper screen frame")

    def stop_rpc(self) -> None:
        self._send_rpc(b"\x08" + enc_varint(self._next_id()) + b"\xaa\x01\x00")
        time.sleep(0.15)
        self._send_rpc(b"\x08" + enc_varint(self._next_id()) + b"\x9a\x01\x00")
        time.sleep(0.35)
        self.drain(0.2)

    def pump_frames(
        self, wait: float = 0.35, stop_on_change_from: bytes = None
    ) -> bytes:
        end = time.time() + wait
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], 0.03)
            if r:
                try:
                    self.rx_buf.extend(os.read(self.fd, 8192))
                except BlockingIOError:
                    pass
            while True:
                ln, pos = dec_varint(self.rx_buf, 0)
                if ln is None or pos + ln > len(self.rx_buf):
                    break
                msg = bytes(self.rx_buf[pos : pos + ln])
                del self.rx_buf[: pos + ln]
                frame = parse_main_for_screen(msg)
                if frame is not None:
                    self.last_frame = frame
                    if stop_on_change_from is not None and frame != stop_on_change_from:
                        time.sleep(0.08)
                        return self.last_frame
        return self.last_frame

    def key(self, k: int, expect_change: bool = False) -> bytes:
        before = self.last_frame
        for t, dt in ((TYPE_PRESS, 0.04), (TYPE_SHORT, 0.04), (TYPE_RELEASE, 0.06)):
            inner = b"\x08" + enc_varint(k) + b"\x10" + enc_varint(t)
            self._send_rpc(
                b"\x08"
                + enc_varint(self._next_id())
                + b"\xba\x01"
                + enc_varint(len(inner))
                + inner
            )
            time.sleep(dt)
        frame = self.pump_frames(0.65, stop_on_change_from=before)
        if expect_change and frame == before:
            raise RuntimeError(
                f"Expected screen change after key={k}, but frame did not change"
            )
        return frame

    def move_submenu(self, current_idx: int, target_idx: int) -> int:
        delta = target_idx - current_idx
        step_key = KEY_DOWN if delta > 0 else KEY_UP
        for _ in range(abs(delta)):
            self.key(step_key)
        return target_idx

    def back_until_header(
        self, target_header: bytes, max_hops: int = 5, name: str = "anchor"
    ) -> None:
        for _ in range(max_hops):
            if header_strip(self.last_frame) == target_header:
                return
            self.key(KEY_BACK)
            self.pump_frames(0.25)
        if header_strip(self.last_frame) != target_header:
            raise RuntimeError(
                f"Failed to return to {name} after {max_hops} Back presses (refusing to continue)"
            )


def capture_all(port: str, out_dir: Path, scale: int, rx_only: bool = False) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    flp = FlipperSession(port)
    in_rpc = False
    try:
        flp.cli("")
        flp.cli("loader close", 0.5)
        flp.cli(f"storage mkdir {DATA_DIR}", 0.3)
        ls_out = flp.cli(f"storage list {DATA_DIR}", 0.4)

        for cfg in ("devices.cfg", "settings.cfg"):
            if cfg in ls_out and f"{cfg}.bak" not in ls_out:
                flp.cli(f"storage copy {DATA_DIR}/{cfg} {DATA_DIR}/{cfg}.bak", 0.5)
                flp.cli(f"storage remove {DATA_DIR}/{cfg}", 0.4)

        os.write(
            flp.fd,
            f"storage write_chunk {DATA_DIR}/devices.cfg {len(DEMO_DEVICES_CFG)}\r".encode(),
        )
        time.sleep(0.2)
        flp.drain(0.15)
        os.write(flp.fd, DEMO_DEVICES_CFG)
        time.sleep(0.3)
        flp.drain(0.2)

        launch_cmd = (
            f"loader open {FAP_PATH} rx_only" if rx_only else f"loader open {FAP_PATH}"
        )
        flp.cli(launch_cmd, 0.9)
        flp.start_rpc()
        in_rpc = True

        def snap(filename: str) -> None:
            frame = flp.pump_frames(0.25)
            save_png(frame, out_dir / filename, scale=scale)

        main_header = header_strip(flp.last_frame)
        main_cursor = 0

        if rx_only:
            # RX-only Main Menu: 0=Remote, 1=RX Decode, 2=RX Raw, 3=Export Remotes, 4=About
            snap("01-main-menu.png")

            # Remote (Row 1 "Kitchen" highlighted)
            flp.key(KEY_OK, expect_change=True)
            snap("02-remote.png")

            # House Actions (Row 0 -> OK; RX-only items start at Discover Switches)
            flp.key(KEY_UP, expect_change=True)
            flp.key(KEY_OK, expect_change=True)
            snap("03-house-actions.png")

            # Discover Switches (Row 0 in RX-only House Actions -> Passive (Listen))
            flp.key(KEY_OK, expect_change=True)
            snap("04-discover-switches.png")

            # RX Decode, Export Remotes, About
            for target_idx, filename in (
                (1, "05-rx-decode.png"),
                (3, "06-export-remotes.png"),
                (4, "07-about.png"),
            ):
                flp.back_until_header(main_header, name="Main Menu")
                main_cursor = flp.move_submenu(main_cursor, target_idx)
                flp.key(KEY_OK, expect_change=True)
                snap(filename)
            return

        # 1. Main Menu
        snap("01-main-menu.png")

        # 2. Remote (item 0 -> opens on Row 1 "Kitchen")
        flp.key(KEY_OK, expect_change=True)
        snap("02-remote.png")

        # 6. Dim Picker (RIGHT on Kitchen — read-only, no TX)
        flp.key(KEY_RIGHT, expect_change=True)
        snap("06-dim-picker.png")

        # 7. Timed Fade / Delay (Back -> Remote Kitchen, LEFT -> Edit menu, Row 3 -> OK)
        flp.key(KEY_BACK, expect_change=True)
        flp.key(KEY_LEFT, expect_change=True)
        flp.move_submenu(0, 3)
        flp.key(KEY_OK, expect_change=True)
        snap("07-timed-picker.png")

        # 3. House Actions (Return to Main Menu -> Remote -> Row 0 -> OK)
        flp.back_until_header(main_header, name="Main Menu")
        flp.key(KEY_OK, expect_change=True)
        flp.key(KEY_UP, expect_change=True)
        flp.key(KEY_OK, expect_change=True)
        snap("03-house-actions.png")

        # 5. Discover Switches setup (Row 3 in House Actions)
        flp.move_submenu(0, 3)
        flp.key(KEY_OK, expect_change=True)
        snap("05-scan-switches.png")

        # 4. Special Modes (Return to Main Menu -> Remote -> Row 0 -> House Actions -> Row 6)
        flp.back_until_header(main_header, name="Main Menu")
        flp.key(KEY_OK, expect_change=True)
        flp.key(KEY_UP, expect_change=True)
        flp.key(KEY_OK, expect_change=True)
        flp.move_submenu(0, 6)
        flp.key(KEY_OK, expect_change=True)
        snap("04-special-modes.png")

        # Top-level Main Menu screens:
        # 1=Scan Houses, 2=RX Decode, 4=TX Raw, 5=Export Remotes, 6=About
        for target_idx, filename in (
            (1, "09-scan-houses.png"),
            (2, "08-rx-decode.png"),
            (4, "10-raw-tx.png"),
            (5, "12-export-remotes.png"),
            (6, "11-about.png"),
        ):
            flp.back_until_header(main_header, name="Main Menu")
            main_cursor = flp.move_submenu(main_cursor, target_idx)
            flp.key(KEY_OK, expect_change=True)
            snap(filename)
    finally:
        if in_rpc:
            flp.stop_rpc()
        flp.cli("")
        flp.cli("loader close", 0.5)
        ls_out = flp.cli(f"storage list {DATA_DIR}", 0.4)
        for cfg in ("devices.cfg", "settings.cfg"):
            if f"{cfg}.bak" in ls_out:
                flp.cli(f"storage remove {DATA_DIR}/{cfg}", 0.4)
                flp.cli(f"storage rename {DATA_DIR}/{cfg}.bak {DATA_DIR}/{cfg}", 0.4)
        flp.cli(f"loader open {FAP_PATH}", 0.7)
        flp.close()


def main() -> int:
    default_out = Path(__file__).resolve().parent.parent / "docs" / "screenshots"
    parser = argparse.ArgumentParser(
        description="Capture RadioSol418 Flipper Zero screenshots"
    )
    parser.add_argument(
        "--port", help="Flipper Zero serial port (auto-detected if omitted)"
    )
    parser.add_argument("--out", type=Path, default=None, help="Output directory")
    parser.add_argument(
        "--scale", type=int, default=4, help="Integer pixel scale factor (default: 4)"
    )
    parser.add_argument(
        "--rx-only",
        action="store_true",
        help="Capture only RX-only catalog screenshots",
    )
    parser.add_argument(
        "--full-only", action="store_true", help="Capture only full-mode screenshots"
    )
    args = parser.parse_args()

    port = args.port or detect_port()
    if args.rx_only:
        out_dir = args.out or (default_out / "catalog")
        print(f"Using Flipper Zero on {port} (RX-only catalog mode)")
        capture_all(port, out_dir, args.scale, rx_only=True)
    elif args.full_only:
        out_dir = args.out or default_out
        print(f"Using Flipper Zero on {port} (full mode)")
        capture_all(port, out_dir, args.scale, rx_only=False)
    else:
        base_out = args.out or default_out
        print(f"Using Flipper Zero on {port} (full + RX-only catalog)")
        capture_all(port, base_out, args.scale, rx_only=False)
        capture_all(port, base_out / "catalog", args.scale, rx_only=True)
    print("Done — original Flipper config restored.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
