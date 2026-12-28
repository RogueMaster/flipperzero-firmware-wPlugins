#!/usr/bin/env python3
# Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only
"""Decode a chip saved by the app (.ctc) into WAV files, one per phrase and one with all of them.

The chip holds one stream of bits, which is TI D6 LPC speech: fields MSB first, in the order the bits
are read. Saved chips are in apps_data/commtech_probe/saved on the Flipper's SD card; app/chip_file.h
describes the file. app/d6.c does the same as this script, in C.

Needs numpy.
Usage: python3 commtech_decode.py chip.ctc out_prefix
"""
import os
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from d6_lpc import Tables, parse_frames, synth, write_wav  # noqa: E402

RATE = 10040  # measured on an original reader: its sound output runs at 20.08 kHz, two periods per sample


def load_chip(path):
    """The bits of a saved chip, in the order they are read."""
    with open(path, "rb") as f:
        d = f.read()
    start = {b"CTC1": 16, b"CTC2": 24}.get(d[:4])
    if start is None or len(d) <= start:
        sys.exit(f"{path} isn't a saved chip")
    nbits = int.from_bytes(d[4:6], "little")
    if len(d) != start + (nbits + 7) // 8 or zlib.crc32(
        d[16:], zlib.crc32(d[:8])
    ) != int.from_bytes(d[8:12], "little"):
        sys.exit(f"{path} is damaged")
    return np.unpackbits(np.frombuffer(d[start:], np.uint8), bitorder="little")[:nbits]


class BitList:
    """Reads fields MSB-first from a bit sequence in wire order (works with d6_lpc.parse_frames)."""

    def __init__(self, bits, start):
        self.bits, self.pos = bits, start

    def get(self, n):
        if self.pos + n > len(self.bits):
            raise EOFError
        v = 0
        for b in self.bits[self.pos : self.pos + n]:
            v = (v << 1) | int(b)
        self.pos += n
        return v


def phrase_score(frames):
    """Real speech changes slowly: small frame-to-frame jumps in pitch/energy codes.
    Random bits give mean |dpitch| ~ 40 codes. Lower = more speech-like."""
    v = [f for f in frames if f["kind"] in ("voiced", "repeat")]
    if len(v) < 6:
        return None
    dp = np.mean([abs(a["p_code"] - b["p_code"]) for a, b in zip(v, v[1:])])
    de = np.mean([abs(a["e_code"] - b["e_code"]) for a, b in zip(v, v[1:])])
    return dp + 3 * de


SMOOTH_RUN = (
    7  # voiced frames in a row that must change pitch gradually where speech starts
)
SCORE_MAX = 35.0  # loose: Qui-Gon's deep voice scores 11-21; random data scores ~40+


def _speech_starts_here(bits, x, tab):
    """True if parsing from bit x gives speech right away: the first frame is voiced and the next
    SMOOTH_RUN voiced frames (unvoiced ones may sit between) each change pitch by <= 10 codes.
    """
    br, v = BitList(bits, x), []
    for i in range(16):
        try:
            f = next(parse_frames(br, tab, 1))
        except (EOFError, StopIteration):
            return False
        if (i == 0 and f["kind"] != "voiced") or f["kind"] in ("silent", "stop"):
            return False
        if f["kind"] in ("voiced", "repeat") and f["p_code"]:
            if v and abs(f["p_code"] - v[-1]) > 10:
                return False
            v.append(f["p_code"])
            if len(v) == SMOOTH_RUN:
                return len(set(v)) >= 3
    return False


def phrases(bits, tab, min_frames=20):
    """Find each phrase by where its speech begins.
    Each CommTech phrase opens with a stretch of non-speech data (2 to ~50 frames when parsed as
    D6; the real reader doesn't play it), so the search scans forward bit by bit for a position
    where smooth speech starts, then parses to the stop frame. Returns (start, end, frames, score).
    """
    s, out = 0, []
    while s < len(bits) - 60:
        hit = None
        for x in range(s, len(bits) - 60):
            if not _speech_starts_here(bits, x, tab):
                continue
            br = BitList(bits, x)
            try:
                fr = list(parse_frames(br, tab, 400))
            except EOFError:
                continue
            if fr[-1]["kind"] != "stop" or len(fr) < min_frames:
                continue
            sc = phrase_score(fr)
            if sc is not None and sc < SCORE_MAX:
                hit = (x, br.pos, fr, sc)
                break
        if not hit:
            break
        out.append(hit)
        s = hit[1]
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit("Usage: python3 commtech_decode.py chip.ctc out_prefix")
    path, prefix = sys.argv[1], sys.argv[2]
    tab = Tables(os.path.join(HERE, "ti_d6_tables.json"))
    bits = load_chip(path)
    print(f"{len(bits)} bits")
    allfr = []
    for i, (st, e, fr, sc) in enumerate(phrases(bits, tab), 1):
        kinds = {
            k: sum(f["kind"] == k for f in fr)
            for k in ("voiced", "unvoiced", "repeat", "silent")
        }
        print(
            f"phrase {i}: bits {st}-{e}, {len(fr)} frames ({len(fr) * 200 / RATE:.2f} s), score {sc:.1f}, {kinds}"
        )
        write_wav(f"{prefix}_phrase{i}.wav", synth(fr), RATE)
        allfr += fr[:-1] + [dict(kind="silent")] * 12
    if allfr:
        write_wav(f"{prefix}_all.wav", synth(allfr + [dict(kind="stop")]), RATE)


if __name__ == "__main__":
    main()
