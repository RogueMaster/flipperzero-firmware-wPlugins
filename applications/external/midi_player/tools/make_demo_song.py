#!/usr/bin/env python3
"""Generate resources/songs/ode_to_joy.mid.

The melody is Beethoven's "Ode to Joy" (1824), which is in the public domain.
The arrangement was written for this app.
"""

import struct
from pathlib import Path

TICKS_PER_QUARTER = 96
EIGHTH = TICKS_PER_QUARTER // 2
TEMPO_BPM = 132
OUTPUT = Path(__file__).parent.parent / "resources" / "songs" / "ode_to_joy.mid"

# (note, length in eighths)
E, F, G, D, C, LOW_G = 76, 77, 79, 74, 72, 67
PHRASE = [(n, 2) for n in (E, E, F, G, G, F, E, D, C, C, D, E)]
OPEN_END = [(E, 3), (D, 1), (D, 4)]
CLOSED_END = [(D, 3), (C, 1), (C, 4)]
BRIDGE = [
    (D, 2),
    (D, 2),
    (E, 2),
    (C, 2),
    (D, 2),
    (E, 1),
    (F, 1),
    (E, 2),
    (C, 2),
    (D, 2),
    (E, 1),
    (F, 1),
    (E, 2),
    (D, 2),
    (C, 2),
    (D, 2),
    (LOW_G, 4),
]
MELODY = PHRASE + OPEN_END + PHRASE + CLOSED_END + BRIDGE + PHRASE + CLOSED_END

# One chord per half bar
C_MAJOR, G_MAJOR, A_MINOR = (48, 52, 55), (43, 47, 50), (45, 48, 52)
CHORDS_OPEN = [C_MAJOR, C_MAJOR, G_MAJOR, G_MAJOR, C_MAJOR, C_MAJOR, C_MAJOR, G_MAJOR]
CHORDS_CLOSED = CHORDS_OPEN[:6] + [G_MAJOR, C_MAJOR]
CHORDS_BRIDGE = [G_MAJOR, C_MAJOR, G_MAJOR, C_MAJOR, G_MAJOR, A_MINOR, G_MAJOR, G_MAJOR]
CHORDS = CHORDS_OPEN + CHORDS_CLOSED + CHORDS_BRIDGE + CHORDS_CLOSED


def varlen(value):
    output = [value & 0x7F]
    while value := value >> 7:
        output.insert(0, (value & 0x7F) | 0x80)
    return bytes(output)


def track(events):
    """Build a track chunk from (tick, order, message) events."""
    data = b""
    previous = 0
    for tick, _, message in sorted(events):
        data += varlen(tick - previous) + message
        previous = tick
    data += b"\x00\xff\x2f\x00"
    return b"MTrk" + struct.pack(">I", len(data)) + data


def note(channel, start, length, pitch, velocity):
    # At the same tick, notes end before new ones start
    return [
        (start, 1, bytes([0x90 | channel, pitch, velocity])),
        (start + length, 0, bytes([0x80 | channel, pitch, 0])),
    ]


def main():
    tempo = (60_000_000 // TEMPO_BPM).to_bytes(3, "big")
    tempo_track = [(0, 0, b"\xff\x51\x03" + tempo)]

    melody_track = [(0, 0, bytes([0xC0, 0]))]
    tick = 0
    for pitch, eighths in MELODY:
        length = eighths * EIGHTH
        melody_track += note(0, tick, length * 9 // 10, pitch, 112)
        tick += length

    chord_track = [(0, 0, bytes([0xC1, 48]))]
    for index, chord in enumerate(CHORDS):
        for pitch in chord:
            chord_track += note(1, index * 4 * EIGHTH, 4 * EIGHTH - 6, pitch, 72)

    assert tick == len(CHORDS) * 4 * EIGHTH, "melody and chords differ in length"

    header = b"MThd" + struct.pack(">IHHH", 6, 1, 3, TICKS_PER_QUARTER)
    OUTPUT.write_bytes(
        header + track(tempo_track) + track(melody_track) + track(chord_track)
    )
    print(f"Wrote {OUTPUT} ({OUTPUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
