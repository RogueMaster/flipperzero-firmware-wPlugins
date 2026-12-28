#!/usr/bin/env python3
"""Convert the 128x64 P4 bitmaps written by the fake framebuffer into PNGs.

Standard library only (zlib + struct). Usage:
    python3 pbm_to_png.py <pbm_dir> <png_dir> [scale]

Pixels set in the bitmap are drawn dark on a Flipper-orange backlight, scaled
nearest-neighbour so the 5x7 pixel font stays readable.
"""
import os
import struct
import sys
import zlib

BG = (255, 130, 0)  # backlight
FG = (26, 18, 5)  # "on" pixel


def read_pbm(path):
    with open(path, "rb") as f:
        data = f.read()
    # Header: "P4\n<w> <h>\n" (comments not produced by fake_ui.c)
    nl = data.index(b"\n")
    magic = data[:nl]
    if magic != b"P4":
        raise ValueError("not a P4 bitmap: %s" % path)
    nl2 = data.index(b"\n", nl + 1)
    w, h = [int(x) for x in data[nl + 1 : nl2].split()]
    bits = data[nl2 + 1 :]
    stride = (w + 7) // 8
    if len(bits) < stride * h:
        raise ValueError("short bitmap: %s" % path)
    return w, h, bits, stride


def write_png(path, w, h, rows):
    def chunk(tag, payload):
        c = struct.pack(">I", len(payload)) + tag + payload
        return c + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + r for r in rows)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def convert(src, dst, scale):
    w, h, bits, stride = read_pbm(src)
    bg = bytes(BG)
    fg = bytes(FG)
    rows = []
    for y in range(h):
        line = bytearray()
        row = bits[y * stride : (y + 1) * stride]
        for x in range(w):
            on = (row[x >> 3] >> (7 - (x & 7))) & 1
            line += (fg if on else bg) * scale
        for _ in range(scale):
            rows.append(bytes(line))
    write_png(dst, w * scale, h * scale, rows)


def main(argv):
    if len(argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    src_dir, dst_dir = argv[1], argv[2]
    scale = int(argv[3]) if len(argv) > 3 else 3
    os.makedirs(dst_dir, exist_ok=True)
    count = 0
    for name in sorted(os.listdir(src_dir)):
        if not name.endswith(".pbm"):
            continue
        convert(
            os.path.join(src_dir, name),
            os.path.join(dst_dir, name[:-4] + ".png"),
            scale,
        )
        count += 1
    print("converted %d bitmaps -> %s" % (count, dst_dir))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
