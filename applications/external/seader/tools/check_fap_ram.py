#!/usr/bin/env python3
"""Check loaded ELF sections, excluding debug and package metadata."""

import argparse
from pathlib import Path
import platform
import shutil
import subprocess
import sys


SECTIONS = (".text", ".rodata", ".data", ".bss")
LOADER_SECTION_HEADROOM = 1024


def resolve_tool(name):
    found = shutil.which(name)
    if found:
        return found
    toolchains = Path.home() / ".ufbt" / "toolchain"
    for directory in (
        toolchains / "current",
        toolchains / f"{platform.machine()}-{sys.platform}",
    ):
        bundled = directory / "bin" / name
        if bundled.is_file():
            return str(bundled)
    raise FileNotFoundError(f"{name} is missing from PATH and ufbt's toolchain")


LIMITS = {
    "normal": {
        "seader": 80 * 1024,
        "plugin_loclass": 6 * 1024,
        "plugin_hf": 8 * 1024,
        "plugin_snmp": 5 * 1024,
        "plugin_save": 4 * 1024,
        "plugin_uhf": 10 * 1024,
        "plugin_uhf_settings": 2 * 1024,
        "plugin_uhf_scan": 24 * 1024,
        "plugin_usb_sam_reader": 5 * 1024,
        "plugin_wiegand": 2 * 1024,
        "plugin_board_bringup": 2 * 1024,
    },
    "diagnostic": {"seader": 90 * 1024},
}
# One KiB of growth from the measured normal and diagnostic core .text baselines.
MAX_CORE_SECTION = {"normal": 58332, "diagnostic": 63596}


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


def defined_symbols(path, nm_tool):
    return {
        fields[-1]
        for line in subprocess.check_output(
            [nm_tool, str(path)], text=True
        ).splitlines()
        if len(fields := line.split()) >= 3 and fields[-2] != "U"
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("variant", choices=tuple(LIMITS))
    parser.add_argument("--elf-dir", type=Path, default=Path("dist/debug"))
    parser.add_argument("--size-tool", default="arm-none-eabi-size")
    parser.add_argument("--nm-tool", default="arm-none-eabi-nm")
    args = parser.parse_args()

    failed = False
    size_tool = resolve_tool(args.size_tool)
    for app, limit in LIMITS[args.variant].items():
        path = args.elf_dir / f"{app}_d.elf"
        sizes = loaded_bytes(path, size_tool)
        total = sum(sizes.values())
        largest_name, largest_size = max(sizes.items(), key=lambda item: item[1])
        print(
            f"{args.variant} {app}: {total} / {limit} bytes {sizes}; "
            f"largest {largest_name} {largest_size}, loader needs >="
            f"{largest_size + LOADER_SECTION_HEADROOM} contiguous bytes"
        )
        failed |= total > limit
        if app == "seader" and largest_size > MAX_CORE_SECTION[args.variant]:
            print(
                f"{args.variant} core largest section exceeds "
                f"{MAX_CORE_SECTION[args.variant]} bytes",
                file=sys.stderr,
            )
            failed = True
    if failed:
        raise SystemExit("Loaded-section budget exceeded")

    nm_tool = resolve_tool(args.nm_tool)
    symbols = defined_symbols(args.elf_dir / "seader_d.elf", nm_tool)
    if any(name.startswith("asn_DEF_") for name in symbols) or any(
        name in symbols
        for name in ("asn_decode", "der_encode_to_buffer", "OCTET_STRING_fromBuf")
    ):
        raise SystemExit("asn1c runtime or descriptors linked into the core")
    probe = defined_symbols(args.elf_dir / "plugin_snmp_d.elf", nm_tool)
    for name in (
        "seader_snmp_parse_response_view",
        "seader_uhf_snmp_probe_build_next_request",
    ):
        if name in symbols or name not in probe:
            raise SystemExit(f"{name} must reside only in the probe plugin")
    save_symbols = defined_symbols(args.elf_dir / "plugin_save_d.elf", nm_tool)
    if "plugin_save_ep" in symbols or "plugin_save_ep" not in save_symbols:
        raise SystemExit("Save writer must reside only in the save plugin")
    uhf_symbols = defined_symbols(args.elf_dir / "plugin_uhf_d.elf", nm_tool)
    for name in ("seader_uhf_plugin_try_routed_apdu", "seader_uhf_encode_response"):
        if name in symbols or name not in uhf_symbols:
            raise SystemExit(f"{name} must reside only in the UHF plugin")
    settings_symbols = defined_symbols(
        args.elf_dir / "plugin_uhf_settings_d.elf", nm_tool
    )
    if (
        "plugin_uhf_settings_ep" in symbols
        or "plugin_uhf_settings_ep" not in settings_symbols
    ):
        raise SystemExit("UHF settings must reside only in its transient plugin")
    scan_symbols = defined_symbols(args.elf_dir / "plugin_uhf_scan_d.elf", nm_tool)
    for name in (
        "plugin_uhf_scan_ep",
        "seader_uhf_scan_radio_start",
        "seader_uhf_scan_file_finish",
    ):
        if name in symbols or name not in scan_symbols:
            raise SystemExit(f"{name} must reside only in the UHF scan plugin")
    if "seader_trace" in symbols:
        raise SystemExit("Trace logging must be explicitly enabled outside CI builds")
    if "loclass_iclass_calc_div_key" in symbols or "tc_des_cipher_block" in symbols:
        raise SystemExit("Picopass crypto must reside in the loclass plugin")
    plugin_symbols = defined_symbols(args.elf_dir / "plugin_loclass_d.elf", nm_tool)
    if "loclass_iclass_calc_div_key" not in plugin_symbols:
        raise SystemExit("Loclass plugin is missing Picopass diversification")
    resource_enabled = "seader_resource_instrumentation_checkpoint" in symbols
    if resource_enabled != (args.variant == "diagnostic"):
        raise SystemExit("Resource instrumentation does not match the build variant")


if __name__ == "__main__":
    main()
