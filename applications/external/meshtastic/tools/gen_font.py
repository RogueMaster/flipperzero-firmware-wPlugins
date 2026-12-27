#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The small font for short names, from a BDF pixel font.

The font is X11's "misc-fixed" 4x6 (its own notice: "Public domain font. Share and
enjoy."), as u8g2 carries it: https://github.com/olikraus/u8g2/tree/master/tools/font/bdf
The Flipper's firmware lends an app only its own three fonts, the smallest of which makes a
four-character short name 26 pixels wide; in this one it is 16.

    tools/gen_font.py 4x6.bdf src/mt_font_small.c [name]

Printable ASCII only. Each glyph is the font's whole cell, a byte a row, bit 7 leftmost.
"""
import sys


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print(__doc__, file=sys.stderr)
        return 2
    width = height = descent = 0
    glyphs: dict[int, list[int]] = {}
    with open(sys.argv[1], encoding="latin-1") as f:
        lines = iter(f.read().splitlines())
    for line in lines:
        if line.startswith("FONTBOUNDINGBOX"):
            _, w, h, _, d = line.split()
            width, height, descent = int(w), int(h), -int(d)
        elif line.startswith("ENCODING"):
            code = int(line.split()[1])
            bbx = (width, height, 0, -descent)
            for line in lines:
                if line.startswith("BBX"):
                    bbx = tuple(int(v) for v in line.split()[1:])
                elif line == "BITMAP":
                    break
            rows = []
            for line in lines:
                if line == "ENDCHAR":
                    break
                rows.append(
                    int(line, 16) << (8 * (1 - len(line) // 2))
                    if len(line) <= 2
                    else int(line[:2], 16)
                )
            if 0x20 <= code <= 0x7E:
                bw, bh, bx, by = bbx
                cell = [0] * height
                top = height - descent - by - bh  # rows above the glyph in the cell
                for i, row in enumerate(rows):
                    if 0 <= top + i < height:
                        cell[top + i] = (row >> bx) & 0xFF
                glyphs[code] = cell
    missing = [c for c in range(0x20, 0x7F) if c not in glyphs]
    if missing or not width:
        raise SystemExit(f"not a font with all of ASCII: {missing[:5]}")

    name = sys.argv[3] if len(sys.argv) == 4 else "mt_font_small"
    with open(sys.argv[2], "w") as out:
        out.write("// SPDX-License-Identifier: GPL-3.0-only\n")
        out.write(
            f"// Made by tools/gen_font.py from X11's public-domain misc-fixed {width}x{height}. Do not edit.\n"
        )
        out.write(f'#include "{name}.h"\n\n')
        out.write(f"const uint8_t {name}[95][{height}] = {{\n")
        for code in range(0x20, 0x7F):
            rows = ", ".join(f"0x{r:02X}" for r in glyphs[code])
            name = chr(code) if code not in (0x5C,) else "backslash"
            out.write(f"    {{{rows}}}, // {name}\n")
        out.write("};\n")
    print(f"{sys.argv[2]}: {width}x{height}, baseline {height - descent} rows down")
    for ch in "RPLY a664":
        for r in glyphs[ord(ch)]:
            print("".join("#" if r & (0x80 >> x) else "." for x in range(width)))
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
