#!/usr/bin/env python3
"""Package tested device images and exact build provenance; never flash hardware."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", required=True)
    args = parser.parse_args()
    spec = json.loads((ROOT / "release.json").read_text())
    if args.tag != "v" + spec["version"] or not re.fullmatch(
        r"v\d+\.\d+\.\d+", args.tag
    ):
        parser.error("Tag must match release.json version")
    sha = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True
    ).strip()
    tags = subprocess.check_output(
        ["git", "tag", "--points-at", "HEAD"], cwd=ROOT, text=True
    ).splitlines()
    if args.tag not in tags:
        parser.error("Requested tag must point to HEAD")
    variants = (
        ["wifi", "wifi_legacy"]
        if spec["project"] == "fz-wifi"
        else ["flipper-" + spec["firmware_sdk"]]
    )
    output = ROOT / "release-dist"
    output.mkdir(exist_ok=True)
    for variant in variants:
        data = {
            name: (ROOT / name).read_bytes()
            for name in ["README.md", "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md"]
        }
        for notice in sorted((ROOT / "third_party").rglob("*")):
            if notice.is_file():
                data[notice.relative_to(ROOT).as_posix()] = notice.read_bytes()
        if spec["project"] == "fz-wifi":
            build = ROOT / ".pio/build" / variant
            original = json.loads((build / "flasher_args.json").read_text())
            mapping = {
                "bootloader": "bootloader.bin",
                "app": "firmware.bin",
                "partition-table": "partitions.bin",
            }
            offsets = {}
            for key, name in mapping.items():
                data[name] = (build / name).read_bytes()
                offsets[original[key]["offset"]] = name
            manifest = {
                "chip": "esp32s2",
                "after": "no_reset",
                "flash_files": offsets,
                "write_flash_args": original["write_flash_args"],
            }
            data["flash-manifest.json"] = (
                json.dumps(manifest, indent=2) + "\n"
            ).encode()
            command = "python -m esptool --chip esp32s2 --port YOUR_PORT --after no_reset write_flash "
            command += " ".join(manifest["write_flash_args"]) + " "
            command += " ".join(f"{offset} {name}" for offset, name in offsets.items())
            data["INSTALL.txt"] = (
                command
                + "\n\nUse BOOT+RESET to enter download mode. After flashing, press RESET without BOOT.\n"
            ).encode()
        else:
            source = ROOT / "dist/fz_wifi_companion.fap"
            data[source.name] = source.read_bytes()
            data["INSTALL.txt"] = (
                "Copy fz_wifi_companion.fap to /ext/apps/GPIO on Flipper with qFlipper.\n"
                "Built for official firmware "
                + spec["firmware_sdk"]
                + "; rebuild for a different API version.\n"
            ).encode()
        data["component.json"] = (
            json.dumps(
                {**spec, "tag": args.tag, "commit": sha, "variant": variant}, indent=2
            )
            + "\n"
        ).encode()
        data["SHA256SUMS"] = "".join(
            hashlib.sha256(value).hexdigest() + "  " + name + "\n"
            for name, value in sorted(data.items())
        ).encode()
        path = output / f'{spec["project"]}-{args.tag}-{variant}.zip'
        with zipfile.ZipFile(path, "x", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, value in sorted(data.items()):
                archive.writestr(
                    zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0)),
                    value,
                    compress_type=zipfile.ZIP_DEFLATED,
                )
        path.with_name(path.name + ".sha256").write_text(
            hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n"
        )
        print(path)


if __name__ == "__main__":
    main()
