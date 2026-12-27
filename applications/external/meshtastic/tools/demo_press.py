#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Presses one of the emulated Flipper's buttons and waits for the screen to answer,
for tools/demo.sh.

    demo_press.py FLIPPEREMU DEVICE KEY [HOLD_MS] [TIMEOUT_S]

Exits 0 once the LCD shows something new, or 3 when it has not changed in TIMEOUT_S
(default 4): a press that changes nothing, or an app that has stopped answering.

A script that only sleeps between presses drifts: when the app takes a few seconds over
one screen, the presses made meanwhile land somewhere else, or are lost. Waiting for the
screen keeps every press on the screen it was meant for. A screen that animates (Chirpy)
counts as answering at once, so such a screen gets no wait.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops

LCD = (0, 0, 544, 290)  # the LCD in a `flipperemu shot`, without the LED below it


def main(
    flipperemu: str, device: str, key: str, hold: str = "120", timeout: str = "4"
) -> int:
    with tempfile.TemporaryDirectory() as tmp:
        png = os.path.join(tmp, "s.png")

        def lcd() -> Image.Image | None:
            r = subprocess.run(
                [flipperemu, "-d", device, "shot", png], capture_output=True
            )
            if r.returncode != 0:
                return None
            return Image.open(png).convert("RGB").crop(LCD)

        before = lcd()
        subprocess.run(
            [flipperemu, "-d", device, "press", "--hold", hold, key],
            check=True,
            capture_output=True,
        )
        deadline = time.time() + float(timeout)
        while time.time() < deadline:
            now = lcd()
            if before is None or (
                now is not None and ImageChops.difference(before, now).getbbox()
            ):
                return 0
    return 3


if __name__ == "__main__":
    if not 4 <= len(sys.argv) <= 6:
        sys.exit(__doc__)
    sys.exit(main(*sys.argv[1:]))
