"""Run all host suites in separate processes without a connected device."""

import os
from pathlib import Path
import subprocess
import sys


def main():
    root = Path(__file__).resolve().parent
    suites = sorted(root.glob("test_*.py"))
    if not suites:
        raise SystemExit("No test suites found")
    env = dict(os.environ, SANITIZE="1", UBSAN_OPTIONS="halt_on_error=1")
    for suite in suites:
        print(f"Running {suite.name}", flush=True)
        subprocess.run([sys.executable, suite.name], cwd=root, env=env, check=True)
    print(f"Passed {len(suites)} suites")


if __name__ == "__main__":
    main()
