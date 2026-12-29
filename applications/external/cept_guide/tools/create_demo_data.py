#!/usr/bin/env python3
"""Generate fictional data for a CEPT Guide interface test."""

import argparse
from pathlib import Path

from import_cept import (
    BandRow,
    Country,
    ProfileField,
    SD_DATA_FOLDER,
    atomic_write,
    package,
)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sd_root", type=Path, help="empty staging directory")
    args = parser.parse_args()
    target = args.sd_root / SD_DATA_FOLDER / "cept.dat"
    if target.exists():
        parser.error(f"{target} already exists. Use a fresh staging directory.")

    demo = Country("Demo Territory", 1, 1, "Fictional test data")
    demo.fields = [
        ProfileField(
            "Licence class", "", ["Full licence", "Novice licence", "Entry licence"]
        ),
        ProfileField(
            "Short-term call sign prefix", "", ["LAB1/ North\nLAB2/ South"] * 3
        ),
    ]
    demo.bands = [
        BandRow("20 m", "14.010 - 14.020 MHz", ["DEMO CW [1]"] * 3, 1),
        BandRow("20 m", "14.020 - 14.030 MHz", ["DEMO SSB [1]"] * 3, 1),
        BandRow("2 m", "144.010 - 144.030 MHz", ["DEMO FM [1]"] * 3, 1),
    ]
    demo.notes[1] = ["Fictional values for checking the interface only."]
    atomic_write(target, package("2026-12-20", "CEPT Guide demonstration data", [demo]))
    print(target)


if __name__ == "__main__":
    main()
