#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# The demos' frames, hashed, for a before and after (a change that should
# not touch the game logic):  bash democheck.sh out_dir
cd "$(dirname "$0")"
OUT=${1:?out dir}
mkdir -p "$OUT"
for z in 66 80; do
    for d in 1 2 3; do
        (FZ_ZONE_KB=$z FZ_DUMP="$OUT/d${d}z$z.raw" ./fzsim -nosound -timedemo demo$d > "$OUT/d${d}z$z.txt" 2>&1
         python3 - "$OUT/d${d}z$z.raw" > "$OUT/d${d}z$z.md5" <<'PY'
import hashlib, sys
data = open(sys.argv[1], 'rb').read()
F = 128 * 64
for i in range(0, len(data), F):
    print(i // F, hashlib.md5(data[i:i + F]).hexdigest())
PY
         rm -f "$OUT/d${d}z$z.raw") &
    done
done
wait
grep -h Timed "$OUT"/*.txt
