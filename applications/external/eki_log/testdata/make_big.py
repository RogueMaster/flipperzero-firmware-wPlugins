"""Synthetic Eki Log card for tests: 120 entries over ~40 days, gate taps for the
newest rides. Stations taken from the TEST_suica_kansai_hokkaido.nfc file."""

import struct, datetime

pairs = [
    ((0x0D, 0x53), (0x0D, 0x3F)),
    ((0x86, 0x3E), (0x87, 0x34)),
    ((0x26, 0xC2), (0x0D, 0x53)),
    ((0x9F, 0x01), (0x9F, 0x37)),
    ((0x0C, 0x01), (0x0C, 0x03)),
    ((0x87, 0x40), (0x86, 0x3E)),
]
fares = [210, 250, 1230, 440, 180, 300]
d = datetime.date(2026, 7, 1)
bal, seq, hist, taps, ride = 20000, 1, [], [], 0


def dkey(dt):
    return ((dt.year - 2000) << 9) | (dt.month << 5) | dt.day


while len(hist) < 120:
    for k in range(3):
        if len(hist) >= 120:
            break
        if bal < 2000:
            bal += 5000
            b = (
                bytes([0x08, 0x02, 0, 0])
                + struct.pack(">H", dkey(d))
                + bytes([0x0D, 0x53, 0, 0])
                + struct.pack("<H", bal)
                + bytes([0])
                + struct.pack(">H", seq)
                + bytes([0])
            )
        else:
            (a, e) = pairs[ride % len(pairs)]
            fare = fares[ride % len(fares)]
            ride += 1
            bal -= fare
            b = (
                bytes([0x16, 0x01, 0, 0])
                + struct.pack(">H", dkey(d))
                + bytes(a)
                + bytes(e)
                + struct.pack("<H", bal)
                + bytes([0])
                + struct.pack(">H", seq)
                + bytes([0])
            )
            last = (b, a, e, fare, d, 7 + k * 4)
        hist.append(b)
        seq += 1
    d += datetime.timedelta(days=1 if d.day % 3 else 2)
# gate taps for the last ride: entry and exit, times 18:05 -> 18:42
b, a, e, fare, dd, h = last
bcd = lambda v: ((v // 10) << 4) | (v % 10)
taps.append(
    bytes([0x80 | 0x20, 0])
    + bytes(a)
    + bytes([0x10, 0])
    + struct.pack(">H", dkey(dd))
    + bytes([bcd(18), bcd(5)])
    + bytes(6)
)
taps.append(
    bytes([0x20, 0])
    + bytes(e)
    + bytes([0x20, 0])
    + struct.pack(">H", dkey(dd))
    + bytes([bcd(18), bcd(42)])
    + struct.pack("<H", fare)
    + bytes(4)
)
name = b"TEST big card".ljust(24, b"\0")
out = (
    b"EKL1"
    + name
    + struct.pack("<HH", len(hist), len(taps))
    + bytes(4)
    + b"".join(taps)
    + b"".join(hist)
)
open("TEST_big.ekl", "wb").write(out)
print(
    len(hist),
    "entries",
    len(taps),
    "taps",
    len(out),
    "bytes; last ride",
    dd,
    "fare",
    fare,
)
