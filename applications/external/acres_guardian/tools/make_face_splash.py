#!/usr/bin/env python3
"""Turn a photo into the 1-bit 56x64 splash picture for ACRES Guardian.

Usage:
  python3 tools/make_face_splash.py photo.jpg
  python3 tools/make_face_splash.py photo.jpg --box LEFT TOP RIGHT BOTTOM
  python3 tools/make_face_splash.py photo.jpg --dither      (dotted shading)
  python3 tools/make_face_splash.py photo.jpg --level 140   (more black)

It writes images/face_56x64.png (used by the app) and
images-preview/face_preview.png (4x size in Flipper colors, to check it).
Then turn the picture on in ag_config.h (#define AG_FACE_SPLASH) and build.
Needs Pillow: python3 -m pip install pillow
"""
import argparse
import os
from PIL import Image, ImageEnhance, ImageOps

W, H = 56, 64
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("photo")
    ap.add_argument("--box", nargs=4, type=int, help="crop box in the photo, in pixels")
    ap.add_argument(
        "--dither",
        action="store_true",
        help="dotted shading instead of clean black and white",
    )
    ap.add_argument(
        "--level",
        type=int,
        default=125,
        help="0-255: higher makes more of the picture black",
    )
    a = ap.parse_args()

    im = ImageOps.exif_transpose(Image.open(a.photo)).convert("L")
    if a.box:
        im = im.crop(tuple(a.box))
    # crop the middle to the splash shape, keeping the top (head and hand)
    want = W / H
    w, h = im.size
    if w / h > want:
        nw = int(h * want)
        x = (w - nw) // 2
        im = im.crop((x, 0, x + nw, h))
    else:
        nh = int(w / want)
        im = im.crop((0, 0, w, nh))
    im = ImageOps.equalize(im)
    im = im.resize((W, H), Image.LANCZOS)
    im = ImageEnhance.Sharpness(im).enhance(2.5)
    if a.dither:
        out = im.convert("1", dither=Image.FLOYDSTEINBERG)
    else:
        out = im.point(lambda p: 255 if p > a.level else 0).convert(
            "1", dither=Image.NONE
        )

    dst = os.path.join(HERE, "images", "face_56x64.png")
    out.save(dst)
    os.makedirs(os.path.join(HERE, "images-preview"), exist_ok=True)
    # Flipper screen colors: black pixels on orange
    prev = out.convert("L").point(lambda p: 0 if p < 128 else 255)
    orange = Image.new("RGB", (W, H), (255, 130, 0))
    black = Image.new("RGB", (W, H), (0, 0, 0))
    prev = Image.composite(orange, black, prev).resize((W * 4, H * 4), Image.NEAREST)
    prev.save(os.path.join(HERE, "images-preview", "face_preview.png"))
    print("wrote", dst)


if __name__ == "__main__":
    main()
