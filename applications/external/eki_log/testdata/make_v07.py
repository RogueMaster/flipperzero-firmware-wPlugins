"""Test card for v0.7: rides on stations added in 0.7 (Sendai, Nagoya, Hakata)."""

import struct, datetime


def dkey(dt):
    return ((dt.year - 2000) << 9) | (dt.month << 5) | dt.day


RIDES = [
    ((0x02, 0x73), (0x02, 0x6D), 0, 0, 330),  # Sendai - Iwanuma (JR Tohoku)
    ((0xA5, 0x78), (0xA5, 0x74), 1, 1, 240),  # Meitetsu Nagoya line, area 1
    ((0x47, 0x81), (0x47, 0x90), 0, 0, 2000),
    ((0x02, 0x1A), (0x02, 0x0B), 0, 0, 480),
]  # Omiya - Tabata (row was lowercase before)   # Hakata
hist, bal, seq = [], 5000, 0x10
d = datetime.date(2026, 12, 1)
for a, e, ea, xa, fare in RIDES:
    bal -= fare
    hist.append(
        bytes([0x16, 0x01, 0, 0])
        + struct.pack(">H", dkey(d))
        + bytes(a)
        + bytes(e)
        + struct.pack("<H", bal)
        + bytes([0])
        + struct.pack(">H", seq)
        + bytes([(ea << 6) | (xa << 4)])
    )  # byte 14 = 0x01 means "no exit" to the app
    seq += 1
    d += datetime.timedelta(days=1)
name = b"TEST v0.7".ljust(24, b"\0")
out = b"EKL1" + name + struct.pack("<HH", len(hist), 0) + bytes(4) + b"".join(hist)
open("TEST_v07.ekl", "wb").write(out)
print(len(out))
