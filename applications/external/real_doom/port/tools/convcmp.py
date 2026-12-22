# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the converter's output with a reference WAD lump by lump.

    convcmp.py OURS REFERENCE [--skip NAME,PREFIX*,...] [--near PREFIX*,...]

Both are in the engine's format (16-bit lump sizes; 0 for FZTX, which keeps
its size at byte 8, and FZSP, which runs to the next lump). The lumps are
matched in order after the skipped names are left out of both; a name or
content that differs is reported. --near: those lumps may differ by one in a
byte (the sounds, whose filters run in double precision on both sides but not
in the same order of operations).
"""
import struct
import sys


def lumps(path):
    d = open(path, "rb").read()
    n = struct.unpack_from("<H", d, 4)[0]
    ofs = struct.unpack_from("<i", d, 8)[0]
    entries = [struct.unpack_from("<iHh8s", d, ofs + 16 * i) for i in range(n)]
    starts = sorted({pos for pos, _, _, _ in entries} | {ofs})
    out = []
    for pos, size, _, name in entries:
        name = name.rstrip(b"\0").decode("latin1")
        if size == 0 and name == "FZTX":
            size = struct.unpack_from("<I", d, pos + 8)[0]
        elif size == 0 and name == "FZSP":
            end = next(s for s in starts if s > pos)
            size = len(d[pos:end].rstrip(b"\0"))
        out.append((name, d[pos : pos + size]))
    return out


def matches(name, rules):
    return any(name.startswith(r[:-1]) if r.endswith("*") else name == r for r in rules)


def option(flag):
    return sys.argv[sys.argv.index(flag) + 1].split(",") if flag in sys.argv else []


def main():
    ours, ref = lumps(sys.argv[1]), lumps(sys.argv[2])
    skip, near = option("--skip"), option("--near")
    a = [l for l in ours if not matches(l[0], skip)]
    b = [l for l in ref if not matches(l[0], skip)]
    bad = close = 0
    for i, ((na, da), (nb, db)) in enumerate(zip(a, b)):
        if na != nb:
            print(f"#{i}: name {na} vs {nb}")
            bad += 1
        elif da != db:
            if (
                matches(na, near)
                and len(da) == len(db)
                and all(abs(x - y) <= 1 for x, y in zip(da, db))
            ):
                close += sum(x != y for x, y in zip(da, db))
                continue
            first = next(
                (k for k in range(min(len(da), len(db))) if da[k] != db[k]),
                min(len(da), len(db)),
            )
            print(
                f"#{i} {na}: {len(da)} vs {len(db)} bytes, first difference at {first}"
            )
            bad += 1
        if bad > 30:
            break
    if len(a) != len(b):
        print(f"{len(a)} lumps vs {len(b)}")
        bad += 1
    print(
        f"{len(a)} lumps compared, {bad} differ"
        + (f"; {close} bytes off by one in {','.join(near)}" if near else "")
    )
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
