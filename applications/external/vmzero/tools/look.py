#!/usr/bin/env python3
"""Capture the Flipper's screen once and decode that same frame.

Do not use `flipper_screenshot` + a separate decode step: a running game
repaints at 60 Hz, so the second capture is a different moment and the picture
will not match what you asked about. This grabs the framebuffer once, writes it
to disk, and decodes *those* bytes.

Also avoid decoding via the browser/view tooling: image parts in tool results
do not reach a text model as visual input. One character per pixel is not a
degradation -- the panel is 128x64 monochrome, so it is the same 8192 bits.
"""
import argparse
import sys

from flipper_mcp.imaging import frame_png
from flipper_mcp.transport import Flipper

from screen import load_mask, render, find_content


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="scratch/look.png", help="where to save the PNG")
    ap.add_argument("--crop", metavar="X0,Y0,X1,Y1", help="region to print")
    ap.add_argument(
        "--wide", action="store_true", help="two chars per pixel (square pixels)"
    )
    ap.add_argument(
        "--double", action="store_true", help="repeat each row for square pixels"
    )
    ap.add_argument(
        "--auto",
        action="store_true",
        help="crop to the bounding box of lit pixels (skips blank margins)",
    )
    args = ap.parse_args()

    with Flipper() as f:
        data, orient = f.screen_frame()
    png = frame_png(data, flipped=orient == 1)
    with open(args.out, "wb") as fh:
        fh.write(png)

    mask = load_mask(args.out)

    if args.crop:
        x0, y0, x1, y1 = (int(v) for v in args.crop.split(","))
    elif args.auto:
        x0, y0, x1, y1 = find_content(mask)
    else:
        x0, y0, x1, y1 = 0, 0, 128, 64

    render(mask, x0, y0, x1, y1, args.wide, args.double)

    lit = sum(sum(row) for row in mask)
    sys.stdout.flush()
    print(
        f"--- {args.out}; lit {lit}/8192; region {x0},{y0}..{x1},{y1}", file=sys.stderr
    )


if __name__ == "__main__":
    main()
