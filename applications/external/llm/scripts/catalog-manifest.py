#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris

"""Prints the manifest.yml of the application for the catalog of the Flipper.

Usage: scripts/catalog-manifest.py [commit]

The catalog builds the application at that commit, origin/main if none is given: it has to be on
GitHub. The changelog is the one of the releases, without the Markdown that the catalog refuses.
The screenshots are the ones of the readme, which the catalog wants as qFlipper saves them.
"""

import re
import subprocess
import sys

ORIGIN = "https://github.com/goabonga/flipper-llm.git"
DESCRIPTION = "docs/catalog/description.md"
SCREENSHOTS = "docs/screenshots"


def git(*args: str) -> str:
    return subprocess.run(
        ["git", *args], check=True, capture_output=True, text=True
    ).stdout


def changelog(text: str) -> list[str]:
    """The lines of a CHANGELOG.md of multicz, as the catalog wants them"""
    lines = []
    for line in text.splitlines():
        if version := re.match(r"## \[(\d+\.\d+)\.\d+\]", line):
            lines += ["", f"v{version[1]}:"] if lines else [f"v{version[1]}:"]
        elif lines and line.startswith("- "):
            # Without the hash of the commit, nor what is left of inline code.
            lines.append(re.sub(r" \(`[0-9a-f]+`\)$", "", line).replace("`", ""))
    return lines


def main() -> None:
    commit = git(
        "rev-parse", "--verify", f"{(sys.argv[1:] or ['origin/main'])[0]}^{{commit}}"
    ).strip()
    files = git("ls-tree", "--name-only", commit, f"{SCREENSHOTS}/").splitlines()
    screenshots = [file for file in files if file.endswith(".png")]
    if not screenshots:
        raise SystemExit(
            f"no screenshot in {SCREENSHOTS} at {commit[:7]}: take them with qFlipper"
        )
    # The first release writes it.
    released = git("ls-tree", "--name-only", commit, "CHANGELOG.md")
    lines = changelog(git("show", f"{commit}:CHANGELOG.md")) if released else []
    if not lines:
        raise SystemExit(f"no release in CHANGELOG.md at {commit[:7]}")

    print("sourcecode:\n  type: git\n  location:")
    print(f"    origin: {ORIGIN}\n    commit_sha: {commit}")
    print(f'description: "@{DESCRIPTION}"')
    print("changelog: |")
    print("\n".join(f"  {line}".rstrip() for line in lines))
    print("screenshots:")
    print("\n".join(f"  - {file}" for file in screenshots))


if __name__ == "__main__":
    main()
