#!/bin/sh
# tools/preview.sh OUT_DIR [film frames]: draws every kind of screen as PNGs, and contact sheets of twelve.
# Needs catalog/uihost (gitignored): the Flipper's canvas and fonts, built for the Mac.
[ -n "$1" ] || { echo "usage: tools/preview.sh OUT_DIR [film frames]"; exit 1; }
cd "$(dirname "$0")/.." && mkdir -p "$1/film" || exit 1
cc -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Icatalog/uihost tools/preview.c galaxy.c flight.c traffic.c screens.c view.c ui.c \
    catalog/uihost/u8g2.a -lm -o "$1/preview" && "$1/preview" "$1" $2 && python3 tools/png.py "$1"
