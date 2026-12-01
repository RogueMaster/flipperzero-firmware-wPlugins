#!/bin/sh
# Strict two-colour Flipper look: exactly black and the catalog orange (254,138,44).
# Grey levels are stretched so the art's orange reads as full orange, then the image is
# halved, Floyd-Steinberg dithered to 1 bit and doubled with nearest-neighbour (2x2 LCD pixels).
#   twotone.sh IN.png OUT.png [threshold]   (third arg: plain threshold, no dither)
set -e
IN=$1; OUT=$2; MODE=${3:-dither}
W=$(magick identify -format %w "$IN"); H=$(magick identify -format %h "$IN")
if [ "$MODE" = threshold ]; then
  magick "$IN" -colorspace gray -level 4%,62% -threshold 50% +level-colors black,'#FE8A2C' "$OUT"
else
  magick "$IN" -colorspace gray -level 4%,62% -filter box -resize $((W/2))x$((H/2))! \
    -dither FloydSteinberg -colors 2 -threshold 50% -sample ${W}x${H}! +level-colors black,'#FE8A2C' "$OUT"
fi
N=$(magick "$OUT" -format %k info:)
[ "$N" = 2 ] || { echo "$OUT has $N colours, not 2" >&2; exit 1; }
