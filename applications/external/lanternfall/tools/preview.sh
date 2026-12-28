#!/bin/sh
# tools/preview.sh OUT_DIR [seed]: draws every kind of screen as PNGs, and contact1.png and so on with twelve to a sheet.
cd "$(dirname "$0")/.." && mkdir -p "$1" && rm -f "$1"/*.fb "$1"/*.png || exit 1
src="tools/preview.c game.c world.c idle.c tale.c menu.c render.c"
if [ -d catalog/uihost ]; then
    [ -f catalog/uihost/u8g2.a ] || (cd catalog/uihost && cc -w -O1 -c ./*.c && ar rcs u8g2.a ./*.o && rm -f ./*.o)
    src="-DUIHOST -Icatalog/uihost $src ui.c catalog/uihost/u8g2.a"
fi
cc -O2 -I. $src -o "$1/preview" && "$1/preview" "$1" $2 && python3 tools/png.py "$1"
