#!/usr/bin/env python3
"""Draw images/wiring_diagram.png, the GPIO wiring picture shown when the
startup screen cannot find a RYLR998.

It redraws the 2x mock-up in images/retry-screen.bmp at the Flipper's own
resolution: the top edge of the case with the 18-pin GPIO header (pins 1-8
and 9-18), and a wire from each pin the module uses up to a tag naming it.
The image is 128x52; the firmware draws the centre Retry button in the rows
below it. Run it from anywhere after changing the layout:

    python3 tools/wiring_icon.py
"""

from pathlib import Path

from PIL import Image

W, H = 128, 52

# 3x5 pixel font, rows top to bottom. Glyphs may be narrower than 3.
FONT = {
    "+": ["000", "010", "111", "010", "000"],
    ".": ["0", "0", "0", "0", "1"],
    "1": ["010", "110", "010", "010", "111"],
    "3": ["111", "001", "011", "001", "111"],
    "4": ["101", "101", "111", "001", "001"],
    "8": ["111", "101", "111", "101", "111"],
    "9": ["111", "101", "111", "001", "111"],
    "D": ["110", "101", "101", "101", "110"],
    "G": ["011", "100", "101", "101", "011"],
    "N": ["101", "111", "111", "101", "101"],
    "R": ["110", "101", "110", "101", "101"],
    "T": ["111", "010", "010", "010", "010"],
    "x": ["000", "000", "101", "010", "101"],
}

# Flipper pin, tag name, tag left edge, row of the wire's sideways jog
WIRES = [
    (9, "+3.3", 70, 36),
    (13, "Rx", 90, 34),
    (14, "Tx", 100, 37),
    (18, "GND", 110, 36),
]

TAG_W = 9
TAG_TOP = 5
NUM_BOTTOM = 13  # last row of the black block holding the pin number
TAG_BOTTOM = 29  # last row before the tag narrows to its point
NAME_BOTTOM = 27  # names are read bottom to top, starting on this row

CASE_Y = 40  # top edge of the Flipper
HEADER_Y = 42
PIN = 4
PITCH = 5
LEFT_HEADER_X = 10  # pins 1-8
RIGHT_HEADER_X = 66  # pins 9-18


def pin_x(n):
    """Left edge of Flipper pin n's square."""
    if n <= 8:
        return LEFT_HEADER_X + 2 + (n - 1) * PITCH
    return RIGHT_HEADER_X + 2 + (n - 9) * PITCH


def text_len(s):
    return sum(len(FONT[ch][0]) + 1 for ch in s) - 1


def main():
    img = Image.new("1", (W, H), 1)
    px = img.load()

    def dot(x, y, ink=0):
        px[x, y] = ink

    def hline(x0, x1, y, ink=0):
        for x in range(min(x0, x1), max(x0, x1) + 1):
            dot(x, y, ink)

    def vline(x, y0, y1, ink=0):
        for y in range(min(y0, y1), max(y0, y1) + 1):
            dot(x, y, ink)

    def rect(x, y, w, h, fill=False):
        if fill:
            for yy in range(y, y + h):
                hline(x, x + w - 1, yy)
        else:
            hline(x, x + w - 1, y)
            hline(x, x + w - 1, y + h - 1)
            vline(x, y, y + h - 1)
            vline(x + w - 1, y, y + h - 1)

    def text_up(x, y_bottom, s, ink=0):
        """Text rotated 90 degrees anticlockwise, read bottom to top."""
        y = y_bottom
        for ch in s:
            glyph = FONT[ch]
            for r, row in enumerate(glyph):
                for c, bit in enumerate(row):
                    if bit == "1":
                        dot(x + r, y - c, ink)
            y -= len(glyph[0]) + 1

    # Top edge of the case, sloping down at the corners
    hline(8, 119, CASE_Y)
    for i in range(1, 7):
        dot(8 - i, CASE_Y + i)
        dot(119 + i, CASE_Y + i)

    # The two header blocks; pins in use are filled
    used = {w[0] for w in WIRES}
    for hx, first, last in ((LEFT_HEADER_X, 1, 8), (RIGHT_HEADER_X, 9, 18)):
        count = last - first + 1
        rect(hx, HEADER_Y, count * PITCH + 3, PIN + 4)
        for n in range(first, last + 1):
            rect(pin_x(n), HEADER_Y + 2, PIN, PIN, fill=n in used)

    for n, name, tx, jog_y in WIRES:
        # Tag: black block with the pin number, outlined body with the
        # name, then a point
        rect(tx, TAG_TOP, TAG_W, NUM_BOTTOM - TAG_TOP + 1, fill=True)
        vline(tx, NUM_BOTTOM, TAG_BOTTOM)
        vline(tx + TAG_W - 1, NUM_BOTTOM, TAG_BOTTOM)
        mid = tx + TAG_W // 2
        for i in range(1, 5):
            dot(mid - (4 - i), TAG_BOTTOM + i)
            dot(mid + (4 - i), TAG_BOTTOM + i)

        num = str(n)
        assert text_len(num) <= NUM_BOTTOM - TAG_TOP - 1, num
        num_space = NUM_BOTTOM - TAG_TOP + 1
        num_bottom = NUM_BOTTOM - (num_space - text_len(num)) // 2
        text_up(tx + 2, num_bottom, num, ink=1)
        assert text_len(name) <= NAME_BOTTOM - NUM_BOTTOM - 1, name
        text_up(tx + 2, NAME_BOTTOM, name)

        # Wire: down from the point, across to the pin, down into it
        tip_y = TAG_BOTTOM + 4
        wire_x = pin_x(n) + 1
        vline(mid, tip_y, jog_y)
        hline(mid, wire_x, jog_y)
        vline(wire_x, jog_y, HEADER_Y + 1)

    out = Path(__file__).resolve().parent.parent / "images" / "wiring_diagram.png"
    img.save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
