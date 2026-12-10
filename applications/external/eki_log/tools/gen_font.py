"""Build files/jp12.bin from the Shinonome 12 px bitmap fonts (public domain,
http://openlab.jp/efont/shinonome/). Draws the characters in tools/jp_chars.txt
(station names, written by gen_jp.py) and tools/ui_ja.txt (menus).

Usage: python tools/gen_font.py <shinonome bdf folder>"""

import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "files", "jp12.bin")
BDF = sys.argv[1]


def read_bdf(path, to_cp):
    """{code point: 12 rows (ints, bit x = column x)} from a BDF file."""
    out, asc = {}, 10
    lines = open(path, encoding="latin-1").read().split("\n")
    i = 0
    while i < len(lines):
        ln = lines[i]
        if ln.startswith("FONT_ASCENT"):
            asc = int(ln.split()[1])
        if ln.startswith("STARTCHAR"):
            enc = w = h = xo = yo = None
            rows = []
            i += 1
            while not lines[i].startswith("ENDCHAR"):
                p = lines[i].split()
                if p[0] == "ENCODING":
                    enc = int(p[1])
                elif p[0] == "BBX":
                    w, h, xo, yo = map(int, p[1:5])
                elif p[0] == "BITMAP":
                    i += 1
                    while not lines[i].startswith("ENDCHAR"):
                        rows.append(lines[i].strip())
                        i += 1
                    break
                i += 1
            cp = to_cp(enc) if enc is not None and enc >= 0 else None
            if cp:
                cell = [0] * 12
                top = asc - (yo + h)
                for r, hx in enumerate(rows):
                    bits = int(hx, 16)
                    nb = len(hx) * 4
                    for x in range(w):
                        if bits >> (nb - 1 - x) & 1:
                            y, cx = top + r, xo + x
                            if 0 <= y < 12 and 0 <= cx < 12:
                                cell[y] |= 1 << cx
                out[cp] = cell
        i += 1
    return out


def jis0208(code):
    try:
        return ord(bytes([(code >> 8) | 0x80, (code & 0xFF) | 0x80]).decode("euc_jp"))
    except (UnicodeDecodeError, TypeError, ValueError):
        return None


def latin(code):
    return code if 0x20 < code < 0x7F else None


def kana(code):
    return 0xFF61 + code - 0xA1 if 0xA1 <= code <= 0xDF else None


glyphs = {}
glyphs.update(read_bdf(os.path.join(BDF, "shnmk12.bdf"), jis0208))
glyphs.update(read_bdf(os.path.join(BDF, "shnm6x12a.bdf"), latin))
glyphs.update(read_bdf(os.path.join(BDF, "shnm6x12r.bdf"), kana))
# JIS X 0208 maps some symbols to different code points than the ones in
# station names: add the usual equivalents
for a, b in {0xFF5E: 0x301C, 0x2212: 0xFF0D, 0x2015: 0x2014, 0xFFE0: 0xA2}.items():
    if a not in glyphs and b in glyphs:
        glyphs[a] = glyphs[b]

want = [
    ord(c)
    for c in open(os.path.join(HERE, "jp_chars.txt"), encoding="utf8").read().strip()
]
ui = set(open(os.path.join(HERE, "ui_ja.txt"), encoding="utf8").read()) - set(" \n\r")
want = sorted(set(want) | {ord(c) for c in ui})
keep, missing = [], []
for cp in want:
    (keep if cp in glyphs else missing).append(cp)
blob = b"".join(struct.pack("<H", r) for cp in keep for r in glyphs[cp])
out = (
    struct.pack("<4sH", b"JP12", len(keep))
    + b"".join(struct.pack("<H", c) for c in keep)
    + blob
)
open(FONT, "wb").write(out)
print("glyphs", len(keep), "bytes", len(out), "missing", len(missing))
print("missing:", " ".join(f"U+{c:04X}" for c in missing))
