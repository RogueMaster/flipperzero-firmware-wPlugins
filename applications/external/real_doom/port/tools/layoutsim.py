# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""Replays a simulator access trace (FZ_POSTRACE) against the page cache,
for the WAD as it is or laid out differently.

  python port/tools/layoutsim.py FZDOOM.WAD trace.bin [trace.bin ...]

The trace has every logical read (paged or direct) with its position and
length, the frames and the page slot count (engine/fz_pager.c). The replay
uses the pager's own rules (LRU over the slots, 512-byte pages), so with the
WAD as it is its misses match the simulator's. A layout is a function from
(lump name, offset in the lump, length) to a new file position, or a
(position, length) pair: the same accesses
then fall on other pages. Prints the SD reads in play (after the first
frame, as the device counts them) per lump and per reader.
"""
import bisect
import collections
import struct
import sys

PAGE = 512
STATIC_SLOTS = 16
FOR = {0: "game", 1: "sight", 2: "render"}


def read_wad(path):
    data = open(path, "rb").read()
    _, n, _, ofs = struct.unpack_from("<4shhi", data, 0)
    lumps = []
    for i in range(n):
        pos, size, _, name = struct.unpack_from("<iHh8s", data, ofs + 16 * i)
        lumps.append((pos, size, name.rstrip(b"\0").decode("latin1")))
    lumps.append((ofs, 16 * n, "<directory>"))
    lumps.sort()
    return lumps, len(data)


def read_trace(path):
    raw = open(path, "rb").read()
    for i in range(0, len(raw) - 7, 8):
        t, rfor = raw[i], raw[i + 1]
        pos = struct.unpack_from("<I", raw, i + 2)[0]
        length = struct.unpack_from("<H", raw, i + 6)[0]
        yield t, rfor, pos, length


class Pager:
    """engine/fz_pager.c: slots, LRU by stamp, the last free or oldest one.
    wrap16: the 16-bit stamps compared by their int16 difference, as the
    engine did; a page untouched for 32768 reads looks new and stays."""

    def __init__(self, wrap16=False):
        self.slots = [[None, 0] for _ in range(STATIC_SLOTS)]
        self.clock = 0
        self.index = {}
        self.wrap16 = wrap16
        self.gone = []

    def resize(self, n):
        # the C slots outlive their memory: removed and added again they
        # come back empty but with their old stamps, which the victim choice
        # still compares
        while len(self.slots) > n:
            page, stamp = self.slots.pop()
            self.gone.append(stamp)
            if page is not None:
                del self.index[page]
        while len(self.slots) < n:
            self.slots.append([None, self.gone.pop() if self.gone else 0])

    def flush(self):
        for slot in self.slots:
            slot[0] = None
        self.index.clear()

    def touch(self, page):
        """True on a miss"""
        self.clock += 1
        i = self.index.get(page)
        if i is not None:
            self.slots[i][1] = self.clock
            return False
        victim = 0
        if self.wrap16:
            older = lambda a, b: ((a - b + 0x8000) & 0xFFFF) - 0x8000 < 0
            for k, (p, stamp) in enumerate(self.slots):
                if p is None or older(stamp & 0xFFFF, self.slots[victim][1] & 0xFFFF):
                    victim = k
        else:
            for k, (p, stamp) in enumerate(self.slots):
                if p is None:
                    victim = k
                    break
                if stamp < self.slots[victim][1]:
                    victim = k
        old = self.slots[victim][0]
        if old is not None:
            del self.index[old]
        self.slots[victim] = [page, self.clock]
        self.index[page] = victim
        return True


def replay(trace, lumps, layout=None, count_from_frame=1, wrap16=False):
    """SD reads by (lump, reader) during play; layout(name, offset) -> pos"""
    starts = [p for p, _, _ in lumps]
    pager = Pager(wrap16)
    frame = 0
    misses = collections.Counter()
    total_paged = 0

    def lump_of(pos):
        i = bisect.bisect_right(starts, pos) - 1
        return lumps[i] if i >= 0 else (0, 0, "<header>")

    for t, rfor, pos, length in trace:
        if t == 0:
            frame = pos
            continue
        if t == 3:
            pager.resize(pos)
            continue
        if t == 4:
            pager.flush()
            continue
        if t == 5:
            continue
        lp, _, name = lump_of(pos)
        if layout:
            new = layout(name, pos - lp, length)
            if isinstance(new, tuple):
                pos, length = new
            elif new is not None:
                pos = new
        if t == 1:
            first, last = pos // PAGE, (pos + length - 1) // PAGE
            for page in range(first, last + 1):
                if pager.touch(page):
                    total_paged += 1
                    if frame >= count_from_frame:
                        misses[(name, FOR.get(rfor, rfor))] += 1
        elif t == 2 and frame >= count_from_frame:
            misses[(name, FOR.get(rfor, rfor))] += (length + PAGE - 1) // PAGE
    return misses, frame, total_paged


def report(label, misses, frames):
    total = sum(misses.values())
    by_lump = collections.Counter()
    by_for = collections.Counter()
    for (name, f), n in misses.items():
        key = (
            "E1MxSEC"
            if name.endswith("SEC")
            else "E1MxSGT" if name.endswith("SGT") else name
        )
        if key.startswith("DS"):
            key = "DS* sounds"
        by_lump[key] += n
        by_for[f] += n
    print(
        "%s: %.2f SD reads/frame (%d in %d frames); %s"
        % (
            label,
            total / max(frames, 1),
            total,
            frames,
            ", ".join(
                "%s %d%%" % (f, 100 * n // max(total, 1))
                for f, n in by_for.most_common()
            ),
        )
    )
    for name, n in by_lump.most_common(10):
        print("   %-12s %6d  %4.1f%%" % (name, n, 100 * n / max(total, 1)))


if __name__ == "__main__":
    lumps, _ = read_wad(sys.argv[1])
    for path in sys.argv[2:]:
        trace = list(read_trace(path))
        for wrap in (True, False):
            misses, frames, total = replay(trace, lumps, wrap16=wrap)
            label = "%s %s" % (
                path.split("/")[-1],
                "as the engine (16-bit stamps)" if wrap else "true LRU",
            )
            print("%s: all paged misses %d" % (label, total))
            report(label, misses, frames)
