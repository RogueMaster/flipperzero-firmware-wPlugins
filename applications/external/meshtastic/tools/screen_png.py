#!/usr/bin/env python3
"""The emulator's screen as text (`flipperemu shot --text`: two pixels to a character,
▀ ▄ █ and a blank) into a 512x256 PNG: the Flipper's 128x64 screen at four times its
size, black on the LCD's orange, as qFlipper saves a screenshot (and the app catalog
takes one).

    tools/screen_png.py SCREEN.txt OUT.png
"""
import sys

from PIL import Image

W, H, SCALE = 128, 64, 4
ORANGE, BLACK = (255, 130, 0), (0, 0, 0)
CELLS = {" ": (0, 0), "\u2580": (1, 0), "\u2584": (0, 1), "\u2588": (1, 1)}


def main(src, dst):
    lines = open(src, encoding="utf-8").read().split("\n")[: H // 2]
    img = Image.new("RGB", (W, H), ORANGE)
    px = img.load()
    for row, line in enumerate(lines):
        for x, ch in enumerate(line[:W]):
            top, bottom = CELLS.get(ch, (0, 0))
            if top:
                px[x, row * 2] = BLACK
            if bottom:
                px[x, row * 2 + 1] = BLACK
    img.resize((W * SCALE, H * SCALE), Image.Resampling.NEAREST).save(
        dst, optimize=True
    )


if __name__ == "__main__":
    main(*sys.argv[1:3])
