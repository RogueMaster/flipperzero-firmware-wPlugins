#!/usr/bin/env python3
"""Build names_en.bin, the English names the app shows instead of Chinese ones.

    python3 tools/make_names.py tools/names_en.csv files/names_en.bin
        [--timetable files/timetable.bin]

The CSV has the columns name,english: the end stations of the timetable and a few
routes. A name it does not have is spelled in pinyin by the app, for which the
file also holds one syllable per GB2312 character. Those come from pypinyin
(https://github.com/mozillazg/python-pinyin, MIT), which must be installed.
--timetable lists the stations of a timetable that the CSV lacks.

    0   "LBJE"
    4   version (1), bytes per Chinese name, per English name, per syllable
    8   first lead byte, number of rows, characters per row, 0
    12  number of names, 0, uint16 LE each
    16  names, sorted: GB2312, then ASCII, both zero padded
    ..  syllables, zero padded, indexed by the two bytes of the character
"""

import argparse
import csv
import struct

NAME_BYTES = 10
ENGLISH_BYTES = 24
SYLLABLE_BYTES = 6
FIRST_ROW = 0xB0
LAST_ROW = 0xF7
COLS = 94

# The reading in names of places, where it is not the usual one
READINGS = {
    "堡": "pu",
    "蚌": "beng",
    "泊": "bo",
    "藏": "zang",
    "刹": "cha",
    "长": "chang",
    "朝": "chao",
    "重": "chong",
    "坻": "di",
    "都": "du",
    "佛": "fo",
    "涡": "guo",
    "珲": "hun",
    "乐": "le",
    "勒": "le",
    "棱": "ling",
    "六": "liu",
    "牟": "mu",
    "仇": "qiu",
    "什": "shi",
    "峙": "shi",
    "宿": "su",
    "厦": "xia",
    "圩": "xu",
    "浚": "xun",
    "曾": "zeng",
}


def read_names(path):
    with open(path, encoding="utf-8-sig", newline="") as table:
        return {r["name"]: r["english"] for r in csv.DictReader(table)}


def padded(text, encoding, size):
    data = text.encode(encoding)
    if len(data) > size:
        raise SystemExit(f"too long: {text}")
    return data.ljust(size, b"\0")


def syllable(char):
    from pypinyin import lazy_pinyin

    text = READINGS.get(char) or lazy_pinyin(char, errors="ignore")
    if isinstance(text, list):
        text = text[0] if text else ""
    return text.replace("v", "u")  # its way to write ü


def pack(names):
    out = [b"LBJE", bytes((1, NAME_BYTES, ENGLISH_BYTES, SYLLABLE_BYTES))]
    out.append(bytes((FIRST_ROW, LAST_ROW - FIRST_ROW + 1, COLS, 0)))
    out.append(struct.pack("<HH", len(names), 0))
    # One byte is kept for the terminating zero
    entries = (
        padded(name, "gb2312", NAME_BYTES)
        + padded(english, "ascii", ENGLISH_BYTES - 1)
        + b"\0"
        for name, english in names.items()
    )
    out.extend(sorted(entries))
    for lead in range(FIRST_ROW, LAST_ROW + 1):
        for trail in range(0xA1, 0xA1 + COLS):
            char = bytes((lead, trail)).decode("gb2312", "ignore")
            out.append(padded(syllable(char) if char else "", "ascii", SYLLABLE_BYTES))
    return b"".join(out)


def stations(path):
    with open(path, "rb") as file:
        table = file.read()
    count = struct.unpack_from("<H", table, 12)[0]
    for i in range(count):
        yield table[16 + i * NAME_BYTES :][:NAME_BYTES].rstrip(b"\0").decode("gb2312")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("names")
    parser.add_argument("output")
    parser.add_argument(
        "--timetable", help="table whose stations should all have a name"
    )
    args = parser.parse_args()

    names = read_names(args.names)
    data = pack(names)
    with open(args.output, "wb") as out:
        out.write(data)
    print(f"{len(names)} names, {len(data)} bytes")
    if args.timetable:
        missing = [name for name in stations(args.timetable) if name not in names]
        print("no English name:", " ".join(missing) or "none")


if __name__ == "__main__":
    main()
