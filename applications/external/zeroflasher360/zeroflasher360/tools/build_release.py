#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build both firmware packages from one Git revision. Never publish or deploy."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[2]


def build(app, home, origin):
    if not (home / "current").is_dir():
        raise SystemExit(f"Configure the {origin} SDK in {home} before packaging.")
    subprocess.run(
        ["ufbt"], cwd=app, env=dict(os.environ, UFBT_HOME=str(home)), check=True
    )
    # The official and Momentum storage paths are selected by this SDK define.
    commands = json.loads((app / ".vscode/compile_commands.json").read_text())
    flags = next(
        item["command"].split()
        for item in commands
        if Path(item["file"]).name == "zf_files.c"
    )
    if f"-DFW_ORIGIN_{origin}" not in flags:
        raise SystemExit(f"Unexpected firmware in {home}. Expected {origin}.")
    return (app / "dist/zeroflasher360.fap").read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ofw-home", type=Path, default=Path.home() / ".ufbt-ofw")
    parser.add_argument(
        "--momentum-home", type=Path, default=Path.home() / ".ufbt-momentum"
    )
    args = parser.parse_args()
    revision = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True
    ).strip()
    output = ROOT / "dist/releases" / revision
    if output.exists():
        raise SystemExit(
            f"Packages already exist in {output}. Move them before rebuilding."
        )
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        archive = work / "sources.zip"
        subprocess.run(
            ["git", "archive", "--format=zip", "-o", str(archive), revision],
            cwd=ROOT,
            check=True,
        )
        stage = work / "packages"
        stage.mkdir()
        checksums = []
        with ZipFile(archive) as sources:
            for suffix, origin, home in [
                ("ofw", "Official", args.ofw_home),
                ("momentum", "Momentum", args.momentum_home),
            ]:
                sources.extractall(work / suffix)
                fap = build(work / suffix, home.resolve(), origin)
                name = f"zeroflasher360-{suffix}.fap"
                (stage / name).write_bytes(fap)
                checksums.append(f"{hashlib.sha256(fap).hexdigest()}  {name}\n")
            notices = (
                "ZeroFlasher360 by RaggedBlade\n"
                "Both app builds are distributed under GPL-2.0-only without warranty.\n"
                f"Corresponding source: https://github.com/RaggedBlade/ZeroFlasher360/tree/{revision}\n\n"
                "The flash transport adapts PicoFlasher (GPL-2.0-only).\n"
                "The ECC calculation adapts J-Runner with Extras (MIT).\n"
                "The paths below are relative to the source repository.\n"
            ).encode("utf-8")
            for path in ("picoflasher/AUTHORS", "docs/JRunner-LICENSE.txt", "LICENSE"):
                notices += (
                    f"\n--- {path} ---\n\n".encode("utf-8") + sources.read(path) + b"\n"
                )
            (stage / "NOTICES.txt").write_bytes(notices)
            checksums.append(f"{hashlib.sha256(notices).hexdigest()}  NOTICES.txt\n")
        (stage / "SHA256SUMS.txt").write_bytes("".join(checksums).encode("ascii"))
        stage.rename(output)
    print(f"Built both packages from {revision} in {output}")


if __name__ == "__main__":
    main()
