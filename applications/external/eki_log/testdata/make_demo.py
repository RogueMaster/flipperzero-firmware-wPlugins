"""Demo card for the screenshots: invented rides around Tokyo over two months
(nothing from a real card)."""

import struct, datetime

RIDES = [  # (entry line, station), (exit line, station), fare
    ((0x25, 0x07), (0x25, 0x0A), 170),  # Shibuya - Shinjuku (Yamanote)
    ((0xE3, 0x3E), (0xE3, 0x36), 210),  # Shibuya - Ginza (Ginza line)
    ((0x25, 0x08), (0x25, 0x0F), 170),  # Harajuku - Ikebukuro
    ((0xE3, 0x2F), (0xE3, 0x2C), 180),  # Ueno - Asakusa
    ((0x03, 0x01), (0x03, 0x0D), 210),  # Tokyo - Shinjuku (Chuo)
    ((0xE3, 0x36), (0xE3, 0x3E), 210),  # Ginza - Shibuya
    ((0x25, 0x0A), (0x25, 0x07), 170),  # Shinjuku - Shibuya
]
AIRPORT = ((0xD5, 0x02), (0xD6, 0x06), 330)  # Shinagawa - Haneda Airport (Keikyu)


def dkey(dt):
    return ((dt.year - 2000) << 9) | (dt.month << 5) | dt.day


def ride(a, e, bal, d, seq):
    return (
        bytes([0x16, 0x01, 0, 0])
        + struct.pack(">H", dkey(d))
        + bytes(a)
        + bytes(e)
        + struct.pack("<H", bal)
        + bytes([0])
        + struct.pack(">H", seq)
        + bytes([0])
    )


hist, bal, seq = [], 3000, 1
d = datetime.date(2026, 10, 20)
plan = []
i = 0
while d <= datetime.date(2026, 12, 9):
    n = 2 if d.weekday() < 5 else 1
    for _ in range(n):
        plan.append(("ride", d, RIDES[i % len(RIDES)]))
        i += 1
    if d.day in (3, 17):
        plan.append(("shop", d, 480))
    d += datetime.timedelta(days=2 if d.weekday() < 4 else 3)
plan.append(("ride", datetime.date(2026, 12, 10), AIRPORT))
for kind, d, x in plan:
    if bal < 800:
        bal += 3000
        hist.append(
            bytes([0x08, 0x02, 0, 0])
            + struct.pack(">H", dkey(d))
            + bytes([0x25, 0x07, 0, 0])
            + struct.pack("<H", bal)
            + bytes([0])
            + struct.pack(">H", seq)
            + bytes([0])
        )
        seq += 1
    if kind == "ride":
        a, e, fare = x
        bal -= fare
        hist.append(ride(a, e, bal, d, seq))
        last = (a, e, fare, d)
    else:
        bal -= x
        hist.append(
            bytes([0xC7, 0x46, 0, 0])
            + struct.pack(">H", dkey(d))
            + bytes([0x9A, 0x40, 0x12, 0x34])
            + struct.pack("<H", bal)
            + bytes([0])
            + struct.pack(">H", seq)
            + bytes([0])
        )
    seq += 1
hist = hist[-60:]
# gate taps of the airport ride: in 05:41, out 06:02
a, e, fare, d = last
bcd = lambda v: ((v // 10) << 4) | (v % 10)
taps = [
    bytes([0xA0, 0])
    + bytes(a)
    + bytes([0x10, 0])
    + struct.pack(">H", dkey(d))
    + bytes([bcd(5), bcd(41)])
    + bytes(6),
    bytes([0x20, 0])
    + bytes(e)
    + bytes([0x20, 0])
    + struct.pack(">H", dkey(d))
    + bytes([bcd(6), bcd(2)])
    + struct.pack("<H", fare)
    + bytes(4),
]
name = b"Demo Suica".ljust(24, b"\0")
out = (
    b"EKL1"
    + name
    + struct.pack("<HH", len(hist), len(taps))
    + bytes(4)
    + b"".join(taps)
    + b"".join(hist)
)
open("DEMO000000000001.ekl", "wb").write(out)
print(len(hist), "entries, balance", bal, len(out), "bytes")
