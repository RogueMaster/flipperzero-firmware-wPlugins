#!/usr/bin/env python3
"""Compress the people database so the .fap can carry it.

The app bundles a compressed copy in `assets/` and unpacks it to the card the
first time it runs, so a .fap installed on its own still has the whole list —
which is what the app catalogue needs, since it delivers only the .fap.

Re-run this after editing `data/celebrities.csv` and commit the result. CI
re-runs it and fails if the two have drifted apart.

Layout of the packed file:

    u32 little-endian   uncompressed length
    bytes               heatshrink stream

The length is needed because the firmware's decoder reports a *short final
chunk* the same way it reports a failure: there is no "end of stream" return
from the chunk reader, so the app has to ask for exactly the remaining bytes.
A heatshrink stream carries no trailer to read a length from, hence the prefix.

Heatshrink, not gzip: the firmware supports both, but gzip only in some
firmwares — official firmware's `lib/toolbox/compress.h` defines
`CompressTypeHeatshrink` alone. The app has to build against official firmware
for the app catalogue, so heatshrink is the only choice that works everywhere.

The window and lookahead must match the values the app passes to the decoder.
A stream that refers further back than the decoder's window decodes to *wrong*
bytes rather than reporting an error, so these two files have to agree.
"""

from __future__ import annotations

import pathlib
import struct

import heatshrink2

ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE = ROOT / "data" / "celebrities.csv"
TARGET = ROOT / "assets" / "celebrities.csv.hs"

WINDOW_BITS = 13  # 8 KiB — must match CELEBRITIES_PACKED_WINDOW in main.c
LOOKAHEAD_BITS = 4  # must match CELEBRITIES_PACKED_LOOKAHEAD


def pack(data: bytes) -> bytes:
    stream = heatshrink2.compress(
        data, window_sz2=WINDOW_BITS, lookahead_sz2=LOOKAHEAD_BITS
    )
    return struct.pack("<I", len(data)) + stream


def main() -> None:
    data = SOURCE.read_bytes()
    packed = pack(data)
    TARGET.write_bytes(packed)
    print(f"{SOURCE.relative_to(ROOT)}   {len(data):>8} bytes")
    print(
        f"{TARGET.relative_to(ROOT)}  {len(packed):>8} bytes  ({len(data) / len(packed):.2f}x)"
    )


if __name__ == "__main__":
    main()
