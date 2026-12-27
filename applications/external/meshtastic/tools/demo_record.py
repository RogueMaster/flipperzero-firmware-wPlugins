#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Records the emulated Flipper's screen into a captioned GIF, for tools/demo.sh.

    demo_record.py FLIPPEREMU DEVICE OUT.gif CAPTION_FILE STOP_FILE

Takes a screenshot (`flipperemu shot`: the LCD, its frame and the LED) as often as it
can, about five a second, until STOP_FILE exists. Under each one goes the line in
CAPTION_FILE at that moment. Frames that did not change are merged, and each is shown
for as long as it really was on the screen, so the GIF plays in real time.

`flipperemu record` makes a GIF too, but cannot while a window has the front panel, and
has no captions; shots work either way. Needs Pillow (FlipperZeroEmu's venv has it).
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops, ImageDraw, ImageFont

BAR = 56  # caption bar height, pixels
BAR_BG, BAR_FG = (24, 24, 24), (245, 245, 245)
LCD_BOX = (
    16,
    16,
    528,
    272,
)  # the pixels in a `flipperemu shot`: left, top, right, bottom
LIT, CASE = (255, 140, 26), (24, 24, 24)  # an unlit LCD pixel; the case round it
PAD = 12  # the lit margin round the pixels: 3 LCD pixels at 4x
FONTS = (
    "/System/Library/Fonts/Helvetica.ttc",
    "/System/Library/Fonts/SFNS.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
)


def font(size: int) -> ImageFont.ImageFont:
    for path in FONTS:
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def padded(shot: Image.Image) -> Image.Image:
    """The shot with a lit margin round the pixels, as the glass of a real Flipper has.

    `flipperemu shot` draws the 128x64 LCD at 4x (LCD_BOX) inside a 2-pixel black
    outline, against the grey case, with the LED below; the pixels touch the outline.
    """
    w, h = shot.size
    x0, y0, x1, y1 = LCD_BOX
    out = Image.new("RGB", (w + 2 * PAD, h + 2 * PAD), CASE)
    # the outline and everything under it (the LED), moved down and across by PAD
    out.paste(shot.crop((0, y1 + 2, w, h)), (PAD, y1 + 2 + 2 * PAD))
    d = ImageDraw.Draw(out)
    d.rectangle((x0 - 2, y0 - 2, x1 + 2 * PAD + 1, y1 + 2 * PAD + 1), fill=(0, 0, 0))
    d.rectangle((x0, y0, x1 + 2 * PAD - 1, y1 + 2 * PAD - 1), fill=LIT)
    out.paste(shot.crop(LCD_BOX), (x0 + PAD, y0 + PAD))
    return out


def captioned(shot: Image.Image, text: str, face: ImageFont.ImageFont) -> Image.Image:
    shot = padded(shot)
    w, h = shot.size
    out = Image.new("RGB", (w, h + BAR), BAR_BG)
    out.paste(shot, (0, 0))
    if text:
        d = ImageDraw.Draw(out)
        box = d.textbbox((0, 0), text, font=face)
        size = getattr(face, "size", 0)
        while box[2] - box[0] > w - 16 and size > 12:  # a long caption: smaller, to fit
            size -= 1
            face = font(size)
            box = d.textbbox((0, 0), text, font=face)
        d.text(
            ((w - (box[2] - box[0])) // 2, h + (BAR - (box[3] - box[1])) // 2 - box[1]),
            text,
            font=face,
            fill=BAR_FG,
        )
    return out


def main(
    flipperemu: str, device: str, out: str, caption_file: str, stop_file: str
) -> int:
    face = font(22)
    frames: list[Image.Image] = []
    times: list[float] = []
    with tempfile.TemporaryDirectory() as tmp:
        png = os.path.join(tmp, "shot.png")
        while not os.path.exists(stop_file):
            t = time.time()
            r = subprocess.run(
                [flipperemu, "-d", device, "shot", png], capture_output=True
            )
            if r.returncode != 0 or not os.path.exists(png):
                time.sleep(0.2)
                continue
            try:
                caption = open(caption_file, encoding="utf-8").read().strip()
            except OSError:
                caption = ""
            frame = captioned(Image.open(png).convert("RGB"), caption, face)
            os.remove(png)
            if frames and ImageChops.difference(frames[-1], frame).getbbox() is None:
                continue  # unchanged: the previous frame just stays up longer
            frames.append(frame)
            times.append(t)
    if not frames:
        print("demo_record: no frames", file=sys.stderr)
        return 1
    times.append(time.time())
    # GIF delays are in 10 ms units; at least 20 ms, as browsers slow anything shorter
    durations = [
        max(20, round((b - a) * 1000 / 10) * 10) for a, b in zip(times, times[1:])
    ]
    durations[-1] = max(durations[-1], 2000)  # hold the last frame before it loops
    palette = [f.quantize(colors=32, method=Image.Quantize.MEDIANCUT) for f in frames]
    palette[0].save(
        out,
        save_all=True,
        append_images=palette[1:],
        duration=durations,
        loop=0,
        optimize=True,
        disposal=1,
    )
    total = sum(durations) / 1000
    print(f"demo_record: {out}: {len(frames)} frames, {total:.0f} s", file=sys.stderr)
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    sys.exit(main(*sys.argv[1:]))
