#!/usr/bin/env python3
"""Render a saved Flipper screenshot as 1:1 ASCII.

Why ASCII and not the PNG: the panel is 128x64 monochrome -- exactly 8192 bits
of information and no more. `flipper_screenshot` returns that framebuffer
upscaled 4x to 512x256, which adds no information. Printing one character per
pixel is therefore *lossless*, not a lossy workaround: it is the same data the
panel holds, in a form that survives being pasted into a text transcript.

The part that actually matters is *which* frame is decoded. This reads the PNG
already saved to disk. Asking the device again would return a new frame, and a
running game repaints at 60 Hz, so a second capture is a different moment --
decoding a fresh frame while looking at a saved one is what made these screens
unreadable.
"""
import argparse
import sys

from PIL import Image


def load_mask(path):
    """Return a 64x128 grid of booleans, True where the pixel is lit."""
    im = Image.open(path).convert("RGB")
    # The PNG is the 128x64 panel at 4x nearest-neighbour; nominal sizes are
    # handled by resampling with NEAREST so no pixel value is invented.
    if im.size != (128, 64):
        im = im.resize((128, 64), Image.NEAREST)
    px = im.load()
    # Backlight is orange (255,130,0), ink is black, so the red channel cleanly
    # separates them.
    return [[px[x, y][0] < 128 for x in range(128)] for y in range(64)]


def find_content(mask):
    """Bounding box of lit pixels, padded slightly; whole screen if nothing lit."""
    xs = [x for y in range(64) for x in range(128) if mask[y][x]]
    ys = [y for y in range(64) for x in range(128) if mask[y][x]]
    if not xs:
        return 0, 0, 128, 64
    return (
        max(0, min(xs) - 1),
        max(0, min(ys) - 1),
        min(128, max(xs) + 2),
        min(64, max(ys) + 2),
    )


def render(mask, x0, y0, x1, y1, wide, double):
    """Print a region.

    A terminal cell is about twice as tall as it is wide, so a 1:1 dump looks
    vertically squashed and narrow glyphs (l, i, .) turn to mush. `wide` prints
    two characters per pixel horizontally and `double` repeats each row, which
    together give square pixels -- the same aspect as the real panel.
    """
    on, off = ("██", "  ") if wide else ("#", ".")
    for y in range(y0, y1):
        line = "".join(on if mask[y][x] else off for x in range(x0, x1))
        print(line)
        if double:
            print(line)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "png", help="screenshot saved via flipper_screenshot(save_path=...)"
    )
    ap.add_argument("--crop", metavar="X0,Y0,X1,Y1", help="region to print")
    ap.add_argument(
        "--wide", action="store_true", help="two chars per pixel (square pixels)"
    )
    ap.add_argument(
        "--double", action="store_true", help="repeat each row (square pixels)"
    )
    args = ap.parse_args()

    mask = load_mask(args.png)

    if args.crop:
        try:
            x0, y0, x1, y1 = (int(v) for v in args.crop.split(","))
        except ValueError:
            sys.exit("--crop wants X0,Y0,X1,Y1")
    else:
        x0, y0, x1, y1 = 0, 0, 128, 64

    x0, y0 = max(0, x0), max(0, y0)
    x1, y1 = min(128, x1), min(64, y1)
    render(mask, x0, y0, x1, y1, args.wide, args.double)

    lit = sum(sum(row) for row in mask)
    sys.stdout.flush()
    print(f"--- lit {lit}/8192 pixels; region {x0},{y0}..{x1},{y1}", file=sys.stderr)


if __name__ == "__main__":
    main()
