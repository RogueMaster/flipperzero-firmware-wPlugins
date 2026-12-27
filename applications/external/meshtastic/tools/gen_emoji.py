#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Emoji for the Flipper's screen: every emoji of a monochrome emoji font as a 16x16
1-bit picture, in one file the app reads from the SD card.

The font is Noto Emoji (the monochrome one, "NotoEmoji[wght].ttf"), Copyright 2013
Google LLC, SIL Open Font License 1.1: https://github.com/google/fonts/tree/main/ofl/notoemoji
Nothing of it is kept in this repository but the pictures this makes of its glyphs.

    tools/gen_emoji.py NotoEmoji[wght].ttf assets/emoji.bin [sheet.png]

The file (all numbers little-endian):

    "MTEM"  u8 version = 1  u8 size = 16  u16 count
    count x u32   the code points, ascending
    count x 32    the pictures in that order: XBM, 16 rows of 2 bytes, bit 0 leftmost

A glyph is drawn at the largest size at which it fits 12 pixels, bold (thin strokes do
not survive 1 bit), and centered in its 16. The app's rows are 13 pixels: it draws the cell
two pixels up, so the glyph fills the row and leaves a pixel to the next. Needs Pillow built with FreeType.
"""
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

SIZE = 16  # the cell
FIT = 12  # the glyph inside it: what a 13-pixel row takes, four of which fit under the header
THRESHOLD = 100  # of 255: how much of a pixel the glyph covers before it is black
WEIGHT = "Bold"

# What is not an emoji of its own: joiners, variation selectors, skin tones, tags, and
# the digits and signs a keycap is made of (the font has them only for that).
SKIP = (
    {0x200D, 0x20E3, 0xFE0E, 0xFE0F}
    | set(range(0x1F3FB, 0x1F400))
    | set(range(0xE0000, 0xE0080))
    | set(range(0xFE000, 0xFF000))
)


def code_points(data: bytes) -> list[int]:
    """The font's cmap (format 12), without fontTools."""
    tables = struct.unpack(">H", data[4:6])[0]
    for i in range(tables):
        tag, _, offset, length = struct.unpack(
            ">4sIII", data[12 + 16 * i : 28 + 16 * i]
        )
        if tag == b"cmap":
            break
    else:
        raise SystemExit("no cmap table")
    cmap = data[offset : offset + length]
    found: set[int] = set()
    for i in range(struct.unpack(">H", cmap[2:4])[0]):
        _, _, sub = struct.unpack(">HHI", cmap[4 + 8 * i : 12 + 8 * i])
        if struct.unpack(">H", cmap[sub : sub + 2])[0] != 12:
            continue
        groups = struct.unpack(">I", cmap[sub + 12 : sub + 16])[0]
        for g in range(groups):
            start, end, _ = struct.unpack(
                ">III", cmap[sub + 16 + 12 * g : sub + 28 + 12 * g]
            )
            found.update(range(start, end + 1))
    return sorted(c for c in found if c >= 0xA0 and c not in SKIP)


def picture(fonts: list[ImageFont.FreeTypeFont], cp: int) -> Image.Image | None:
    for font in fonts:
        canvas = Image.new("L", (SIZE * 4, SIZE * 4), 0)
        ImageDraw.Draw(canvas).text(
            (SIZE * 2, SIZE * 2), chr(cp), font=font, fill=255, anchor="mm"
        )
        ink = canvas.point(lambda v: 255 if v >= THRESHOLD else 0)
        box = ink.getbbox()
        if not box:
            return None
        if box[2] - box[0] <= FIT and box[3] - box[1] <= FIT:
            left = box[0] - (SIZE - (box[2] - box[0])) // 2
            top = box[1] - (SIZE - (box[3] - box[1])) // 2
            return ink.crop((left, top, left + SIZE, top + SIZE))
    return None


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print(__doc__, file=sys.stderr)
        return 2
    path = sys.argv[1]
    fonts = []
    for size in range(20, 6, -1):
        font = ImageFont.truetype(path, size)
        font.set_variation_by_name(WEIGHT)
        fonts.append(font)
    with open(path, "rb") as f:
        candidates = code_points(f.read())

    pictures: list[tuple[int, Image.Image]] = []
    for cp in candidates:
        im = picture(fonts, cp)
        if im is not None:
            pictures.append((cp, im))

    with open(sys.argv[2], "wb") as out:
        out.write(b"MTEM" + struct.pack("<BBH", 1, SIZE, len(pictures)))
        for cp, _ in pictures:
            out.write(struct.pack("<I", cp))
        for _, im in pictures:
            px = im.load()
            for y in range(SIZE):
                row = sum(1 << x for x in range(SIZE) if px[x, y])
                out.write(struct.pack("<H", row))
    print(f"{sys.argv[2]}: {len(pictures)} emoji, {8 + len(pictures) * 36} bytes")

    if len(sys.argv) == 4:
        per_row = 48
        rows = (len(pictures) + per_row - 1) // per_row
        sheet = Image.new("L", (per_row * (SIZE + 2) + 2, rows * (SIZE + 2) + 2), 255)
        for i, (_, im) in enumerate(pictures):
            x, y = 2 + (i % per_row) * (SIZE + 2), 2 + (i // per_row) * (SIZE + 2)
            sheet.paste(im.point(lambda v: 0 if v else 255), (x, y))
        sheet = sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST)
        sheet.save(sys.argv[3])
    return 0


if __name__ == "__main__":
    sys.exit(main())
