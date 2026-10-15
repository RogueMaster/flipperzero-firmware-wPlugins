#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# SD reads in play per frame on the heavy maps, for the simulator in $1 (a
# port/sim directory), real-time clock, maps in parallel.
SIM=${1:-.}
MAPS=${MAPS:-"2 3 6 9"}
for m in $MAPS; do
    k=0
    for I in "U:30 R:10 U:30 A:3 .:5 L:12 U:20" "U:60 L:20 U:40 S:10 R:25 U:50 A:2 D:20"; do
        k=$((k+1))
        (cd $SIM && FZ_SD_SKIP=100 FZ_ZONE_KB=80 FZ_FRAMES=${FRAMES:-1200} FZ_INPUT="$I" ./fzsim -nosound -warp $m > /tmp/sdc_${m}_${k}.txt 2>&1) &
    done
done
wait
for m in $MAPS; do
    printf "E1M%s:" $m
    for k in 1 2; do
        v=$(grep -oE "[0-9.]+ reads/frame, [0-9.]+ ms/frame" /tmp/sdc_${m}_${k}.txt | tail -1)
        printf "  [%s]" "${v:-ERR}"
    done
    echo
done
