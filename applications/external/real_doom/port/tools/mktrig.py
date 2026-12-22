# Copyright (C) 2026 HedgDifuse
# Copyright (C) 2026 Artur Bieniek (the encodings: DMC100-Doom, tools/conv/trig.py)
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate engine/fz_trig.c: Doom's trig tables compressed, every value exact.

The encodings are Artur Bieniek's from DMC100-Doom (Doom on a 32 KB clamp
meter, github.com/ArturBieniek4/DMC100-Doom, tools/conv/trig.py and
port/math/trig.c); engine/fz_trig.h decodes them with the same integer
arithmetic. Each table is decoded here and checked against id's before the
C file is written.

  finesine[10240]   a quarter wave, every 16th value with a straight line in
                    between and a 2-bit residual, mirrored and negated for the
                    other quadrants; the 31 values the mirroring gets wrong in a
                    sorted list (a bitmap of 64-entry blocks says where to look)
  finetangent[4096] antisymmetric: the first 256 of the half in full, the rest
                    every 8th with a quadratic in between and a 4-bit residual
  tantoangle[2049]  blocks of 32: a base, a slope and a curve term, and an 8-bit
                    residual per value

usage: mktrig.py tables.c engine/fz_trig.c
  tables.c: id's (linuxdoom-1.10/tables.c, as in doomgeneric)
"""
import re
import sys

SINE_FIX_BLOCK = 64
SINE_SHIFT = 4
SINE_STEP = 1 << SINE_SHIFT
TAN_FULL = 256
TAN_STEP = 8
ATAN_BLOCK = 32
ATAN_SHIFT = 12


def u32(v):
    return v & 0xFFFFFFFF


def check(cond, msg):
    if not cond:
        raise SystemExit("mktrig: " + msg)


def table(src, name, count):
    m = re.search(r"\b" + name + r"\s*\[\s*\d*\s*\]\s*=\s*\{(.*?)\};", src, re.S)
    check(m is not None, name + " not found")
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(1), flags=re.S)
    vals = [int(v, 0) for v in re.findall(r"-?(?:0x[0-9a-fA-F]+|\d+)", body)]
    check(len(vals) == count, "%s has %d values, not %d" % (name, len(vals), count))
    return vals


# finesine


def sine_rule(q, i):
    a = i & 8191
    j = a & 2047
    v = q(2047 - j if a & 2048 else j)
    return -v if a & 4096 else v


def sine_pred(coarse, j):
    c0, c1 = coarse[j >> SINE_SHIFT], coarse[(j >> SINE_SHIFT) + 1]
    return c0 + (((c1 - c0) * (j & (SINE_STEP - 1))) >> SINE_SHIFT)


def enc_sine(fs):
    q = fs[:2048]
    check(all(0 <= v <= 0xFFFF for v in q), "finesine quarter does not fit 16 bits")
    coarse = [
        q[j] if j < 2048 else q[4095 - j] for j in range(0, 2048 + SINE_STEP, SINE_STEP)
    ]
    resid = [q[j] - sine_pred(coarse, j) for j in range(2048)]
    check(all(0 <= r <= 3 for r in resid), "finesine residual out of 0..3")
    packed = [
        resid[k] | resid[k + 1] << 2 | resid[k + 2] << 4 | resid[k + 3] << 6
        for k in range(0, 2048, 4)
    ]
    quarter = lambda j: sine_pred(coarse, j) + (packed[j >> 2] >> ((j & 3) * 2) & 3)
    fix = [(i, fs[i]) for i in range(len(fs)) if sine_rule(quarter, i) != fs[i]]
    fmap = [0] * ((len(fs) // SINE_FIX_BLOCK + 31) // 32)
    for i, _ in fix:
        b = i // SINE_FIX_BLOCK
        fmap[b >> 5] |= 1 << (b & 31)
    e = {"coarse": coarse, "resid": packed, "fix": fix, "map": fmap, "quarter": quarter}
    for i in range(len(fs)):
        check(dec_sine(e, i) == fs[i], "finesine %d does not decode" % i)
    return e


def dec_sine(e, i):
    b = i // SINE_FIX_BLOCK
    if e["map"][b >> 5] >> (b & 31) & 1:
        for idx, v in e["fix"]:
            if idx == i:
                return v
    return sine_rule(e["quarter"], i)


# finetangent


def tan_pred(coarse, i):
    k, f = (i - TAN_FULL) >> 3, (i - TAN_FULL) & 7
    c0, c1, c2 = coarse[k], coarse[k + 1], coarse[k + 2]
    t1, t2 = (c1 - c0) * f, (c2 - 2 * c1 + c0) * f * (f - 8)
    check(abs(t1) < 1 << 31 and abs(t2) < 1 << 31, "finetangent overflow")
    return c0 + (t1 >> 3) + (t2 >> 7)


def enc_tan(ft):
    check(
        all(ft[4095 - i] == -ft[i] for i in range(2048)),
        "finetangent not antisymmetric",
    )
    half = lambda i: ft[i] if i < 2048 else -ft[4095 - i]
    coarse = [
        half(TAN_FULL + TAN_STEP * m) for m in range((2048 - TAN_FULL) // TAN_STEP + 2)
    ]
    resid = [ft[i] - tan_pred(coarse, i) for i in range(TAN_FULL, 2048)]
    check(all(-8 <= r <= 7 for r in resid), "finetangent residual out of -8..7")
    nib = [(resid[k] & 15) | (resid[k + 1] & 15) << 4 for k in range(0, len(resid), 2)]
    e = {"full": ft[:TAN_FULL], "coarse": coarse, "resid": nib}
    for i in range(4096):
        check(dec_tan(e, i) == ft[i], "finetangent %d does not decode" % i)
    return e


def dec_tan(e, i):
    k = i if i < 2048 else 4095 - i
    if k < TAN_FULL:
        v = e["full"][k]
    else:
        r = e["resid"][(k - TAN_FULL) >> 1] >> (((k - TAN_FULL) & 1) * 4) & 15
        v = tan_pred(e["coarse"], k) + (r - 16 if r & 8 else r)
    return v if i < 2048 else -v


# tantoangle


def atan_pred(y0, a, c, j):
    return u32(y0 + ((a * j + c * (j * (j - (ATAN_BLOCK - 1)))) >> ATAN_SHIFT))


def enc_atan(tt):
    tt = [u32(v) for v in tt]
    base, ca, cc, resid = [], [], [], []
    for b in range((len(tt) + ATAN_BLOCK - 1) // ATAN_BLOCK):
        seg = tt[b * ATAN_BLOCK : (b + 1) * ATAN_BLOCK]
        y0, a, c = seg[0], 0, 0
        if len(seg) == ATAN_BLOCK:
            x1, m = ATAN_BLOCK - 1, ATAN_BLOCK // 2
            a = ((seg[x1] - y0) << ATAN_SHIFT) // x1
            c = (((seg[m] - y0) << ATAN_SHIFT) - a * m) // (m * (m - x1))
        check(
            -(1 << 31) <= a < 1 << 31 and -(1 << 31) <= c < 1 << 31,
            "tantoangle coefficient",
        )
        base.append(y0)
        ca.append(a)
        cc.append(c)
        for j, v in enumerate(seg):
            r = v - atan_pred(y0, a, c, j)
            r = r - (1 << 32) if r >= 1 << 31 else r
            check(-128 <= r <= 127, "tantoangle residual %d" % r)
            resid.append(r)
    e = {"base": base, "a": ca, "c": cc, "resid": resid}
    for i in range(len(tt)):
        check(
            u32(
                atan_pred(
                    base[i // ATAN_BLOCK],
                    ca[i // ATAN_BLOCK],
                    cc[i // ATAN_BLOCK],
                    i % ATAN_BLOCK,
                )
                + resid[i]
            )
            == tt[i],
            "tantoangle %d does not decode" % i,
        )
    return e


def arr(ctype, name, vals, per=16):
    rows = [
        ",".join(str(v) for v in vals[k : k + per]) for k in range(0, len(vals), per)
    ]
    return "const %s %s[%d] =\n{\n\t%s\n};\n\n" % (
        ctype,
        name,
        len(vals),
        ",\n\t".join(rows),
    )


def main(src_path, out_path):
    src = open(src_path, encoding="latin-1").read()
    s = enc_sine(table(src, "finesine", 10240))
    t = enc_tan(table(src, "finetangent", 4096))
    a = enc_atan(table(src, "tantoangle", 2049))
    out = [
        "// Generated by tools/mktrig.py from id's tables.c: do not edit.\n"
        "// Decoded by fz_trig.h; the encodings are DMC100-Doom's (Artur Bieniek).\n\n"
        '#include <stdint.h>\n\n#include "fz_trig.h"\n\n',
        arr("uint16_t", "fz_sine_coarse", s["coarse"]),
        arr("uint8_t", "fz_sine_resid", s["resid"]),
        arr("uint32_t", "fz_sine_fix_map", s["map"]),
        arr("uint16_t", "fz_sine_fix_idx", [i for i, _ in s["fix"]]),
        arr("int32_t", "fz_sine_fix_val", [v for _, v in s["fix"]]),
        arr("int32_t", "fz_tan_full", t["full"], 8),
        arr("int32_t", "fz_tan_coarse", t["coarse"], 8),
        arr("uint8_t", "fz_tan_resid", t["resid"]),
        arr("uint32_t", "fz_atan_base", a["base"], 8),
        arr("int32_t", "fz_atan_a", a["a"], 8),
        arr("int32_t", "fz_atan_c", a["c"], 8),
        arr("int8_t", "fz_atan_resid", a["resid"]),
    ]
    open(out_path, "w", newline="\n").write("".join(out))
    size = (
        len(s["coarse"]) * 2
        + len(s["resid"])
        + len(s["map"]) * 4
        + len(s["fix"]) * 6
        + (len(t["full"]) + len(t["coarse"])) * 4
        + len(t["resid"])
        + len(a["base"]) * 12
        + len(a["resid"])
    )
    print("%s: %d bytes (finesine fixes %d)" % (out_path, size, len(s["fix"])))


if __name__ == "__main__":
    main(*sys.argv[1:3])
