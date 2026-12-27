#!/usr/bin/env python3
"""Build a Flipper Survey FAP with an existing Unleashed F7 SDK and toolchain."""

import argparse
import csv
import json
from pathlib import Path
import shlex
import struct
import subprocess
import zlib


API_VERSION = "88.39"
HARDWARE = 7
ENTRY = "bandsurvey_app"
APP_NAME = b"Flipper Survey"
APP_VERSION = 1 << 16
STACK_SIZE = 4096
SOURCE_DIR = Path(__file__).resolve().parents[1] / "device"


def run(args, *, capture=False):
    return subprocess.run(
        args, check=True, text=True, stdout=subprocess.PIPE if capture else None
    ).stdout


def sdk_options(sdk):
    with (sdk / "sdk.opts").open(encoding="utf-8") as stream:
        options = json.load(stream)
    if int(options["hardware"]) != HARDWARE:
        raise ValueError(f"SDK hardware must be F{HARDWARE}")
    symbol_file = Path(
        options["sdk_symbols"].replace(options["sdk_path_subst"], str(sdk))
    )
    with symbol_file.open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    versions = [
        row["name"]
        for row in rows
        if row["entry"] == "Version" and row["status"] == "+"
    ]
    if versions != [API_VERSION]:
        raise ValueError(f"SDK API must be {API_VERSION}, found {versions}")
    exports = {
        row["name"]
        for row in rows
        if row["entry"] in {"Function", "Variable"} and row["status"] == "+"
    }
    return options, exports


def icon_data(path):
    # Read the project's simple 1-bit grayscale PNG without an image dependency.
    png = path.read_bytes()
    if png[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Expected PNG icon")
    chunks = []
    offset = 8
    while offset + 12 <= len(png):
        size, tag = struct.unpack_from(">I4s", png, offset)
        offset += 8
        if size + 4 > len(png) - offset:
            raise ValueError("Truncated PNG icon chunk")
        data = png[offset : offset + size]
        crc = struct.unpack_from(">I", png, offset + size)[0]
        if zlib.crc32(tag + data) != crc:
            raise ValueError("Invalid PNG icon checksum")
        chunks.append((tag, data))
        offset += size + 4
    if offset != len(png) or [tag for tag, _ in chunks] != [b"IHDR", b"IDAT", b"IEND"]:
        raise ValueError("Expected a simple 10x10 monochrome PNG icon")
    if chunks[0][1] != struct.pack(">IIBBBBB", 10, 10, 1, 0, 0, 0, 0) or chunks[2][1]:
        raise ValueError("Expected an unfiltered, 10x10, 1-bit grayscale PNG icon")
    decoder = zlib.decompressobj()
    pixels = decoder.decompress(chunks[1][1], 31)
    if len(pixels) != 30 or not decoder.eof or decoder.unused_data or any(pixels[::3]):
        raise ValueError("Expected ten unfiltered PNG icon rows")

    # Flipper's raw icon encoding starts with 0 and packs black XBM pixels LSB-first.
    icon = bytearray([0])
    for y in range(10):
        row = int.from_bytes(pixels[y * 3 + 1 : y * 3 + 3], "big")
        bits = sum(1 << x for x in range(10) if not row & (1 << (15 - x)))
        icon.extend(bits.to_bytes(2, "little"))
    return bytes(icon)


def build(sdk, toolchain, output, abort_before_marker, newlib):
    options, exports = sdk_options(sdk)
    tools = {
        name: toolchain / f"arm-none-eabi-{name}"
        for name in ("gcc", "objcopy", "nm", "readelf")
    }
    for tool in tools.values():
        if not tool.is_file():
            raise ValueError(f"Toolchain program is missing: {tool}")
    sources = [SOURCE_DIR / name for name in ("survey.c", "bandsurvey.c")]
    for source in sources:
        if not source.is_file():
            raise ValueError(f"Required source file is missing: {source}")
    if newlib is not None and not (newlib / "stdint.h").is_file():
        raise ValueError(f"Newlib headers are missing: {newlib}")
    icon = icon_data(SOURCE_DIR / "icon.png")
    output.mkdir()

    substitutions = {
        options["sdk_path_subst"]: str(sdk),
        options["map_file_subst"]: str(output / "bandsurvey"),
        options["app_ep_subst"]: ENTRY,
    }

    def flags(option):
        result = shlex.split(options[option])
        for index, argument in enumerate(result):
            for marker, replacement in substitutions.items():
                argument = argument.replace(marker, replacement)
            result[index] = argument
        return result

    compile_flags = flags("cc_args")
    if newlib is not None:
        compile_flags.extend(["-isystem", str(newlib)])
    if abort_before_marker:
        compile_flags.append("-DBANDSURVEY_TEST_ABORT_BEFORE_MARKER")
    objects = []
    for source in sources:
        obj = output / (source.stem + ".o")
        run([tools["gcc"], *compile_flags, "-std=gnu17", "-c", source, "-o", obj])
        objects.append(obj)

    elf = output / "bandsurvey.elf"
    # This C application resolves C library calls through the firmware API.
    linker_flags = [
        flag for flag in flags("linker_args") if flag != "-specs=nano.specs"
    ]
    run([tools["gcc"], *linker_flags, *objects, "-lgcc", "-o", elf])

    major, minor = (int(field) for field in API_VERSION.split("."))
    name = APP_NAME + (b" Abort Test" if abort_before_marker else b"")
    metadata = struct.pack(
        "<IIIhhI32s?32s",
        0x52474448,
        1,
        (major << 16) | minor,
        HARDWARE,
        STACK_SIZE,
        APP_VERSION,
        name,
        True,
        icon,
    )
    metadata_file = output / "fapmeta.bin"
    metadata_file.write_bytes(metadata)
    candidate = output / "bandsurvey.unchecked"
    run(
        [
            tools["objcopy"],
            "--remove-section",
            ".ARM.attributes",
            "--add-section",
            f".fapmeta={metadata_file}",
            "--set-section-flags",
            ".fapmeta=contents,noload,readonly,data",
            "--strip-debug",
            "--strip-unneeded",
            elf,
            candidate,
        ]
    )

    # The compact ELF should contain only imports present in the enabled SDK API.
    nm = run([tools["nm"], "-u", "-P", candidate], capture=True)
    imports = {line.split()[0] for line in nm.splitlines() if line.strip()}
    unsupported = imports - exports
    if unsupported:
        raise ValueError("Unsupported SDK imports: " + ", ".join(sorted(unsupported)))
    transmit = {
        name
        for name in imports
        if "subghz" in name
        and ("_tx" in name or "_transmitter" in name or name.endswith("_write_packet"))
    }
    if transmit:
        raise ValueError("Transmit API imports: " + ", ".join(sorted(transmit)))
    imports_file = output / "imports.txt"
    imports_file.write_text("\n".join(sorted(imports)) + "\n", encoding="utf-8")
    header = candidate.read_bytes()[:52]
    if header[:7] != b"\x7fELF\x01\x01\x01" or struct.unpack_from(
        "<HH", header, 16
    ) != (1, 40):
        raise ValueError("Expected a relocatable, little-endian, 32-bit ARM ELF")
    entry = struct.unpack_from("<I", header, 24)[0]
    if not entry & 1:
        raise ValueError("Expected a Thumb entry point")
    sections = output / "sections.txt"
    sections.write_text(
        run([tools["readelf"], "-hSWr", candidate], capture=True), encoding="utf-8"
    )
    actual_metadata = output / "fapmeta.check.bin"
    run(
        [
            tools["objcopy"],
            "--dump-section",
            f".fapmeta={actual_metadata}",
            candidate,
            output / "metadata_check.elf",
        ]
    )
    if actual_metadata.read_bytes() != metadata:
        raise ValueError("FAP metadata section differs from the expected bytes")

    fap = output / (
        "bandsurvey_abort_test.fap" if abort_before_marker else "bandsurvey.fap"
    )
    candidate.rename(fap)
    print(
        f"F7 API {API_VERSION}: {len(imports)} enabled imports, {fap.stat().st_size} bytes"
    )
    print(fap)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--sdk",
        required=True,
        type=Path,
        help="SDK headers directory containing sdk.opts",
    )
    parser.add_argument(
        "--toolchain",
        required=True,
        type=Path,
        help="directory containing arm-none-eabi tools",
    )
    parser.add_argument("--out", required=True, type=Path, help="new output directory")
    parser.add_argument(
        "--newlib",
        type=Path,
        help="newlib header directory if separate from the compiler",
    )
    parser.add_argument(
        "--abort-before-marker",
        action="store_true",
        help="build the controlled interruption variant",
    )
    args = parser.parse_args()
    try:
        build(
            args.sdk.resolve(),
            args.toolchain.resolve(),
            args.out.resolve(),
            args.abort_before_marker,
            args.newlib.resolve() if args.newlib else None,
        )
    except (
        OSError,
        ValueError,
        KeyError,
        zlib.error,
        subprocess.CalledProcessError,
    ) as error:
        parser.exit(1, f"Build failed: {error}\n")


if __name__ == "__main__":
    main()
