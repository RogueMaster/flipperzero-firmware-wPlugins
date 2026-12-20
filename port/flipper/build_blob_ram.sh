#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the engine image for the RAM build: port/flipper/fap_ram/files/engine_ram.bin
# The engine as in build_blob.sh (globals through the GOT in r9), linked twice
# at two pairs of placeholder addresses (blob_ram.ld): mkblob_ram.py takes the
# words that differ as the ones the loader moves.
set -e
cd "$(dirname "$0")"
source ../defs.sh
# ufbt's ARM toolchain: toolchain/current on Windows, toolchain/<host> elsewhere
T=$(ls -d ~/.ufbt/toolchain/current/bin ~/.ufbt/toolchain/*/bin 2>/dev/null | head -1)
[ -n "$T" ] || { echo "no ufbt toolchain in ~/.ufbt/toolchain (run ufbt once)"; exit 1; }
OUT=out/ram
mkdir -p $OUT/obj fap_ram/files
CPU="-mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16"
# No PIC: unlike the flash image, every word with an address is moved by the
# loader (code included), so globals go by their address, not through a GOT
# in r9: no GOT, a load less a global, r9 free. (PIC="..." to try it again.)
PIC=${PIC-}
CFLAGS="$CPU $PIC -Os -flto -std=gnu11 -ffunction-sections -fdata-sections -fno-common -w -funsigned-char -ffreestanding -fno-builtin-printf -fno-builtin-malloc -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-exceptions $EXTRA_CFLAGS"
# EXTRA_DEFS: more -D for a try (they come last, so they win)
# PG_SLOTS=2: the page cache from the zone (E1M1 needs no more zone for it).
# The renderer's limits at the simulator's E1M1 peaks with room (drawsegs 32,
# openings 342, vissprites 7).
# FZ_FRAME4: the gray frame 4 bits a pixel (as the loader's, fap_ram/application.fam)
# FZ_LITE (engine/fz_lite.c): no menu, intermission, finale or cheats; their
# files are left out
DEFS=(-DFZ_RAM_BUILD -DFZ_FRAME4 -DFZ_LUM_RAM -DPG_SLOTS=2 -DMAXDRAWSEGS=40 -DMAXOPENINGS=480 -DMAXVISSPRITES=16 -DLINE_CACHE=32 -DFRAME_CACHE=16 -DMAX_SLOTS=64 -DFZ_LITE $EXTRA_DEFS)
LITE_OUT="m_menu.c|wi_stuff.c|wi_lib.c|f_finale.c|f_lib.c|m_cheat.c"
SRC="$(ls ../engine/*.c | grep -vE "/($LITE_OUT)$") ../platform/i_fz_video.c ../platform/fz_dither.c ../platform/fz_hud.c i_fz_flipper.c"
rm -f $OUT/obj/*.o
for f in $SRC; do
    $T/arm-none-eabi-gcc -c $CFLAGS "${DOOM_DEFS[@]}" "${DEFS[@]}" -I. -I../platform/compat -I../platform -I../engine $f -o $OUT/obj/$(basename $f .c).o
done
link() { # $1 name, $2 code origin, $3 RAM origin
    sed -e "s/CODE_ORIGIN/$2/" -e "s/RAM_ORIGIN/$3/" blob_ram.ld > $OUT/$1.ld
    # $PIC and $EXTRA_CFLAGS again, last: with -flto the code is made here
    # (-flto-partition=none: the whole engine as one unit, 0.25 KB less code)
    $T/arm-none-eabi-gcc $CPU $PIC -nostartfiles -nostdlib -static -flto -flto-partition=none -Os $EXTRA_CFLAGS -Wl,--gc-sections \
        -Wl,-T,$OUT/$1.ld -Wl,-Map,$OUT/$1.map $OUT/obj/*.o -lc -lgcc -o $OUT/$1.elf
    $T/arm-none-eabi-objcopy -O binary $OUT/$1.elf $OUT/$1.bin
}
# the code origin is FZ_RAM_IMAGE_CODE_LINK (fz_api.h); the second pair is
# moved by deltas that no other word difference is likely to match
link a 0x00100000 0x10000000
link b 0x00500000 0x10800000
python ../tools/mkblob_ram.py $OUT/a.elf $OUT/a.bin $OUT/b.bin 0x00400000 0x00800000 fap_ram/files/engine_ram.bin
$T/arm-none-eabi-size -A $OUT/a.elf | grep -E '^\.(text|rodata|got|data|bss) '
