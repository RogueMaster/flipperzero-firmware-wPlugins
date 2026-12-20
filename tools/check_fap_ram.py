#!/usr/bin/env python3
"""Check loaded ELF sections, excluding debug and package metadata."""

import argparse
from pathlib import Path
import subprocess


SECTIONS = (".text", ".rodata", ".data", ".bss")
LIMITS = {
    "normal": {
        "seader": 84 * 1024,
        "plugin_hf": 8 * 1024,
        "plugin_uhf": 10 * 1024,
        "plugin_usb_sam_reader": 5 * 1024,
        "plugin_wiegand": 2 * 1024,
    },
    "diagnostic": {"seader": 94 * 1024},
}


def loaded_bytes(path, size_tool):
    output = subprocess.check_output([size_tool, "-A", str(path)], text=True)
    sizes = {}
    for line in output.splitlines():
        fields = line.split()
        if len(fields) >= 2 and fields[0] in SECTIONS:
            sizes[fields[0]] = int(fields[1])
    if ".text" not in sizes:
        raise ValueError(f"{path}: missing .text section")
    for section in SECTIONS:
        sizes.setdefault(section, 0)
    return sizes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("variant", choices=tuple(LIMITS))
    parser.add_argument("--elf-dir", type=Path, default=Path("dist/debug"))
    parser.add_argument("--size-tool", default="arm-none-eabi-size")
    parser.add_argument("--nm-tool", default="arm-none-eabi-nm")
    args = parser.parse_args()

    failed = False
    for app, limit in LIMITS[args.variant].items():
        path = args.elf_dir / f"{app}_d.elf"
        sizes = loaded_bytes(path, args.size_tool)
        total = sum(sizes.values())
        print(f"{args.variant} {app}: {total} / {limit} bytes {sizes}")
        failed |= total > limit
    if failed:
        raise SystemExit("Loaded-section budget exceeded")

    symbols = {
        fields[-1]
        for line in subprocess.check_output(
            [args.nm_tool, str(args.elf_dir / "seader_d.elf")], text=True).splitlines()
        if len(fields := line.split()) >= 3 and fields[-2] != "U"
    }
    if "seader_trace" in symbols:
        raise SystemExit("Trace logging must be explicitly enabled outside CI builds")
    resource_enabled = "seader_resource_instrumentation_checkpoint" in symbols
    if resource_enabled != (args.variant == "diagnostic"):
        raise SystemExit("Resource instrumentation does not match the build variant")


if __name__ == "__main__":
    main()
