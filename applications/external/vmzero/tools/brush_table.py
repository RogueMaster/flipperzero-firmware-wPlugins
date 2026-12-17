#!/usr/bin/env python3
"""Generate the splash spiral's brush table.

The brush is a disc of a given diameter, stamped along the path. Each entry in
the table is the disc's horizontal half-width for one row, in whole pixels, so
a row with half-width r paints 2r+1 pixels.

The numbers are radii, not diameters, which is the mistake that made the stroke
look far too fat: a table of {2,3,3,2} paints rows 5,7,7,5 wide, i.e. a 7 px
stroke, while the comment beside it claimed 4 px.

Sampling uses a radius of d/2 + 1/4 with pixel centres, so the outermost rows
fall inside the disc and come out one whole step narrower -- that tapering is
what rounds the ends. Without the +1/4 the top and bottom rows of an even
diameter collapse to zero width.

Run with no argument to see every candidate diameter:

    uv run python tools/brush_table.py

then copy the row for the diameter you want into src/vmu_splash.c. Do not type
the table by hand: hand-writing it alongside the width macro is how the two
drifted apart.
"""
import math
import sys


def disc(diameter: int) -> list[int]:
    """Half-width of each row of a disc, top to bottom."""
    radius = diameter / 2.0 + 0.25
    out = []
    for row in range(diameter):
        dy = row - (diameter - 1) / 2.0
        chord = radius * radius - dy * dy
        out.append(int(math.floor(math.sqrt(chord) + 1e-9)) if chord > 0 else 0)
    return out


def main() -> int:
    diameters = [int(a) for a in sys.argv[1:]] or range(1, 9)
    for d in diameters:
        table = disc(d)
        widths = [2 * h + 1 for h in table]
        mean = sum(widths) / len(widths)
        print(
            f"diameter {d}: {len(table)} rows, width {min(widths)}-{max(widths)} px "
            f"(mean {mean:.2f}) -> "
            f"{{{', '.join(str(h) for h in table)}}}"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
