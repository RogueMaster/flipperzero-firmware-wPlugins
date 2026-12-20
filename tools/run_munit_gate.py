#!/usr/bin/env python3
"""Require a complete munit run, including zero skipped cases."""

import re
import subprocess
import sys


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: run_munit_gate.py TEST_BINARY")
    result = subprocess.run([sys.argv[1]], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    print(result.stdout, end="")
    summary = re.search(r"(\d+) of (\d+) \(100%\) tests successful, (\d+) \(0%\) test skipped\.", result.stdout)
    if result.returncode or not summary or summary.group(1) != summary.group(2) or int(summary.group(3)) != 0:
        raise SystemExit("munit gate failed: tests failed, skipped, or did not finish")


if __name__ == "__main__":
    main()
