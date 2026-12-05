"""Generate helpers/ss_samples.c: example remote presses with made-up keys.

Pulse layouts mirror the encoders in flipperzero-firmware 1.4.3:
  lib/subghz/protocols/princeton.c  get_upload, lines 113-148
  lib/subghz/protocols/keeloq.c     get_upload, lines 198-255
The decoders below mirror the feed functions in the same files.

Usage:
  py tools/make_samples.py          write the C file
  py tools/make_samples.py --check  decode every sample and compare the C file
"""

import sys
from pathlib import Path

OUTPUT = Path(__file__).resolve().parent.parent / "helpers" / "ss_samples.c"
FRAME_REPEATS = 3
PULSES_PER_LINE = 12

PRINCETON_BITS = 24
PRINCETON_TE = 390
PRINCETON_LONG = 1170
PRINCETON_DELTA = 300
PRINCETON_GUARD = 30 * PRINCETON_TE

KEELOQ_BITS = 64
KEELOQ_SHORT = 400
KEELOQ_LONG = 800
KEELOQ_DELTA = 140
KEELOQ_PREAMBLE_PAIRS = 11


def reverse_bits(value, count):
    return int(format(value, f"0{count}b")[::-1], 2)


def bits_msb_first(key, count):
    return [(key >> (count - 1 - i)) & 1 for i in range(count)]


def princeton_pulses(key):
    frame = []
    for bit in bits_msb_first(key, PRINCETON_BITS):
        high, low = (3, 1) if bit else (1, 3)
        frame += [high * PRINCETON_TE, -low * PRINCETON_TE]
    frame += [PRINCETON_TE, -PRINCETON_GUARD]
    # The decoder only starts after a guard gap, as in a real burst.
    return [-PRINCETON_GUARD] + frame * FRAME_REPEATS


def keeloq_key(button, serial, hop):
    return reverse_bits((button << 60) | (serial << 32) | hop, KEELOQ_BITS)


def keeloq_pulses(key):
    frame = [KEELOQ_SHORT, -KEELOQ_SHORT] * KEELOQ_PREAMBLE_PAIRS
    frame += [KEELOQ_SHORT, -10 * KEELOQ_SHORT]
    for bit in bits_msb_first(key, KEELOQ_BITS):
        frame += [KEELOQ_SHORT, -KEELOQ_LONG] if bit else [KEELOQ_LONG, -KEELOQ_SHORT]
    frame += [KEELOQ_SHORT, -KEELOQ_LONG]  # status bit
    frame += [KEELOQ_SHORT, -40 * KEELOQ_SHORT]
    return frame * FRAME_REPEATS


def near(value, target, tolerance):
    return abs(value - target) < tolerance


def decode_princeton(pulses):
    """Return the key once two identical frames arrive in a row, like the firmware."""
    started, high, bits, last = False, None, [], None
    for pulse in pulses:
        duration = abs(pulse)
        if not started:
            started = pulse < 0 and near(
                duration, PRINCETON_TE * 36, PRINCETON_DELTA * 36
            )
            bits = []
        elif pulse > 0:
            high = duration
        elif duration >= PRINCETON_LONG * 2:
            if len(bits) == PRINCETON_BITS:
                key = int("".join(map(str, bits)), 2)
                if key and key == last:
                    return key
                last = key
            bits = []
        elif near(high, PRINCETON_TE, PRINCETON_DELTA) and near(
            duration, PRINCETON_LONG, PRINCETON_DELTA * 3
        ):
            bits.append(0)
        elif near(high, PRINCETON_LONG, PRINCETON_DELTA * 3) and near(
            duration, PRINCETON_TE, PRINCETON_DELTA
        ):
            bits.append(1)
        else:
            started = False
    return None


def decode_keeloq(pulses):
    preamble, in_data, high, bits = 0, False, None, []
    for pulse in pulses:
        duration = abs(pulse)
        if pulse > 0:
            high = duration
            if not in_data:
                preamble = (
                    preamble + 1 if near(duration, KEELOQ_SHORT, KEELOQ_DELTA) else 0
                )
        elif not in_data:
            if near(duration, KEELOQ_SHORT, KEELOQ_DELTA):
                continue
            in_data = preamble > 2 and near(
                duration, KEELOQ_SHORT * 10, KEELOQ_DELTA * 10
            )
            preamble, bits = 0, []
        elif duration >= KEELOQ_SHORT * 2 + KEELOQ_DELTA:
            if KEELOQ_BITS <= len(bits) <= KEELOQ_BITS + 2:
                return int("".join(map(str, bits[:KEELOQ_BITS])), 2)
            in_data = False
        elif near(high, KEELOQ_SHORT, KEELOQ_DELTA) and near(
            duration, KEELOQ_LONG, KEELOQ_DELTA * 2
        ):
            bits.append(1)
        elif near(high, KEELOQ_LONG, KEELOQ_DELTA * 2) and near(
            duration, KEELOQ_SHORT, KEELOQ_DELTA
        ):
            bits.append(0)
        else:
            in_data = False
    return None


GATE_PRESS_1 = keeloq_key(button=0x2, serial=0x0123456, hop=0x1A2B3C4D)
GATE_PRESS_2 = keeloq_key(button=0x2, serial=0x0123456, hop=0x9E8F7061)

# (C name, menu title, key, encoder, decoder)
SAMPLES = [
    ("light_button_a", "Light remote: A", 0xA5C3F1, princeton_pulses, decode_princeton),
    ("light_button_b", "Light remote: B", 0xA5C3F2, princeton_pulses, decode_princeton),
    (
        "gate_press_1",
        "Gate remote: press 1",
        GATE_PRESS_1,
        keeloq_pulses,
        decode_keeloq,
    ),
    (
        "gate_press_2",
        "Gate remote: press 2",
        GATE_PRESS_2,
        keeloq_pulses,
        decode_keeloq,
    ),
]


def render_c():
    lines = [
        "/* Generated by tools/make_samples.py. Do not edit by hand.",
        " * The keys are made up and belong to no real remote. */",
        '#include "ss_samples.h"',
        "",
        "#define COUNT_OF_PULSES(array) (sizeof(array) / sizeof((array)[0]))",
        "",
        "/* clang-format off */",
    ]
    for name, _, key, encode, _ in SAMPLES:
        pulses = encode(key)
        lines.append(f"static const int32_t {name}[] = {{")
        for i in range(0, len(pulses), PULSES_PER_LINE):
            lines.append(
                "    " + ", ".join(map(str, pulses[i : i + PULSES_PER_LINE])) + ","
            )
        lines += ["};", ""]
    lines.append("static const SsSample samples[] = {")
    for name, title, *_ in SAMPLES:
        lines.append(f'    {{"{title}", {name}, COUNT_OF_PULSES({name})}},')
    lines += [
        "};",
        "/* clang-format on */",
        "",
        "size_t ss_sample_count(void) {",
        "    return COUNT_OF_PULSES(samples);",
        "}",
        "",
        "const SsSample* ss_sample_get(size_t index) {",
        "    return &samples[index];",
        "}",
        "",
    ]
    return "\n".join(lines)


def check():
    failures = 0
    for name, _, key, encode, decode in SAMPLES:
        decoded = decode(encode(key))
        ok = decoded == key
        failures += not ok
        print(
            f"{'ok  ' if ok else 'FAIL'} {name}: sent {key:X}, decoded {decoded or 0:X}"
        )
    if not OUTPUT.exists() or OUTPUT.read_text(encoding="utf-8") != render_c():
        failures += 1
        print(
            f"FAIL {OUTPUT.name} is missing or out of date, run tools/make_samples.py"
        )
    return failures


if __name__ == "__main__":
    if "--check" in sys.argv:
        sys.exit(1 if check() else 0)
    OUTPUT.write_text(render_c(), encoding="utf-8", newline="\n")
    print(f"Wrote {OUTPUT}")
