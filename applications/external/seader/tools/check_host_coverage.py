#!/usr/bin/env python3
"""Fail CI if important host-testable logic loses meaningful coverage."""

import json
from pathlib import Path
import subprocess
import sys


def main():
    if len(sys.argv) < 4:
        raise SystemExit("usage: check_host_coverage.py BINARY PROFDATA SOURCE...")
    binary, profile, *sources = sys.argv[1:]
    raw = subprocess.check_output(
        [
            "llvm-cov",
            "export",
            binary,
            f"-instr-profile={profile}",
            "-summary-only",
            *sources,
        ]
    )
    report = json.loads(raw)["data"][0]
    files = {Path(row["filename"]).name: row["summary"] for row in report["files"]}
    expected = {Path(source).name for source in sources}
    if len(expected) != len(sources):
        raise SystemExit("Coverage sources have duplicate basenames")
    if set(files) != expected:
        raise SystemExit(f"Coverage sources missing: {sorted(expected - set(files))}")
    for name, summary in sorted(files.items()):
        lines = summary["lines"]
        branches = summary["branches"]
        if lines["count"] == 0:
            raise SystemExit(f"{name}: no executable lines")
        if lines["percent"] < 75 or (branches["count"] and branches["percent"] < 50):
            raise SystemExit(
                f"{name}: coverage below 75% lines / 50% branches: "
                f"{lines['percent']:.1f}% / {branches['percent']:.1f}%"
            )
    totals = report["totals"]
    line_rate = totals["lines"]["percent"]
    branch_rate = totals["branches"]["percent"]
    print(f"Coverage: {line_rate:.1f}% lines, {branch_rate:.1f}% branches")
    if line_rate < 85 or branch_rate < 65:
        raise SystemExit("Total coverage below 85% lines / 65% branches")


if __name__ == "__main__":
    main()
