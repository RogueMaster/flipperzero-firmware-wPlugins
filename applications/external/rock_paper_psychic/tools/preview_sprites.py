"""Render the sprites in a header to a PNG: preview_sprites.py sprites.h out.png"""

# Every `static const char* NAME[] = {...};` sprite in a header to one PNG.
import re, sys
from PIL import Image, ImageDraw

src = open(sys.argv[1]).read()
sprites = re.findall(r"static const char\*\s+(\w+)\[\]\s*=\s*\{(.*?)\};", src, re.S)
S = 8
imgs = []
for name, body in sprites:
    rows = re.findall(r'"([^"]*)"', body)
    w = max(len(r) for r in rows)
    h = len(rows)
    im = Image.new("RGB", (w * S + 2, h * S + 14), (255, 160, 60))
    d = ImageDraw.Draw(im)
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == "#":
                d.rectangle(
                    [x * S + 1, y * S + 13, x * S + S, y * S + S + 12], fill=(0, 0, 0)
                )
    d.text((2, 0), f"{name} {w}x{h}", fill=(0, 0, 0))
    imgs.append(im)
W = sum(i.width for i in imgs) + 10 * len(imgs)
H = max(i.height for i in imgs)
out = Image.new("RGB", (W, H), (255, 255, 255))
x = 0
for i in imgs:
    out.paste(i, (x, 0))
    x += i.width + 10
out.save(sys.argv[2])
