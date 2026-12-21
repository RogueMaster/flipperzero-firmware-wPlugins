#!/usr/bin/env python3
"""Check a CryptoPro CSP external gamma set written by Flipper Ultra Entropy.

The app writes /ext/apps_data/ultra_entropy/gamma_<set>/ with
  kpim        the set number, 8 hex characters
  db1/kis_1   records of 36 bytes: 32 random bytes and their CRC-32
  db2/kis_1   (zlib crc32, little-endian); a copy of db1/kis_1
the same layout genkpim makes. This tool checks the layout, every CRC,
that db1 and db2 match and that no 32-byte segment repeats, and prints
the commands that install the set on a Linux server. It never prints
the gamma itself.

Usage: kpim_check.py DIR

Python 3.8+, standard library only. SPDX-License-Identifier: MIT
"""
import argparse
import os
import re
import struct
import sys
import zlib

RECORD = 36
SEGMENT = 32


def check(path):
    """Returns (errors, records, set number)."""
    errors = []
    set_no = None
    kpim = os.path.join(path, "kpim")
    try:
        with open(kpim, "rb") as f:
            raw = f.read()
        if re.fullmatch(rb"[0-9a-fA-F]{8}", raw):
            set_no = raw.decode()
        else:
            errors.append("kpim: expected 8 hex characters, got %r" % raw[:16])
    except OSError as e:
        errors.append("kpim: %s" % e.strerror)

    data = []
    for db in ("db1", "db2"):
        p = os.path.join(path, db, "kis_1")
        try:
            with open(p, "rb") as f:
                data.append(f.read())
        except OSError as e:
            errors.append("%s/kis_1: %s" % (db, e.strerror))
            data.append(None)
    if None in data:
        return errors, 0, set_no
    d1, d2 = data
    if d1 != d2:
        errors.append("db1/kis_1 and db2/kis_1 differ")
    if not d1:
        errors.append("db1/kis_1 is empty")
    if len(d1) % RECORD:
        errors.append(
            "db1/kis_1: %d bytes is not a whole number of %d-byte records"
            % (len(d1), RECORD)
        )
    n = len(d1) // RECORD
    bad = 0
    seen = set()
    repeats = 0
    for i in range(n):
        rec = d1[i * RECORD : (i + 1) * RECORD]
        seg = rec[:SEGMENT]
        if struct.pack("<I", zlib.crc32(seg)) != rec[SEGMENT:]:
            bad += 1
        if seg in seen:
            repeats += 1
        seen.add(seg)
    if bad:
        errors.append("%d of %d records have a wrong CRC" % (bad, n))
    if repeats:
        errors.append("%d segments repeat" % repeats)
    return errors, n, set_no


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    p.add_argument("dir", help="the gamma_<set> directory copied from the SD card")
    args = p.parse_args()
    errors, n, set_no = check(args.dir)
    for e in errors:
        print("ERROR: " + e)
    if errors:
        sys.exit(1)
    print("OK: set %s, %d records, enough for %d keys" % (set_no, n, n // 2))
    print()
    print("On a Linux server with CryptoPro CSP (see the README):")
    print("  sudo mkdir -p /var/opt/cprocsp/dsrf/db1 /var/opt/cprocsp/dsrf/db2")
    print(
        "  sudo cp %s /var/opt/cprocsp/dsrf/db1/"
        % os.path.join(args.dir, "db1", "kis_1")
    )
    print(
        "  sudo cp %s /var/opt/cprocsp/dsrf/db2/"
        % os.path.join(args.dir, "db2", "kis_1")
    )


if __name__ == "__main__":
    main()
