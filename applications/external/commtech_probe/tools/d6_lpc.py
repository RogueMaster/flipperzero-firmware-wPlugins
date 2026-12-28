#!/usr/bin/env python3
# Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only
"""Reference decoder for TI TSP50C0x/1x "D6" LPC-10 speech data.

Frame layout (SPSS011D, Table 6-1 / Figure 6-1), fields read in this order:
  Energy 4 | Repeat 1 | Pitch 7 | K1 6 | K2 6 | K3 5 | K4 5 | K5 4 | K6 4 | K7 4 | K8 3 | K9 3 | K10 3
  energy 0  -> silent frame (4 bits)     energy 15 -> stop frame (4 bits)
  repeat 1  -> keep previous K's (12 bits)
  pitch 0   -> unvoiced, only K1..K4 (34 bits);   voiced frame = 55 bits
One frame = 200 samples (20 ms at 10 kHz).

A readable model of the decoder in app/d6.c: correctness of the
frame parser matters most; the excitation pulse is an approximation (the real
one lives in the chip's 384-byte excitation ROM, which TI does not publish).

Needs numpy. For a saved CommTech chip use commtech_decode.py, which finds the phrases first.
Usage, for D6 data that starts with a frame:
  d6_lpc.py decode ti_d6_tables.json bits.bin out.wav [--msb-first] [--rate 10000]
"""
import json, struct, sys, wave
import numpy as np

FIELDS_K = [
    ("K1", 6),
    ("K2", 6),
    ("K3", 5),
    ("K4", 5),
    ("K5", 4),
    ("K6", 4),
    ("K7", 4),
    ("K8", 3),
    ("K9", 3),
    ("K10", 3),
]
SAMPLES_PER_FRAME = 200


class BitReader:
    """GET semantics: bytes are consumed LSB first; each field is assembled
    MSB-first from the bits as they come out (first bit out = field MSB)."""

    def __init__(self, data, start=0, lsb_first=True):
        self.data, self.pos, self.lsb_first = data, start * 8, lsb_first

    def get(self, n):
        v = 0
        for _ in range(n):
            byte, bit = divmod(self.pos, 8)
            if byte >= len(self.data):
                raise EOFError
            b = (self.data[byte] >> (bit if self.lsb_first else 7 - bit)) & 1
            v = (v << 1) | b
            self.pos += 1
        return v


def s12(v):
    return v - 0x1000 if v & 0x800 else v


def s8(v):
    return v - 0x100 if v & 0x80 else v


class Tables:
    def __init__(self, path):
        t = json.load(open(path))
        self.energy = t["energy"]
        self.pitch = t["pitch12"]
        self.k = {}
        for name, vals in t["k12"].items():
            self.k[name] = [s12(v) / 2048.0 for v in vals]
        for name, vals in t["k8"].items():
            self.k[name] = [s8(v) / 128.0 for v in vals]
        self.raw = t


def parse_frames(br, tab, max_frames=10000):
    """Yield dicts: kind in voiced/unvoiced/repeat/silent/stop, plus params."""
    for _ in range(max_frames):
        start = br.pos
        e = br.get(4)
        if e == 0:
            yield dict(kind="silent", bits=br.pos - start)
            continue
        if e == 15:
            yield dict(kind="stop", bits=br.pos - start)
            return
        r = br.get(1)
        p = br.get(7)
        f = dict(
            energy=tab.energy[e],
            e_code=e,
            p_code=p,
            period=tab.pitch[p] / 16.0 if p else 0.0,
        )
        if r:
            f["kind"] = "repeat"
        else:
            ks = FIELDS_K if p else FIELDS_K[:4]
            f["k"] = [tab.k[n][br.get(bits)] for n, bits in ks]
            f["kind"] = "voiced" if p else "unvoiced"
        f["bits"] = br.pos - start
        yield f


def synth(frames, interpolate=True, seed=1):
    """Lattice LPC-10 synthesis. Returns float samples in [-1, 1]."""
    rng = np.random.default_rng(seed)
    out = []
    k_cur = [0.0] * 10
    e_cur, per_cur = 0.0, 0.0
    b = [0.0] * 11
    phase = 0.0
    for f in frames:
        if f["kind"] == "stop":
            break
        if f["kind"] == "silent":
            e_new, per_new, k_new = 0.0, per_cur, k_cur
        else:
            e_new, per_new = f["energy"] / 127.0, f["period"]
            k_new = k_cur if f["kind"] == "repeat" else (f["k"] + [0.0] * 10)[:10]
        voicing_change = (per_cur == 0) != (per_new == 0) or e_cur == 0
        for n in range(SAMPLES_PER_FRAME):
            a = n / SAMPLES_PER_FRAME if interpolate and not voicing_change else 1.0
            e = e_cur + (e_new - e_cur) * a
            per = per_cur + (per_new - per_cur) * a
            k = [kc + (kn - kc) * a for kc, kn in zip(k_cur, k_new)]
            if per > 0:  # voiced: short decaying pulse once per pitch period
                phase += 1
                if phase >= per:
                    phase -= per
                x = (1.0 - phase / 10.0) if phase < 10 else 0.0
            else:
                x = rng.uniform(-0.5, 0.5)
            u = x * e
            for i in range(9, -1, -1):  # TMS5xxx-style lattice
                u = u - k[i] * b[i]
                b[i + 1] = b[i] + k[i] * u
            b[0] = u
            out.append(max(-1.0, min(1.0, u)))
        e_cur, per_cur, k_cur = e_new, per_new, k_new
    return np.array(out)


def write_wav(path, samples, rate):
    peak = np.max(np.abs(samples)) or 1.0
    pcm = (samples / peak * 0.9 * 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())


if __name__ == "__main__":
    cmd = sys.argv[1]
    if cmd == "decode":
        tab = Tables(sys.argv[2])
        data = open(sys.argv[3], "rb").read()
        rate = (
            int(sys.argv[sys.argv.index("--rate") + 1])
            if "--rate" in sys.argv
            else 10000
        )
        br = BitReader(data, 0, lsb_first="--msb-first" not in sys.argv)
        frames = list(parse_frames(br, tab))
        print(f"{len(frames)} frames, {br.pos} bits")
        write_wav(sys.argv[4], synth(frames), rate)
