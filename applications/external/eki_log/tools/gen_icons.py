"""Pixel icons for the Eki Log look preview. '#' = black pixel."""

import struct
from PIL import Image, ImageDraw
import os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "images")
ICONS = {
    "MenuSettings_10x10": """
....##....
.#.####.#.
.########.
..##..##..
####..####
####..####
..##..##..
.########.
.#.####.#.
....##....""",
    "MenuCalendar_10x10": """
.#.....#..
##########
#........#
##########
#.#.#.#.##
#........#
#.#.#.#.##
#........#
#.#.#....#
##########""",
    "MenuTrophy_10x10": """
##########
##......##
##......##
.#......#.
..#....#..
...####...
....##....
....##....
..######..
..######..""",
    "StarOn_9x9": """
....#....
...###...
...###...
#########
.#######.
..#####..
..##.##..
.##...##.
.#.....#.""",
    "StarOff_9x9": """
....#....
...#.#...
...#.#...
####.####
.#.....#.
..#...#..
..#.#.#..
.#.#.#.#.
.#.....#.""",
    "MenuRead_10x10": """
......#...
.......#..
#####.#.#.
#...#..#.#
#.#.#.#.#.
#...#.#.#.
#####..#.#
......#.#.
.......#..
......#...""",
    "MenuCards_10x10": """
...#######
...#.....#
.#######.#
.#.....#.#
#######..#
#.....#..#
#.##..#.##
#.....#...
#######...
..........""",
    "MenuImport_10x10": """
....##....
....##....
....##....
..######..
...####...
#...##...#
#........#
#........#
##########
..........""",
    "MenuAbout_10x10": """
..######..
.#......#.
#...##...#
#........#
#...##...#
#...##...#
#...##...#
#...##...#
.#......#.
..######..""",
    "MenuHistory_10x10": """
..######..
.#......#.
#....#...#
#....#...#
#....#...#
#....####.
#........#
#........#
.#......#.
..######..""",
    "MenuStats_10x10": """
.......##.
.......##.
....##.##.
....##.##.
.##.##.##.
.##.##.##.
.##.##.##.
.##.##.##.
##########
..........""",
    "MenuCsv_10x10": """
#######...
#.....##..
#.###.#.#.
#.....####
#.#.#.#.##
#........#
#.#.#.#.##
#........#
#.#.#.#.##
##########""",
    "MenuRename_10x10": """
.......##.
......#..#
.....#..#.
....#..#..
...#..#...
..#..#....
.#..#.....
#..#......
###.......
..........""",
    "MenuDelete_10x10": """
...####...
##########
..........
.########.
.#.#.#.#..
.#.#.#.#..
.#.#.#.#..
.#.#.#.#..
.#######..
..........""",
    "Check_15x15": """
...............
.............##
............###
...........###.
..........###..
.........###...
##......###....
###....###.....
.###..###......
..######.......
...####........
....##.........
...............
...............
...............""",
}


def save(name, im):
    im.save(os.path.join(OUT, name + ".png"))


for name, art in ICONS.items():
    rows = art.strip("\n").split("\n")
    w, h = len(rows[0]), len(rows)
    assert all(len(r) == w for r in rows), name
    im = Image.new("RGBA", (w, h), (255, 255, 255, 0))
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == "#":
                im.putpixel((x, y), (0, 0, 0, 255))
    save(name, im)

# Shinkansen side view for the splash, 64x22
W, H = 64, 22
im = Image.new("1", (W, H), 1)
d = ImageDraw.Draw(im)
# body outline: flat back on the left, long nose on the right
body = [(0, 4), (34, 4), (46, 6), (56, 10), (62, 15), (63, 17), (0, 17)]
d.polygon(body, outline=0, fill=1)
for x in range(4, 34, 7):  # windows
    d.rectangle([x, 7, x + 4, 9], fill=0)
d.polygon([(40, 7), (47, 8), (52, 11), (41, 11)], fill=0)  # cockpit
d.line([(1, 13), (60, 13)], fill=0)  # stripe
d.line([(1, 14), (61, 14)], fill=0)
for x in (6, 16, 38, 48):  # bogies
    d.ellipse([x, 16, x + 4, 20], outline=0, fill=1)
d.line([(0, 21), (63, 21)], fill=0)  # rail
rgba = Image.new("RGBA", (W, H), (255, 255, 255, 0))
for y in range(H):
    for x in range(W):
        if im.getpixel((x, y)) == 0:
            rgba.putpixel((x, y), (0, 0, 0, 255))
save("Shinkansen_64x22", rgba)

# 駅ログ from the app's own 12px glyph file
data = open(os.path.join(ROOT, "files", "jp12.bin"), "rb").read()
n = struct.unpack_from("<H", data, 4)[0]
codes = list(struct.unpack_from(f"<{n}H", data, 6))
base = 6 + 2 * n
text = "駅ログ"
ws = [12 for _ in text]
im = Image.new("RGBA", (sum(ws), 12), (255, 255, 255, 0))
x0 = 0
for ch in text:
    g = data[base + 24 * codes.index(ord(ch)) :][:24]
    for y in range(12):
        row = g[2 * y] | (g[2 * y + 1] << 8)
        for x in range(12):
            if row >> x & 1:
                im.putpixel((x0 + x, y), (0, 0, 0, 255))
    x0 += 12
save("EkiLogJa_36x12", im)
print("ok")
