#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Chirpy for the Flipper's screen, from the Meshtastic design repository's own file.

Chirpy is Meshtastic's mascot and a trademark; the artwork lives in
https://github.com/meshtastic/design (chirpy/chirpy.png). Nothing is redrawn here: the
picture is scaled to 58 pixels, nearly the height of the screen, and mapped to 1 bit:

  - outside the body (antenna, hands), dark ink stays black. Thin strokes would vanish in a
    plain downscale, so where there is little ink around a pixel a small share of it is
    enough; inside filled areas it takes most of the pixel;
  - the body is built from its shapes rather than left to the thresholds, which leave odd
    solid and blank patches in it: a one-pixel outline, a clean checkerboard inside (the
    Flipper's way of saying "gray" for the green), the face as a solid screen with the eyes
    clear, the dot as 2x2, and the Meshtastic logo solid on the checkerboard, in three-pixel
    strokes (the same pixel-fitted mark as the app's header, gen_logo.py's hinted_mark);
  - the legs are solid and two pixels wide from the body to the feet.

    tools/gen_chirpy.py <design>/chirpy/chirpy.png images/chirpy_42x58.png

A smaller Chirpy, whole and in one picture (the home screen's, beside its text), at a
height of N pixels; no parts and no header:

    tools/gen_chirpy.py --height 48 --shorten 0,2 <design>/chirpy/chirpy.png images/chirpy_small.png

--shorten A,L takes A rows out of his antenna's stalk (the tip and the row on his head
stay) and L out of his legs, so he fits above the home screen's last line.

Needs Pillow and numpy. The animation is the app's (mt_view_chirpy.c): it moves this one
picture and draws radio waves beside it; it has no other frames.
"""
import pathlib
import sys

import numpy as np
from gen_logo import hinted_mark
from PIL import Image

HEIGHT = 58
OVERSAMPLE = 12
THIN, SOLID, DENSE = (
    0.07,
    0.5,
    0.30,
)  # ink share for a stroke / inside a fill; what a fill is


def mt_keyframes() -> dict:
    """Chirpy's animations, a frame each 200 ms: what moves where, from where it stands."""

    def f(face="stand", body=0, lh=(0, 0), rh=(0, 0), lf=(0, 0), rf=(0, 0), ant=(0, 0)):
        return {
            "face": face,
            "body": body,
            "lh": lh,
            "rh": rh,
            "lf": lf,
            "rf": rf,
            "ant": ant,
        }

    content = (
        # breathing, an antenna that sways
        [f(), f(), f(body=1), f(body=1, ant=(1, 0)), f(body=1), f()]
        + [f(face="blink")]
        +
        # a wave: the right hand up, side to side, and down
        [
            f(rh=(1, -4)),
            f(rh=(1, -9)),
            f(rh=(3, -10)),
            f(rh=(0, -10)),
            f(rh=(3, -10)),
            f(rh=(0, -10)),
            f(rh=(1, -6)),
            f(),
        ]
        +
        # tapping a foot
        [f(rf=(1, -2)), f(), f(rf=(1, -2)), f(), f(rf=(1, -2)), f()]
        +
        # looking about
        [
            f(face="left", ant=(-1, 0)),
            f(face="left", ant=(-1, 0)),
            f(face="left"),
            f(),
            f(face="right", ant=(1, 0)),
            f(face="right", ant=(1, 0)),
            f(face="right"),
            f(),
            f(face="blink"),
            f(),
        ]
    )
    excited = (
        # a happy hop with both arms up, then a little wiggle, at an easy pace
        [
            f(face="happy", body=1, lf=(0, 0), rf=(0, 0)),
            f(face="happy", body=-3, lh=(-1, -8), rh=(1, -9), lf=(1, -3), rf=(-1, -3)),
            f(
                face="happy",
                body=-4,
                lh=(-1, -10),
                rh=(1, -11),
                lf=(1, -4),
                rf=(-1, -4),
                ant=(0, -1),
            ),
            f(face="happy", body=-3, lh=(-1, -8), rh=(1, -9), lf=(1, -3), rf=(-1, -3)),
            f(face="happy", body=1),
            f(face="happy"),
        ]
        + [
            f(face="happy", lh=(0, -6), rh=(0, -7), ant=(-1, 0)),
            f(face="happy", lh=(1, -7), rh=(-1, -6), ant=(1, 0)),
            f(face="happy", lh=(0, -6), rh=(0, -7), ant=(-1, 0)),
            f(face="happy", lh=(1, -7), rh=(-1, -6), ant=(1, 0)),
            f(face="happy"),
            f(face="blink"),
            f(face="happy"),
            f(face="happy"),
        ]
    )
    asleep = []
    for breath in (
        3,
        3,
        3,
        4,
        4,
        4,
        4,
        3,
    ):  # slumped, breathing slowly, arms hanging, antenna drooping
        asleep.append(
            f(
                face="blink",
                body=breath,
                lh=(1, 5 + breath // 4),
                rh=(-1, 4 + breath // 4),
                ant=(2, 2),
            )
        )
    sulking = (
        # head down, arms hanging, scuffing a foot at the ground
        [
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4), rf=(2, -1)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4), rf=(3, 0)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4), rf=(2, -1)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4), rf=(3, 0)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="blink", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
            f(face="down", body=1, lh=(1, 5), rh=(-1, 4)),
        ]
    )
    walking = []  # on the air: walking in place, arms swinging against the legs
    for step in range(8):
        k = (-1, 0, 1, 0, -1, 0, 1, 0)[step]
        walking.append(
            f(
                body=0 if step % 2 else -1,
                lh=(0, 3 * k),
                rh=(0, -3 * k),
                lf=(0, -3) if k < 0 else (0, 0),
                rf=(0, -3) if k > 0 else (0, 0),
                ant=(-k, 0),
            )
        )
    return {
        "content": content,
        "excited": excited,
        "asleep": asleep,
        "sulking": sulking,
        "walking": walking,
    }


def main() -> int:
    global HEIGHT
    small = len(sys.argv) >= 5 and sys.argv[1] == "--height"
    shorten = (0, 0)
    if small:
        HEIGHT = int(sys.argv[2])
        del sys.argv[1:3]
        if sys.argv[1] == "--shorten":
            shorten = tuple(int(n) for n in sys.argv[2].split(","))
            del sys.argv[1:3]
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    Image.MAX_IMAGE_PIXELS = None  # the source is a large print file
    src = Image.open(sys.argv[1]).convert("RGBA")
    src = src.crop(src.split()[-1].point(lambda v: 255 if v > 16 else 0).getbbox())
    h, w = HEIGHT, round(src.width * HEIGHT / src.height)
    k = OVERSAMPLE
    a = np.asarray(src.resize((w * k, h * k), Image.BOX)).astype(float)
    r, g, b, alpha = a[..., 0], a[..., 1], a[..., 2], a[..., 3] / 255
    opaque = alpha > 0.5
    dark = (((r + g + b) / 3 < 110) & opaque).astype(float)
    green = ((g > 180) & (r < 170) & opaque).astype(float)

    def share(mask):  # of each output pixel
        return mask.reshape(h, k, w, k).mean(axis=(1, 3))

    ink, body = share(dark), share(green)
    padded = np.pad(ink, 2)
    around = (
        sum(padded[dy : dy + h, dx : dx + w] for dy in range(5) for dx in range(5)) / 25
    )

    black = ((around < DENSE) & (ink >= THIN)) | ((around >= DENSE) & (ink >= SOLID))
    yy, xx = np.mgrid[0:h, 0:w]
    black |= (body >= 0.5) & ((xx + yy) % 2 == 0)

    # The body is built from its shapes, not left to the thresholds (which leave odd solid
    # and blank patches in it): its outline, a clean checkerboard inside, the face as a
    # solid screen with the eyes clear, the dot, and the logo solid on the checkerboard.
    rows_b, cols_b = np.where(body >= 0.5)
    top, bottom = rows_b.min() - 1, rows_b.max() + 1  # the outline is a pixel out
    left, right = cols_b.min() - 1, cols_b.max() + 1
    inside = ink[top + 1 : bottom, left + 1 : right] >= 0.3
    width = right - left - 1
    face = [
        r + top + 1 for r in range(inside.shape[0]) if inside[r].sum() >= 0.6 * width
    ]
    face_cols = np.where(
        (ink[face[0] : face[-1] + 1, left + 1 : right] >= 0.5).mean(axis=0) >= 0.5
    )[0]
    face_left, face_right = face_cols.min() + left + 1, face_cols.max() + left + 1
    bright = ((r_ := a[..., 0].reshape(h, k, w, k).mean(axis=(1, 3))) > 200) & (
        a[..., 1].reshape(h, k, w, k).mean(axis=(1, 3)) > 200
    )

    for r in range(top, bottom + 1):
        for c in range(left, right + 1):
            if r in (top, bottom) or c in (left, right):
                black[r, c] = True  # the outline
            elif face[0] <= r <= face[-1] and face_left <= c <= face_right:
                black[r, c] = not bright[r, c]  # the screen, the eyes clear
            else:
                black[r, c] = (c + r) % 2 == 0
    # the dot: the ink in the body's top right, away from the face, as a 2x2
    dot = [
        (r, c)
        for r in range(top + 1, face[0])
        for c in range(face_right + 1, right)
        if ink[r, c] >= 0.5
    ]
    if dot:
        dr = round(sum(r for r, _ in dot) / len(dot))
        dc = round(sum(c for _, c in dot) / len(dot))
        for r in (dr - 1, dr):
            for c in (dc - 1, dc):
                if top < r < bottom and left < c < right:
                    black[r, c] = True

    # The logo, in the chest below the face, solid, the same mark as the header's.
    chest_top, chest_bottom = face[-1] + 2, bottom - 2
    # three-pixel strokes: two-pixel ones disappear into the checkerboard
    mark = hinted_mark(2 * round((chest_bottom - chest_top + 1) * 0.8 / 2), 3)
    mh, mw = len(mark), len(mark[0])
    y0 = chest_top + (chest_bottom - chest_top + 1 - mh) // 2
    x0 = left + 1 + (width - mw) // 2
    for dy in range(mh):
        for dx in range(mw):
            if mark[dy][dx]:
                black[y0 + dy, x0 + dx] = True

    # The legs, solid and two pixels wide from the body to the feet (the scaled art is one
    # pixel in places and two in others).
    feet = h - 1
    legs = {}
    for r in range(bottom + 1, feet):
        for c in np.where(black[r])[0]:
            legs.setdefault(c, 0)
            legs[c] += 1
    columns = sorted(c for c, n in legs.items() if n >= (feet - bottom - 1) // 3)
    groups = []
    for c in columns:
        if groups and c - groups[-1][-1] <= 2:
            groups[-1].append(c)
        else:
            groups.append([c])
    for r in range(bottom + 1, feet):
        black[r, :] = False
    for g in groups:
        c0 = round(sum(g) / len(g) - 0.5)
        for r in range(bottom + 1, feet + 1):
            black[r, c0] = black[r, c0 + 1] = True

    if small:  # the whole of him, named for his size as the Flipper's icons are
        cut_antenna, cut_legs = shorten
        drop = set(
            range(top - 1 - cut_antenna, top - 1)
        )  # the stalk just above his head
        drop |= set(range(bottom + 1, bottom + 1 + cut_legs))  # the legs' tops
        black = black[[r for r in range(h) if r not in drop]]
        h = black.shape[0]
        path = pathlib.Path(sys.argv[2])
        path = path.with_name(f"{path.stem}_{w}x{h}.png")
        Image.fromarray(np.where(black, 0, 255).astype(np.uint8)).convert("1").save(
            path
        )
        print(path)
        return 0

    # ---- poses: the same Chirpy with his eyes and hands moved, for the app's animation
    eyes = [
        (r, c)
        for r in range(face[0], face[-1] + 1)
        for c in range(face_left, face_right + 1)
        if not black[r, c]
    ]
    eye_top = min(r for r, _ in eyes)
    eye_bottom = max(r for r, _ in eyes)
    eye_cols = sorted({c for _, c in eyes})
    # the two eyes: runs of columns
    eye_runs = []
    for c in eye_cols:
        if eye_runs and c == eye_runs[-1][-1] + 1:
            eye_runs[-1].append(c)
        else:
            eye_runs.append([c])

    def with_eyes(img, style):
        out = img.copy()
        for r, c in eyes:
            out[r, c] = True  # the screen, eyes shut
        for run in eye_runs:
            c0, c1 = run[0], run[-1]
            mid = (c0 + c1) / 2
            if style == "shut":  # a line low in the eye
                for c in range(c0 - 1, c1 + 2):
                    out[eye_bottom - 1, c] = False
            elif (
                style == "happy"
            ):  # ^ ^: up from the eye's sides to a point, two pixels thick
                for c in range(c0 - 1, c1 + 2):
                    drop = round(abs(c - mid) * 1.4)
                    out[eye_top + 1 + drop, c] = False
                    out[eye_top + 2 + drop, c] = False
            elif style in ("left", "right"):  # looking aside: the eyes a pixel over
                d = -1 if style == "left" else 1
                for r in range(eye_top, eye_bottom + 1):
                    for c in run:
                        out[r, c + d] = False
            elif style == "down":  # looking down: the lower half
                for r in range((eye_top + eye_bottom) // 2 + 1, eye_bottom + 1):
                    for c in run:
                        out[r, c] = False
        return out

    def with_hand(img, side, dy, dx=0):
        # a hand and its arm: what is left (or right) of the body, above the legs
        out = img.copy()
        cols = range(0, left) if side == "left" else range(right + 1, w)
        part = np.zeros_like(img)
        for r in range(0, bottom + 1):
            for c in cols:
                if img[r, c]:
                    part[r, c] = True
                    out[r, c] = False
        for r, c in zip(*np.where(part)):
            r2, c2 = r + dy, c + dx
            if 0 <= r2 < h and 0 <= c2 < w and (c2 < left or c2 > right):
                out[r2, c2] = True
        return out

    # ---- parts, for the app's animation: the body with each face, the hands, the antenna;
    # the legs are lines the app draws, from the hips to the feet.
    hips = [round(sum(g) / len(g) - 0.5) for g in groups]  # each leg's left column
    out_dir = sys.argv[2].rsplit("/", 1)[0]

    def save(name, img):
        Image.fromarray(np.where(img, 0, 255).astype(np.uint8)).convert("1").save(
            f"{out_dir}/{name}_{img.shape[1]}x{img.shape[0]}.png"
        )

    body_box = black[top : bottom + 1, left : right + 1]
    for face_name, style in (
        ("", None),
        ("_blink", "shut"),
        ("_happy", "happy"),
        ("_down", "down"),
        ("_left", "left"),
        ("_right", "right"),
    ):
        img = black if style is None else with_eyes(black, style)
        save(f"chirpy_body{face_name}", img[top : bottom + 1, left : right + 1].copy())

    def part(cols, rows):
        r0, r1 = rows
        c0, c1 = cols
        sub = black[r0 : r1 + 1, c0 : c1 + 1].copy()
        rr, cc = np.where(sub)
        return sub[rr.min() : rr.max() + 1, cc.min() : cc.max() + 1], (
            r0 + rr.min(),
            c0 + cc.min(),
        )

    left_hand, left_at = part((0, left - 1), (0, bottom))
    right_hand, right_at = part((right + 1, w - 1), (0, bottom))
    antenna, antenna_at = part((left, right), (0, top - 1))
    save("chirpy_hand_left", left_hand)
    save("chirpy_hand_right", right_hand)
    save("chirpy_antenna", antenna)

    # where they go, as a header for the app
    hdr = pathlib.Path(sys.argv[2]).parent.parent / "src" / "mt_chirpy_parts.h"
    keyframes = mt_keyframes()
    lines = [
        "// Made by tools/gen_chirpy.py: where Chirpy's parts go, and his animations. Do not edit.",
        "// SPDX-License-Identifier: GPL-3.0-only",
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        f"#define MT_CHIRPY_BODY_X {left}",
        f"#define MT_CHIRPY_BODY_Y {top}",
        f"#define MT_CHIRPY_BODY_BOTTOM {bottom}",
        f"#define MT_CHIRPY_HAND_LEFT_X {left_at[1]}",
        f"#define MT_CHIRPY_HAND_LEFT_Y {left_at[0]}",
        f"#define MT_CHIRPY_HAND_RIGHT_X {right_at[1]}",
        f"#define MT_CHIRPY_HAND_RIGHT_Y {right_at[0]}",
        f"#define MT_CHIRPY_ANTENNA_X {antenna_at[1]}",
        f"#define MT_CHIRPY_ANTENNA_Y {antenna_at[0]}",
        f"#define MT_CHIRPY_HIP_LEFT {hips[0]}",
        f"#define MT_CHIRPY_HIP_RIGHT {hips[1]}",
        f"#define MT_CHIRPY_FEET_Y {feet}",
        f"#define MT_CHIRPY_FOOT_LEFT_X {min(np.where(black[feet, : hips[0] + 2])[0])}",
        f"#define MT_CHIRPY_FOOT_RIGHT_X {max(np.where(black[feet, hips[1] :])[0]) + hips[1]}",
        "",
        "// One frame: the face, and how far each part is from where it stands (pixels; up is",
        "// negative). A foot moves its leg's lower end; the hips go with the body.",
        "typedef struct {",
        "    uint8_t face; // MtChirpyFace",
        "    int8_t body_y;",
        "    int8_t left_hand_x, left_hand_y, right_hand_x, right_hand_y;",
        "    int8_t left_foot_x, left_foot_y, right_foot_x, right_foot_y;",
        "    int8_t antenna_x, antenna_y;",
        "} MtChirpyFrame;",
        "",
        "typedef enum {",
        "    MtChirpyFaceStand,",
        "    MtChirpyFaceBlink,",
        "    MtChirpyFaceHappy,",
        "    MtChirpyFaceDown,",
        "    MtChirpyFaceLeft,",
        "    MtChirpyFaceRight,",
        "    MtChirpyFaceCount,",
        "} MtChirpyFace;",
        "",
    ]
    faces = {"stand": 0, "blink": 1, "happy": 2, "down": 3, "left": 4, "right": 5}
    for name, frames in keyframes.items():
        lines.append(f"static const MtChirpyFrame mt_chirpy_{name}[] = {{")
        for f in frames:
            lines.append(
                "    {{{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}}},".format(
                    faces[f["face"]],
                    f["body"],
                    *f["lh"],
                    *f["rh"],
                    *f["lf"],
                    *f["rf"],
                    *f["ant"],
                )
            )
        lines.append("};")
        lines.append("")
    hdr.write_text("\n".join(lines))
    print(f"{hdr}: {', '.join(f'{k} {len(v)}' for k, v in keyframes.items())} frames")
    return 0


if __name__ == "__main__":
    sys.exit(main())
