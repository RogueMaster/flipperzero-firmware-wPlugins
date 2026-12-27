#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Chirpy's animations as an animated GIF, put together the way the app does
(mt_view_chirpy.c): the parts from images/, the keyframes from gen_chirpy.py.

    tools/preview_chirpy.py out.gif

Needs Pillow and numpy.
"""
import re
import sys
from pathlib import Path

from gen_chirpy import mt_keyframes
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent


def parts():
    hdr = (ROOT / "src" / "mt_chirpy_parts.h").read_text()
    k = {m[1]: int(m[2]) for m in re.finditer(r"#define MT_CHIRPY_(\w+) (-?\d+)", hdr)}
    img = {}
    for p in (ROOT / "images").glob("chirpy_*.png"):
        name = re.sub(r"_\d+x\d+$", "", p.stem)
        img[name] = Image.open(p).convert("1")
    return k, img


def frame(k, img, f, scale=4):
    faces = {
        "stand": "chirpy_body",
        "blink": "chirpy_body_blink",
        "happy": "chirpy_body_happy",
        "down": "chirpy_body_down",
        "left": "chirpy_body_left",
        "right": "chirpy_body_right",
    }
    im = Image.new("1", (52, 64), 1)
    d = ImageDraw.Draw(im)
    x0, y0 = 5, 5
    by = f["body"]

    def paste(name, x, y):
        src = img[name]
        mask = Image.eval(src, lambda v: 255 - v).convert("1")
        im.paste(0, (x0 + x, y0 + y), mask)

    paste(
        "chirpy_antenna",
        k["ANTENNA_X"] + f["ant"][0],
        k["ANTENNA_Y"] + f["ant"][1] + by,
    )
    paste(faces[f["face"]], k["BODY_X"], k["BODY_Y"] + by)
    paste(
        "chirpy_hand_left",
        k["HAND_LEFT_X"] + f["lh"][0],
        k["HAND_LEFT_Y"] + f["lh"][1] + by,
    )
    paste(
        "chirpy_hand_right",
        k["HAND_RIGHT_X"] + f["rh"][0],
        k["HAND_RIGHT_Y"] + f["rh"][1] + by,
    )
    hip_y = k["BODY_BOTTOM"] + 1 + by
    for side, hip, foot, toe in (
        ("l", k["HIP_LEFT"], f["lf"], k["FOOT_LEFT_X"]),
        ("r", k["HIP_RIGHT"], f["rf"], k["FOOT_RIGHT_X"]),
    ):
        fx, fy = hip + foot[0], k["FEET_Y"] + foot[1]
        for dx in (0, 1):
            d.line((x0 + hip + dx, y0 + hip_y, x0 + fx + dx, y0 + fy), fill=0)
        a, b = (toe + foot[0], fx + 1) if side == "l" else (fx, toe + foot[0])
        d.line((x0 + a, y0 + fy, x0 + b, y0 + fy), fill=0)
    return (
        im.convert("L")
        .point(lambda v: 50 if v == 0 else 205)
        .resize((52 * scale, 64 * scale), Image.NEAREST)
    )


def main() -> int:
    k, img = parts()
    anims = mt_keyframes()
    names = list(anims)
    n = max(len(v) for v in anims.values())
    total = 2 * n
    frames = []
    for t in range(total):
        tiles = [frame(k, img, anims[name][t % len(anims[name])]) for name in names]
        w, h = tiles[0].size
        sheet = Image.new("L", ((w + 8) * len(tiles), h + 20), 235)
        d = ImageDraw.Draw(sheet)
        for i, (name, tile) in enumerate(zip(names, tiles)):
            sheet.paste(tile, (i * (w + 8), 20))
            d.text((i * (w + 8) + 4, 4), name, fill=0)
        frames.append(sheet.convert("P"))
    frames[0].save(
        sys.argv[1], save_all=True, append_images=frames[1:], duration=200, loop=0
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
