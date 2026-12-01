#!/bin/sh
# Builds the promo video: narration -> timeline -> frames -> sound -> mp4, plus the README poster.
#   art/video/make.sh            everything (skips the narration if build/durations.json exists)
#   VOICE=1 art/video/make.sh    re-synthesize the narration too
# Needs: node (22+, for the built-in WebSocket), ffmpeg, a chrome-headless-shell (Playwright's
# cache, or CHROME=...), and Python with numpy + kokoro-onnx for the narration and sound (PY=...).
set -e
cd "$(dirname "$0")"
PY=${PY:-python3}  # needs numpy, and kokoro-onnx for the narration (KOKORO_MODELS=...)
OUT=${OUT:-../../docs/media}
mkdir -p build "$OUT"
if [ -n "$VOICE" ] || [ ! -f build/durations.json ]; then "$PY" narration.py; fi
python3 timeline.py
node render.mjs video build/video.mp4
"$PY" audio.py
ffmpeg -hide_banner -loglevel error -y -i build/video.mp4 -i build/mix.wav \
  -af loudnorm=I=-16:TP=-1.5:LRA=11 -ar 48000 -c:v copy -c:a aac -b:a 160k -shortest \
  -movflags +faststart "$OUT/flipper-dstar-hotspot.mp4"
# Poster for the README: the title frame (between captions) with a play badge.
node render.mjs stills 4.0 build/poster >/dev/null
magick build/poster-4.00.png -resize 1280x720 \
  \( -size 120x120 xc:none -fill '#000000b0' -draw 'circle 60,60 60,0' \
     -fill white -draw 'polygon 47,34 47,86 90,60' \) -gravity center -geometry +0+272 -composite \
  "$OUT/promo-poster.png"
ls -la "$OUT"
