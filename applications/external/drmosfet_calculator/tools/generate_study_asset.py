"""Deterministic asset generator: 78 lessons * 2 locales * 3 text records.
Authoring text is maintained in study.h and study_uses.h, not duplicated in RAM.
Use --check in CI to reject stale packaged assets.
"""

import argparse, ast, re, struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
Q = r'"(?:[^"\\]|\\.)*"'
PAIR = r"\s*,\s*"
RECORDS = 468
MAX_RECORD = 256


def fnv(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def strings():
    lessons = re.findall(
        r"STUDY_TEXT\(("
        + Q
        + ")"
        + PAIR
        + "("
        + Q
        + ")"
        + PAIR
        + "("
        + Q
        + ")"
        + PAIR
        + "("
        + Q
        + ")"
        + r"\)",
        (ROOT / "study.h").read_text(),
    )
    uses = re.findall(
        r"^\s*\{(" + Q + ")" + PAIR + "(" + Q + r")\},$",
        (ROOT / "study_uses.h").read_text(),
        re.M,
    )
    assert len(lessons) == len(uses) == 78, (len(lessons), len(uses))
    result = []
    for l, u in zip(lessons, uses):
        for loc in range(2):
            for token in (l[loc], l[loc + 2], u[loc]):
                p = ast.literal_eval(token).encode("ascii") + b"\0"
                assert 1 < len(p) <= MAX_RECORD and b"\0" not in p[:-1]
                result.append(p)
    assert len(result) == RECORDS
    return result


def build():
    records = strings()
    start = 16 + 12 * len(records)
    off = start
    index = []
    for p in records:
        index.append(struct.pack("<IHHI", off, len(p), 0, fnv(p)))
        off += len(p)
    return (
        struct.pack("<4sHHII", b"DMS1", 1, len(records), off, 0)
        + b"".join(index)
        + b"".join(records)
    )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    data = build()
    p = ROOT / "assets" / "study.bin"
    if args.check:
        assert p.read_bytes() == data, "Asset out of date; regenerate"
    else:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    print(
        f"{RECORDS} records, {sum(map(len,strings()))} text bytes, {len(data)} asset bytes"
    )


if __name__ == "__main__":
    main()
