# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the converter's output with a reference WAD lump by lump.

    convcmp.py OURS REFERENCE [--skip NAME,PREFIX*,...]

Both are in the engine's format (16-bit lump sizes; 0 means "ask the lump").
The lumps are matched in order after the skipped names are left out of both;
a name that differs, or content that differs, is reported.
"""
import struct
import sys


def lumps(path):
    d = open(path, "rb").read()
    n = struct.unpack_from("<H", d, 4)[0]
    ofs = struct.unpack_from("<i", d, 8)[0]
    out = []
    for i in range(n):
        pos, size, _, name = struct.unpack_from("<iHh8s", d, ofs + 16 * i)
        out.append((name.rstrip(b"\0").decode("latin1"), d[pos:pos + size]))
    return out


def skipped(name, rules):
    return any(name.startswith(r[:-1]) if r.endswith("*") else name == r for r in rules)


def main():
    ours, ref = lumps(sys.argv[1]), lumps(sys.argv[2])
    rules = sys.argv[sys.argv.index("--skip") + 1].split(",") if "--skip" in sys.argv else []
    a = [l for l in ours if not skipped(l[0], rules)]
    b = [l for l in ref if not skipped(l[0], rules)]
    bad = 0
    for i, ((na, da), (nb, db)) in enumerate(zip(a, b)):
        if na != nb:
            print(f"#{i}: name {na} vs {nb}")
            bad += 1
            if bad > 10:
                break
        elif da != db:
            first = next((k for k in range(min(len(da), len(db))) if da[k] != db[k]), min(len(da), len(db)))
            print(f"#{i} {na}: {len(da)} vs {len(db)} bytes, first difference at {first}")
            bad += 1
            if bad > 30:
                break
    if len(a) != len(b):
        print(f"{len(a)} lumps vs {len(b)}")
        bad += 1
    print(f"{len(a)} lumps compared, {bad} differ")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
