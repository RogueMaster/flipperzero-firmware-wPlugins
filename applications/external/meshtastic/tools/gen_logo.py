#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The header logo: the Meshtastic mark, fitted to the Flipper's pixels.

The logo is a trademark and its artwork lives in https://github.com/meshtastic/design.
At ten pixels of height a plain downscale of it cannot have straight strokes: its
diagonals rise 5 in 3, which no pixel grid that small can hold, and the result wobbles.
So the mark is fitted to the grid instead, as a font's hinting does: the same two shapes
(a slash, and a chevron whose left leg runs parallel to it), with strokes two pixels wide
that step one pixel every two rows.

`hinted_mark()` is that construction; gen_chirpy.py uses it for the logo on Chirpy's
chest too. To keep it tied to the artwork it stands for, this script checks the result
against the design repository's own file and fails when the two no longer agree:

    # rasterise the SVG large first (macOS: Quick Look; anywhere: rsvg-convert, Inkscape)
    qlmanage -t -s 1000 -o /tmp <design>/logo/svg/Mesh_Logo_Black_Small.svg
    tools/gen_logo.py /tmp/Mesh_Logo_Black_Small.svg.png images/logo_16x10.png

With a third argument it also writes the app's 10x10 icon for the Flipper's Apps list
(the same mark at six rows, centered):

    tools/gen_logo.py /tmp/Mesh_Logo_Black_Small.svg.png images/logo_16x10.png icon.png

Needs Pillow. Usage of the logo: https://meshtastic.org/docs/legal/licensing-and-trademark/
"""
import sys

from PIL import Image

HEIGHT = 10  # the header is 12 pixels with its rule
STROKE = 2
MIN_AGREEMENT = (
    0.60  # share of the official mark's ink box-for-box under the fitted one
)


def hinted_mark(height: int, stroke: int = STROKE) -> list[list[bool]]:
    """The mark on a pixel grid, as rows of booleans. `height` must be even."""
    assert height % 2 == 0
    slash = [
        (height - 1 - r) // 2 for r in range(height)
    ]  # left edge of the slash, per row
    offset = (
        height // 2 + 1
    )  # the chevron's left leg is the slash, this far to the right
    apex = slash[0] + offset
    width = apex + (height - 1) // 2 + stroke
    rows = [[False] * width for _ in range(height)]
    for r in range(height):
        for left in (slash[r], slash[r] + offset, apex + r // 2):
            for x in range(left, left + stroke):
                rows[r][x] = True
    return rows


def official(path: str, width: int, height: int) -> Image.Image:
    """The design repository's mark as ink coverage (0-255), stretched over width x height."""
    src = Image.open(path).convert("RGBA")
    ink = Image.new("L", src.size)
    ink.putdata([(255 - (r + g + b) // 3) * a // 255 for r, g, b, a in src.getdata()])
    ink = ink.crop(ink.point(lambda v: 255 if v > 128 else 0).getbbox())
    return ink.resize((width, height), Image.LANCZOS)


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print(__doc__, file=sys.stderr)
        return 2
    rows = hinted_mark(HEIGHT)
    width = len(rows[0])
    ref = official(sys.argv[1], width, HEIGHT)
    total = sum(ref.getdata())
    covered = sum(
        ref.getpixel((x, y)) for y in range(HEIGHT) for x in range(width) if rows[y][x]
    )
    agreement = covered / total
    for row in rows:
        print("".join("#" if v else "." for v in row))
    print(f"{width}x{HEIGHT}; {agreement:.0%} of the official mark's ink is under it")
    if agreement < MIN_AGREEMENT:
        print("the fitted mark no longer matches the official artwork", file=sys.stderr)
        return 1
    out = Image.new("1", (width, HEIGHT), 1)
    for y, row in enumerate(rows):
        for x, v in enumerate(row):
            if v:
                out.putpixel((x, y), 0)
    out.save(sys.argv[2])
    print(sys.argv[2])
    if len(sys.argv) == 4:
        small = hinted_mark(6)  # 10 wide
        icon = Image.new("1", (10, 10), 1)
        for y, row in enumerate(small):
            for x, v in enumerate(row):
                if v:
                    icon.putpixel((x, y + 2), 0)
        icon.save(sys.argv[3])
        print(sys.argv[3])
    return 0


if __name__ == "__main__":
    sys.exit(main())
