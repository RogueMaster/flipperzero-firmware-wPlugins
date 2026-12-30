#!/usr/bin/env python3
"""Build files/gb2312_12.bin, the 12 px Chinese font the app shows route names with.

    python3 tools/make_font.py fusion-pixel-12px-monospaced-zh_hans.bdf files/gb2312_12.bin

Input is the monospaced zh_hans BDF of Fusion Pixel Font 12px (SIL OFL 1.1,
https://github.com/TakWolf/fusion-pixel-font). The output holds every GB2312
character (rows 0xA1..0xF7), indexed by the two bytes of its code:

    0   "LBJF"
    4   version (1), glyph width, glyph height, bytes per glyph
    8   first lead byte, number of rows, characters per row, 0
    12  Unicode code point of each character, uint16 LE (0 = not assigned)
    ..  glyphs in XBM layout: row by row, 2 bytes per row, bit 0 = left pixel
"""

import struct
import sys

FIRST_ROW = 0xA1
LAST_ROW = 0xF7
COLS = 94
WIDTH = 12
HEIGHT = 12


def read_bdf(path):
    """Return ({code point: (bbx, [row ints])}, font bounding box)."""
    glyphs = {}
    font_box = None
    encoding = None
    bbx = None
    rows = None
    with open(path, encoding="ascii", errors="replace") as bdf:
        for line in bdf:
            word, _, rest = line.strip().partition(" ")
            if word == "FONTBOUNDINGBOX":
                font_box = tuple(int(v) for v in rest.split())
            elif word == "ENCODING":
                encoding = int(rest.split()[0])
            elif word == "BBX":
                bbx = tuple(int(v) for v in rest.split())
            elif word == "BITMAP":
                rows = []
            elif word == "ENDCHAR":
                if encoding is not None and encoding >= 0 and bbx and rows is not None:
                    glyphs[encoding] = (bbx, rows)
                encoding = bbx = rows = None
            elif rows is not None and word:
                # Rows are hex, padded to whole bytes, leftmost pixel in the top bit
                rows.append((int(word, 16), len(word) * 4))
    if font_box is None:
        raise SystemExit("no FONTBOUNDINGBOX in the BDF")
    return glyphs, font_box


def render(glyph, font_box):
    """Place a glyph in the WIDTH x HEIGHT cell and return its XBM bytes."""
    (w, h, xoff, yoff), rows = glyph
    _, box_h, box_x, box_y = font_box
    top = (box_h + box_y) - (h + yoff)
    left = xoff - box_x
    out = bytearray(HEIGHT * 2)
    for r, (bits, nbits) in enumerate(rows[:h]):
        y = top + r
        if not 0 <= y < HEIGHT:
            continue
        line = 0
        for c in range(w):
            x = left + c
            if 0 <= x < WIDTH and bits >> (nbits - 1 - c) & 1:
                line |= 1 << x
        out[y * 2] = line & 0xFF
        out[y * 2 + 1] = line >> 8
    return bytes(out)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    glyphs, font_box = read_bdf(sys.argv[1])
    if font_box[0] != WIDTH or font_box[1] != HEIGHT:
        raise SystemExit(f"expected a {WIDTH}x{HEIGHT} font, got {font_box}")

    row_count = LAST_ROW - FIRST_ROW + 1
    code_points = []
    bitmaps = []
    assigned = missing = 0
    for lead in range(FIRST_ROW, LAST_ROW + 1):
        for trail in range(0xA1, 0xA1 + COLS):
            try:
                char = bytes((lead, trail)).decode("gb2312")
            except UnicodeDecodeError:
                char = None
            glyph = glyphs.get(ord(char)) if char else None
            if char:
                assigned += 1
                if glyph is None:
                    missing += 1
            code_points.append(ord(char) if char else 0)
            bitmaps.append(render(glyph, font_box) if glyph else bytes(HEIGHT * 2))

    with open(sys.argv[2], "wb") as out:
        out.write(b"LBJF")
        out.write(bytes((1, WIDTH, HEIGHT, HEIGHT * 2, FIRST_ROW, row_count, COLS, 0)))
        out.write(struct.pack(f"<{len(code_points)}H", *code_points))
        out.write(b"".join(bitmaps))

    print(f"{assigned} GB2312 characters, {missing} without a glyph in the font")


if __name__ == "__main__":
    main()
