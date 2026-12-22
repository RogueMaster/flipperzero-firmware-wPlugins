"""Generate build identity for C firmware; also usable by the companion's uFBT build."""

import argparse
import csv
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import subprocess


def git(root, *args):
    try:
        result = subprocess.run(
            ["git", "-c", "safe.directory=" + root.as_posix(), "-C", str(root), *args],
            capture_output=True,
            text=True,
            timeout=10,
            check=True,
        )
        return result.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return None


def identity(root, sdk_symbols=None):
    revision = git(root, "rev-parse", "--short=12", "HEAD")
    status = git(root, "status", "--porcelain", "--untracked-files=normal")
    if not revision or not re.fullmatch(r"[0-9a-f]{12,40}", revision):
        revision = "unknown"
    state = (
        "unknown"
        if revision == "unknown" or status is None
        else "dirty" if status else "clean"
    )
    description = git(root, "describe", "--always", "--tags", "--abbrev=12")
    description = re.sub(r"[^A-Za-z0-9_.+-]", "-", description or revision)[:31]
    api = "unknown"
    if sdk_symbols:
        with Path(sdk_symbols).open(newline="", encoding="utf-8") as source:
            for row in csv.reader(source):
                if (
                    len(row) >= 3
                    and row[0] == "Version"
                    and re.fullmatch(r"\d+\.\d+", row[2])
                ):
                    api = row[2]
                    break
    return dict(
        GIT=revision,
        VERSION=description,
        STATE=state,
        UTC=datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ"),
        API=api,
    )


def write_info(output, values):
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    text = "/* Generated at build time; do not commit. */\n#pragma once\n"
    text += "".join(
        "#define FW_BUILD_" + key + " " + json.dumps(value) + "\n"
        for key, value in values.items()
    )
    output.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--sdk-symbols", type=Path)
    args = parser.parse_args()
    write_info(args.output, identity(args.project.resolve(), args.sdk_symbols))
