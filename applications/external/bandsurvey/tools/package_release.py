#!/usr/bin/env python3
"""Create a release ZIP from the explicit public source list and tested FAP."""

import argparse
import hashlib
import io
import os
from pathlib import Path
import re
import stat
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]
FAP_PATH = "build/bandsurvey.fap"
SOURCE_FILES = (
    ".gitignore",
    "LICENSE",
    "README.md",
    "device/application.fam",
    "device/bandsurvey.c",
    "device/icon.png",
    "device/survey.c",
    "device/survey.h",
    "device_tests/test_survey.c",
    "docs/format.md",
    "docs/screenshots/incomplete.png",
    "docs/screenshots/ready.png",
    "docs/screenshots/recording.png",
    "docs/screenshots/report.png",
    "docs/screenshots/saved.png",
    "docs/usage.md",
    "host/__init__.py",
    "host/analysis.py",
    "host/reader.py",
    "host/report.py",
    "host/survey.py",
    "host/test_survey.py",
    "tools/build_fap.py",
    "tools/package_release.py",
)


def require_no_symlink(path):
    for component in (path, *path.parents):
        if component.is_symlink():
            raise ValueError(f"Symbolic link in path: {component}")


def read_regular(path):
    require_no_symlink(path)
    if not stat.S_ISREG(path.stat().st_mode):
        raise ValueError(f"Expected a regular file: {path}")
    return path.read_bytes()


def package(root, output, expected_sha256):
    root = root.absolute()
    output = output.absolute()
    require_no_symlink(output)
    if output.suffix.lower() != ".zip":
        raise ValueError("Output must have a .zip extension")
    if output.exists():
        raise FileExistsError(f"Output already exists: {output}")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", expected_sha256):
        raise ValueError(
            "Pass the expected tested FAP SHA-256 as 64 hexadecimal digits"
        )

    fap = read_regular(root / FAP_PATH)
    digest = hashlib.sha256(fap).hexdigest()
    if digest != expected_sha256.lower():
        raise ValueError(
            f"Production FAP checksum differs from the tested SHA-256: {digest}"
        )
    entries = {name: read_regular(root / name) for name in SOURCE_FILES}
    entries["bandsurvey.fap"] = fap

    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:
        for name, data in sorted(entries.items()):
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = (stat.S_IFREG | 0o644) << 16
            archive.writestr(
                info, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9
            )
    content = buffer.getvalue()
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb",
            dir=output.parent,
            prefix=".bandsurvey-release-",
            suffix=".tmp",
            delete=False,
        ) as stream:
            temporary = Path(stream.name)
            if stream.write(content) != len(content):
                raise OSError("Short ZIP write")
            stream.flush()
            os.fsync(stream.fileno())
        require_no_symlink(output)
        os.link(temporary, output, follow_symlinks=False)
    finally:
        if temporary is not None:
            temporary.unlink()
    print(
        f"Created {output} with {len(entries)} files and verified FAP SHA-256 {digest}"
    )
    print(f"ZIP SHA-256 {hashlib.sha256(content).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True, help="new ZIP file")
    parser.add_argument(
        "--sha256",
        required=True,
        help="independently verified SHA-256 of build/bandsurvey.fap",
    )
    args = parser.parse_args()
    try:
        package(ROOT, args.output, args.sha256)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Packaging stopped: {error}\n")


if __name__ == "__main__":
    main()
