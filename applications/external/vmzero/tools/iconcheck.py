#!/usr/bin/env python3
"""Check that an icon is a valid catalog app icon, and show what it will look like.

The catalog wants exactly 10x10 1-bit PNG. The firmware copies those 100 bits
verbatim into the FAP's `.fapmeta`, so anything else (8-bit RGB, greyscale,
alpha, the wrong size) either fails the catalog review or silently renders as
noise on the device -- and a 10x10 canvas is too small to eyeball at 1x.

    uv run python tools/iconcheck.py [vmzero.png]
"""
import sys

from PIL import Image

SIZE = 10


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "vmzero.png"
    im = Image.open(path)
    problems = []

    if im.size != (SIZE, SIZE):
        problems.append(f"size is {im.size[0]}x{im.size[1]}, must be {SIZE}x{SIZE}")
    if im.mode != "1":
        problems.append(
            f"mode is {im.mode!r}, must be '1' (1-bit): {im.mode} will not match the spec"
        )

    # Downsample by hand so a wrong-size icon still produces a preview.
    mono = (
        im.convert("L")
        .resize((SIZE, SIZE), Image.NEAREST)
        .point(lambda v: 255 if v < 128 else 0)
    )
    px = mono.load()
    rows = [[px[x, y] > 128 for x in range(SIZE)] for y in range(SIZE)]

    print(f"{path}: {im.size[0]}x{im.size[1]} mode={im.mode}")
    for row in rows:
        print("  " + "".join("##" if p else ".." for p in row))

    ink = sum(sum(r) for r in rows)
    print(f"  ink {ink}/100")
    if ink == 0:
        problems.append("icon is entirely blank")
    elif ink == 100:
        problems.append("icon is entirely filled")

    # The bytes the firmware embeds in `.fapmeta`: one bit per pixel, LSB =
    # leftmost, 16 bits per row (little-endian), set where the icon has ink.
    # Compare against `readelf -x .fapmeta dist/vmzero.fap`.
    packed = []
    for row in rows:
        v = sum(1 << x for x, p in enumerate(row) if p)
        packed.extend([v & 0xFF, v >> 8])
    print("  .fapmeta bytes:", " ".join(f"{b:02x}" for b in packed))

    for p in problems:
        print(f"  FAIL: {p}")
    if not problems:
        print("  OK: valid 10x10 1-bit catalog icon")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
