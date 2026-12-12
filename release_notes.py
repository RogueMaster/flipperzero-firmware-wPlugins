#!/usr/bin/env python3
"""Print one version's bullets from changelog.md: release_notes.py v0.5.0 [changelog.md]."""
import pathlib
import sys


def section(text, version):
    want = version if version.startswith("v") else f"v{version}"
    lines, inside = [], False
    for line in text.splitlines():
        if line.rstrip() == f"{want}:":
            inside = True
        elif inside and line.rstrip().endswith(":") and line.startswith("v"):
            break
        elif inside:
            lines.append(line)
    body = "\n".join(lines).strip()
    if not body:
        sys.exit(f"changelog.md has no {want} section")
    return body


if __name__ == "__main__":
    path = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "changelog.md")
    print(section(path.read_text(), sys.argv[1]))
