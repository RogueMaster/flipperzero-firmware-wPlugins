#!/usr/bin/env python3
"""Grab the Flipper's screen over RPC (the protobuf session qFlipper uses), optionally after
pressing some keys. Writes PNGs in the LCD's look: black pixels on (254,138,44) orange. At the
default 4x that is 512x256, the Apps Catalog screenshot size.

    fzscreen.py out.png                        # one frame
    fzscreen.py --keys down,down,ok out.png    # short presses first
    fzscreen.py --every 2 --count 30 'shots/rx-{n:03d}.png'

Safety: only SHORT presses are sent (press, short, release). RPC input has no hold timer, so
this can never produce the LONG presses that arm TX or start the test transmission in
dstar_hotspot. Use a by-id path, never a bare ttyACM. Needs pyserial (the ufbt toolchain's
python3 has it).
"""
import argparse, glob, os, signal, struct, sys, time, zlib

import serial

KEYS = {'up': 0, 'down': 1, 'right': 2, 'left': 3, 'ok': 4, 'back': 5}
PRESS, RELEASE, SHORT = 0, 1, 2
ORANGE, BLACK = (254, 138, 44), (0, 0, 0)


def varint(n):
    out = b''
    while True:
        b = n & 0x7F
        n >>= 7
        if n:
            out += bytes([b | 0x80])
        else:
            return out + bytes([b])


def field_varint(num, v):
    return varint(num << 3) + varint(v)


def field_bytes(num, data):
    return varint((num << 3) | 2) + varint(len(data)) + data


def parse(msg):
    """Top-level fields of a protobuf message: {num: [values]} (bytes for LEN, int for varint)."""
    out, i = {}, 0
    while i < len(msg):
        key, i = read_varint(msg, i)
        num, wt = key >> 3, key & 7
        if wt == 0:
            v, i = read_varint(msg, i)
        elif wt == 2:
            n, i = read_varint(msg, i)
            v, i = msg[i:i + n], i + n
        elif wt == 5:
            v, i = msg[i:i + 4], i + 4
        elif wt == 1:
            v, i = msg[i:i + 8], i + 8
        else:
            raise ValueError(f'wire type {wt}')
        out.setdefault(num, []).append(v)
    return out


def read_varint(buf, i):
    n = shift = 0
    while True:
        b = buf[i]
        i += 1
        n |= (b & 0x7F) << shift
        shift += 7
        if not b & 0x80:
            return n, i


class Rpc:
    def __init__(self, port):
        # write_timeout: a wedged Flipper must not hang the caller forever.
        self.s = serial.Serial(port, timeout=0.2, write_timeout=2)
        self.cid = 0
        self.s.reset_input_buffer()
        self.s.write(b'\r')
        self._drain(0.3)
        self.s.write(b'start_rpc_session\r')
        self._until(b'start_rpc_session\r\n', 3)
        self.buf = b''
        self.last = None

    def _drain(self, t):
        end = time.time() + t
        while time.time() < end:
            self.s.read(4096)

    def _until(self, marker, t):
        got, end = b'', time.time() + t
        while time.time() < end:
            got += self.s.read(256)
            if marker in got:
                return
        raise TimeoutError(f'no RPC session: {got[-200:]!r}')

    def send(self, num, body=b''):
        self.cid += 1
        msg = field_varint(1, self.cid) + field_bytes(num, body)
        self.s.write(varint(len(msg)) + msg)

    def recv(self, timeout):
        end = time.time() + timeout
        while True:
            try:
                n, i = read_varint(self.buf, 0)
                if len(self.buf) >= i + n:
                    msg, self.buf = self.buf[i:i + n], self.buf[i + n:]
                    return parse(msg)
            except IndexError:
                pass
            if time.time() >= end:
                return None
            self.buf += self.s.read(self.s.in_waiting or 1)

    def pump(self, t):
        """Consume everything for t seconds, keeping the newest frame (the stream only sends on redraw)."""
        end = time.time() + t
        while True:
            m = self.recv(max(0.0, end - time.time()))
            if m is None:
                return
            if 22 in m:
                self.last = parse(m[22][0])[1][0]

    def frame(self, settle=0.5):
        self.pump(settle)
        end = time.time() + 3
        while self.last is None and time.time() < end:
            self.pump(0.2)
        if self.last is None:
            raise TimeoutError('no screen frame')
        return self.last

    def short(self, key):
        for t in (PRESS, SHORT, RELEASE):
            self.send(23, field_varint(1, KEYS[key]) + field_varint(2, t))
            self.pump(0.03)

    def close(self):
        try:
            self.send(21)  # stop screen stream
            self.pump(0.1)
            self.send(19)  # stop session: back to the CLI
            self.pump(0.2)
        except Exception:
            pass
        finally:
            self.s.close()


def png(path, data, scale):
    w, h = 128 * scale, 64 * scale
    rows = []
    for y in range(64):
        line = bytearray()
        for x in range(128):
            on = (data[x + (y // 8) * 128] >> (y % 8)) & 1
            line += bytes(BLACK if on else ORANGE) * scale
        rows += [b'\x00' + bytes(line)] * scale
    raw = zlib.compress(b''.join(rows), 9)

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', raw) + chunk(b'IEND', b''))


def find_port():
    hits = sorted(glob.glob('/dev/serial/by-id/usb-Flipper_Devices*-if00'))
    if not hits:
        sys.exit('no Flipper CLI port under /dev/serial/by-id')
    return hits[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out', help="PNG path; with --count, a pattern like 'shot-{n:03d}.png'")
    ap.add_argument('--port', default=None, help='by-id path of the CLI port (if00)')
    ap.add_argument('--keys', default='', help='comma-separated short presses: up,down,left,right,ok,back')
    ap.add_argument('--wait', type=float, default=0.4, help='seconds after each key')
    ap.add_argument('--scale', type=int, default=4)
    ap.add_argument('--every', type=float, default=0)
    ap.add_argument('--count', type=int, default=1)
    a = ap.parse_args()
    port = a.port or find_port()
    if '/by-id/' not in port:
        sys.exit('use a /dev/serial/by-id path, not a bare ttyACM')
    keys = [k.strip() for k in a.keys.split(',') if k.strip()]
    for k in keys:
        if k not in KEYS:
            sys.exit(f'unknown key {k!r}')

    # Killed (SIGTERM) must still stop the stream and the session: a session left
    # streaming to a closed port can wedge the Flipper's CLI.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    rpc = Rpc(port)
    try:
        rpc.send(20)  # start screen stream
        rpc.frame()
        for k in keys:
            rpc.short(k)
            rpc.pump(a.wait)  # keep reading: frames left queued come back stale later
        for n in range(a.count):
            if n:
                rpc.pump(a.every)
            data = rpc.frame()
            path = a.out.format(n=n) if a.count > 1 else a.out
            png(path, data, a.scale)
            print(path, flush=True)
    finally:
        rpc.close()


if __name__ == '__main__':
    main()
