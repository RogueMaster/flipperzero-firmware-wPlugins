#!/usr/bin/env python3
"""Require a complete munit run, including zero skipped cases."""

import os
from pathlib import Path
import tempfile
import re
import subprocess
import sys


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: run_munit_gate.py TEST_BINARY")
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "vectors"
        result = subprocess.run(
            [sys.argv[1], "--no-fork"],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            env=dict(os.environ, SEADER_VECTOR_LOG=str(log)),
        )
        opened = set(log.read_text().splitlines()) if log.exists() else set()
    print(result.stdout, end="")
    summary = re.search(
        r"(\d+) of (\d+) \(100%\) tests successful, (\d+) \(0%\) test skipped\.",
        result.stdout,
    )
    if (
        result.returncode
        or not summary
        or summary.group(1) != summary.group(2)
        or int(summary.group(3)) != 0
    ):
        raise SystemExit("munit gate failed: tests failed, skipped, or did not finish")

    if Path(sys.argv[1]).name == "seader_tests":
        expected = {str(path) for path in Path("lib/host_tests/vectors").iterdir()}
        if opened != expected:
            raise SystemExit(
                f"Vector opens differ from inventory: {sorted(expected ^ opened)}"
            )
        print(f"{len(opened)} conversation vectors opened by the passing suite")


if __name__ == "__main__":
    main()
