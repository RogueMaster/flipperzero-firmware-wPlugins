# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack the engine image for the RAM build (fap_ram), see fz_ram_image_header_t.

    mkblob_ram.py a.elf a.bin b.bin CODE_DELTA RAM_DELTA engine_ram.bin [arm-none-eabi-nm]

The ELF's symbols come from the toolchain's nm: no Python packages needed
(the app's build runs this wherever ufbt runs). a.bin and b.bin are `objcopy -O binary` of the same engine linked at two
pairs of placeholder addresses (build_blob_ram.sh): the code segment
(.text, .rodata) then the RAM segment's initial part (.got, .data). A word
that differs by CODE_DELTA holds a code address, one that differs by
RAM_DELTA a RAM address: those the loader moves. Any other difference (an
address split over two instructions, MOVW/MOVT) cannot be moved a word at a
time and is an error.
"""
import os
import re
import struct
import subprocess
import sys
import zlib

MAGIC = 0x524D4F44  # "DOMR"
CODE_LINK = 0x00100000  # FZ_RAM_IMAGE_CODE_LINK
IN_RAM, TO_RAM = 0x80000000, 0x40000000
API_VERSION = int(
    re.search(
        r"#define FZ_API_VERSION (\d+)",
        open(
            os.path.join(os.path.dirname(__file__), "..", "flipper", "fz_api.h")
        ).read(),
    ).group(1)
)


def symbols(elf_path, nm):
    """name -> value of the ELF's symbols, by nm ("value type name" lines)"""
    out = subprocess.run(
        [nm, elf_path], capture_output=True, text=True, check=True
    ).stdout
    sym = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            sym.setdefault(parts[2], int(parts[0], 16))
    return sym


def main(
    elf_path, a_path, b_path, code_delta, ram_delta, out_path, nm="arm-none-eabi-nm"
):
    code_delta, ram_delta = int(code_delta, 0), int(ram_delta, 0)
    sym = symbols(elf_path, nm)
    code_size = sym["__code_end"] - CODE_LINK
    ram_start = sym["__ram_start"]
    ram_init = sym["__data_end"] - ram_start
    ram_size = sym["__bss_end"] - ram_start
    got = sym.get("_GLOBAL_OFFSET_TABLE_", ram_start) - ram_start

    a, b = open(a_path, "rb").read(), open(b_path, "rb").read()
    assert len(a) == len(b) == code_size + ram_init, (
        len(a),
        len(b),
        code_size,
        ram_init,
    )

    relocs, errors = [], []
    for off in range(0, len(a) & ~3, 4):
        wa, wb = (
            struct.unpack_from("<I", a, off)[0],
            struct.unpack_from("<I", b, off)[0],
        )
        if wa == wb:
            continue
        place = off if off < code_size else (off - code_size) | IN_RAM
        d = (wb - wa) & 0xFFFFFFFF
        if d == code_delta:
            relocs.append(place)
        elif d == ram_delta:
            relocs.append(place | TO_RAM)
        else:
            errors.append(
                f"{'RAM' if place & IN_RAM else 'code'}+{place & 0x3FFFFFFF:#x}: "
                f"{wa:#010x} / {wb:#010x}, not a whole address"
            )
    # a difference in the bytes past the last whole word
    if a[len(a) & ~3 :] != b[len(b) & ~3 :]:
        errors.append("the last bytes differ")
    if errors:
        print("words that move but not as a whole address:")
        for e in errors[:40]:
            print("  " + e)
        sys.exit(f"{len(errors)} error(s)")

    body = a + b"".join(struct.pack("<I", r) for r in relocs)
    header = struct.pack(
        "<16I",
        MAGIC,
        API_VERSION,
        64 + len(body),
        zlib.crc32(body),
        sym["fz_engine_main"] - CODE_LINK | 1,
        code_size,
        ram_init,
        ram_size,
        got,
        len(relocs),
        0,
        0,
        0,
        0,
        0,
        0,
    )
    open(out_path, "wb").write(header + body)

    to_ram = sum(1 for r in relocs if r & TO_RAM)
    print(
        f"RAM engine image {64 + len(body)} B: code {code_size} B, RAM {ram_size} B "
        f"(.got+.data {ram_init}, GOT at +{got}); {len(relocs)} relocations "
        f"({len(relocs) - to_ram} to code, {to_ram} to RAM)"
    )


if __name__ == "__main__":
    main(*sys.argv[1:8])
