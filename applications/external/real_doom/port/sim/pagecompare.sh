#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# Pager misses per frame on the heavy maps for a page size (the same memory):
#   bash pagecompare.sh 512 16   /   bash pagecompare.sh 1024 8
cd "$(dirname "$0")"
EXTRA="-URANGECHECK -DPG_PAGE_SIZE=$1 -DPG_SLOTS=$2" ./build.sh >/dev/null || exit 1
MAPS=${MAPS:-"1 2 3 4 5 6 7 8 9"}
for m in $MAPS; do
    k=0
    for I in "U:30 R:10 U:30 A:3 .:5 L:12 U:20" "U:60 L:20 U:40 S:10 R:25 U:50 A:2 D:20"; do
        k=$((k+1))
        (FZ_ZONE_KB=80 FZ_FRAMES=${FRAMES:-1200} FZ_INPUT="$I" ./fzsim -nosound -warp $m > /tmp/pc_${m}_${k}.txt 2>&1) &
    done
done
wait
printf "page %4s B:" $1
for m in $MAPS; do
    for k in 1 2; do
        v=$(grep -oE "[0-9.]+ misses/frame" /tmp/pc_${m}_${k}.txt | cut -d" " -f1)
        printf " %5s" ${v:-ERR}
    done
    printf " |"
done
echo
