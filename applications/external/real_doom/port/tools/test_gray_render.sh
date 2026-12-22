#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# The display's subframes by thresholds on a PC, both frame layouts
# (test_gray_render.c). Linux/WSL, any gcc.
set -e
cd "$(dirname "$0")"
OUT=$(mktemp -d)
gcc -O2 -DRENDER_TU -DNAME=8 -c test_gray_render.c -o $OUT/r8.o
gcc -O2 -DRENDER_TU -DNAME=4 -DFZ_FRAME4 -c test_gray_render.c -o $OUT/r4.o
gcc -O2 test_gray_render.c $OUT/r8.o $OUT/r4.o -o $OUT/test_gray_render
$OUT/test_gray_render
