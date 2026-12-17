"""Format an empty VMU card, as upstream's cards_format() does (minus the PSP
clock). Used only to build card images for comparison tests."""

import struct, sys

BLK, BLOCKS = 512, 256


def format_card(date):
    img = bytearray(b"\xff" * (BLOCKS * BLK))
    img[241 * BLK : 256 * BLK] = b"\x00" * (15 * BLK)
    root = 255 * BLK
    img[root : root + 16] = b"\x55" * 16
    y, mo, d = date
    for i, v in enumerate([y // 100, y % 100, mo, d, 0, 0, 0, 0]):
        img[root + 0x30 + i] = (v // 10) << 4 | (v % 10)
    info = [255, 0, 255, 254, 1, 253, 13, 0, 200, 31, 0, 128]
    for i, v in enumerate(info):
        img[root + 0x40 + 2 * i] = v & 0xFF
        img[root + 0x41 + 2 * i] = v >> 8
    fat = [
        0xFFFC if i < 241 else (i - 1) if 242 <= i <= 253 else 0xFFFA
        for i in range(256)
    ]
    img[254 * BLK : 255 * BLK] = struct.pack("<256H", *fat)
    return img


if __name__ == "__main__":
    out = sys.argv[1]
    date = (
        tuple(int(x) for x in sys.argv[2].split("-"))
        if len(sys.argv) > 2
        else (2026, 3, 14)
    )
    open(out, "wb").write(format_card(date))
