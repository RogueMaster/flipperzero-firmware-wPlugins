#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds the app, and FZDOOM.WAD from your own copy of Doom if it is there.
#
#   wad/doom1.wad     the shareware (or registered) Doom 1.9 IWAD (optional)
#
# Needs: a C compiler, Python 3 with pyelftools, ufbt (pip install ufbt) with
# its ARM toolchain. The app holds none of id's data: the WAD converter
# (port/conv) makes FZDOOM.WAD from the IWAD, the same code the app will run
# on the Flipper. The music (port/tools/mkmusic.py, libADLMIDI) is separate.
#
# Output:
#   port/flipper/fap/dist/real_doom_full.fap  -> /ext/apps/Games/
#   wad/FZDOOM.WAD                          -> /ext/apps_data/flipper_doom/
set -e
cd "$(dirname "$0")"

echo "== the engine image (runs from the internal flash)"
bash port/flipper/build_blob.sh
mkdir -p port/flipper/fap/files
cp port/flipper/out/engine.bin port/flipper/fap/files/engine.bin

echo "== the app"
(cd port/flipper/fap && python -m ufbt)
ls -l port/flipper/fap/dist/real_doom_full.fap

if [ -f wad/doom1.wad ]; then
    echo "== FZDOOM.WAD from wad/doom1.wad"
    mkdir -p port/conv/out
    cc -O2 -std=c99 -ffp-contract=off -o port/conv/out/fzconv port/conv/host/main.c port/conv/conv_*.c
    port/conv/out/fzconv wad/doom1.wad wad/FZDOOM.WAD
    ls -l wad/FZDOOM.WAD
fi
