# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the engine image for the RAM build (DOOM RAM): engine_ram.bin.

    build_engine_ram.py [--cc arm-none-eabi-gcc] [--out FILE] [--work DIR]

The engine (port/engine, the platform's video, dither and HUD, the Flipper's
glue) is compiled for the Cortex-M4 and linked twice at two pairs of
placeholder addresses (port/flipper/blob_ram.ld); tools/mkblob_ram.py keeps the
words that differ as the ones the loader moves. Plain Python and the ARM
toolchain, so it runs anywhere ufbt does: the app's manifest (application.fam
at the repository's root) runs it as its fap_extbuild, and
port/flipper/build_blob_ram.sh by hand.

The compiler: --cc, else ufbt's toolchain (~/.ufbt/toolchain/*/bin). For a
try, EXTRA_DEFS and EXTRA_CFLAGS in the environment come last (they win), and
PIC=... builds with a GOT again.
"""
import argparse
import glob
import os
import re
import shlex
import shutil
import subprocess
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
import mkblob_ram  # noqa: E402

CPU = ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16"]
CFLAGS = [
    "-Os",
    "-flto",
    "-std=gnu11",
    "-ffunction-sections",
    "-fdata-sections",
    "-fno-common",
    "-w",
    "-funsigned-char",
    "-ffreestanding",
    "-fno-builtin-printf",
    "-fno-builtin-malloc",
    "-fno-unwind-tables",
    "-fno-asynchronous-unwind-tables",
    "-fno-exceptions",
]
# PG_SLOTS=2: the page cache from the zone. Renderer limits below the E1M1
# walk's peaks (a seg past them is still drawn, see R_StoreWallRange).
# FZ_FRAME4: the gray frame 4 bits a pixel, as the loader's. FZ_LITE
# (engine/fz_lite.c): no menu, intermission, finale or cheats; their files
# are left out.
DEFS = [
    "-DFZ_RAM_BUILD",
    "-DFZ_FRAME4",
    "-DFZ_LUM_RAM",
    "-DPG_SLOTS=2",
    "-DMAXDRAWSEGS=40",
    "-DMAXOPENINGS=480",
    "-DMAXVISSPRITES=16",
    "-DLINE_CACHE=32",
    "-DFRAME_CACHE=16",
    "-DMAX_SLOTS=64",
    "-DFZ_LITE",
]
LITE_OUT = {"m_menu.c", "wi_stuff.c", "wi_lib.c", "f_finale.c", "f_lib.c", "m_cheat.c"}
# the two links: the code origin first is FZ_RAM_IMAGE_CODE_LINK (fz_api.h);
# the second pair is moved by deltas no other word difference is likely to match
LINKS = (("a", 0x00100000, 0x10000000), ("b", 0x00500000, 0x10800000))


def doom_defs():
    """DOOM_DEFS of port/defs.sh, the engine's configuration shared with the
    simulator and the flash build (a bash array)"""
    text = open(os.path.join(PORT, "defs.sh"), encoding="utf-8").read()
    body = re.search(r"^DOOM_DEFS=\((.*?)^\)", text, re.S | re.M).group(1)
    out = []
    for line in body.splitlines():
        out += shlex.split(line, comments=True)
    return out


def find_cc():
    # on the PATH first: ufbt runs the manifest's fap_extbuild with its toolchain there
    if shutil.which("arm-none-eabi-gcc"):
        return shutil.which("arm-none-eabi-gcc")
    found = [
        p
        for name in ("arm-none-eabi-gcc", "arm-none-eabi-gcc.exe")
        for p in sorted(
            glob.glob(os.path.expanduser("~/.ufbt/toolchain/*/bin/" + name))
        )
    ]
    if not found:
        sys.exit(
            "no ARM compiler: pass --cc, or run ufbt once (it fetches the toolchain)"
        )
    return found[0]


def tool(cc, name):
    """objcopy beside the compiler"""
    d, base = os.path.split(cc)
    return (
        os.path.join(d, base.replace("gcc", name)) if d else base.replace("gcc", name)
    )


def run(cmd):
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit(f"failed ({r.returncode}): {' '.join(cmd[:3])} ...")


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("--cc", help="the ARM gcc (default: ufbt's)")
    ap.add_argument(
        "--out",
        default=os.path.join(PORT, "flipper", "fap_ram", "files", "engine_ram.bin"),
    )
    ap.add_argument("--work", default=os.path.join(PORT, "flipper", "out", "ram"))
    args = ap.parse_args()
    cc = args.cc or find_cc()
    pic = shlex.split(os.environ.get("PIC", ""))
    extra_cflags = shlex.split(os.environ.get("EXTRA_CFLAGS", ""))
    extra_defs = shlex.split(os.environ.get("EXTRA_DEFS", ""))

    obj_dir = os.path.join(args.work, "obj")
    shutil.rmtree(obj_dir, ignore_errors=True)
    os.makedirs(obj_dir)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)

    sources = [
        f
        for f in sorted(glob.glob(os.path.join(PORT, "engine", "*.c")))
        if os.path.basename(f) not in LITE_OUT
    ]
    sources += [
        os.path.join(PORT, "platform", f)
        for f in ("i_fz_video.c", "fz_dither.c", "fz_hud.c")
    ]
    sources += [os.path.join(PORT, "flipper", "i_fz_flipper.c")]
    includes = [
        "-I" + os.path.join(PORT, d)
        for d in ("flipper", "platform/compat", "platform", "engine")
    ]
    flags = (
        CPU + pic + CFLAGS + extra_cflags + doom_defs() + DEFS + extra_defs + includes
    )
    objs = []
    for src in sources:
        obj = os.path.join(obj_dir, os.path.splitext(os.path.basename(src))[0] + ".o")
        run([cc, "-c", *flags, src, "-o", obj])
        objs.append(obj)

    template = open(
        os.path.join(PORT, "flipper", "blob_ram.ld"), encoding="utf-8"
    ).read()
    for name, code, ram in LINKS:
        ld = os.path.join(args.work, name + ".ld")
        open(ld, "w", encoding="utf-8").write(
            template.replace("CODE_ORIGIN", f"0x{code:08X}").replace(
                "RAM_ORIGIN", f"0x{ram:08X}"
            )
        )
        elf = os.path.join(args.work, name + ".elf")
        # PIC and EXTRA_CFLAGS again, last: with -flto the code is made here
        # (-flto-partition=none: the whole engine as one unit, 0.25 KB less code)
        run(
            [
                cc,
                *CPU,
                *pic,
                "-nostartfiles",
                "-nostdlib",
                "-static",
                "-flto",
                "-flto-partition=none",
                "-Os",
                *extra_cflags,
                "-Wl,--gc-sections",
                "-Wl,-T," + ld,
                "-Wl,-Map," + os.path.join(args.work, name + ".map"),
                *objs,
                "-lc",
                "-lgcc",
                "-o",
                elf,
            ]
        )
        run(
            [
                tool(cc, "objcopy"),
                "-O",
                "binary",
                elf,
                os.path.join(args.work, name + ".bin"),
            ]
        )

    (_, a_code, a_ram), (_, b_code, b_ram) = LINKS
    w = args.work
    mkblob_ram.main(
        os.path.join(w, "a.elf"),
        os.path.join(w, "a.bin"),
        os.path.join(w, "b.bin"),
        hex(b_code - a_code),
        hex(b_ram - a_ram),
        args.out,
        tool(cc, "nm"),
    )


if __name__ == "__main__":
    main()
