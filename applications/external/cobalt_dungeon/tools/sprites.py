#!/usr/bin/env python3
"""Convert sprites.png and splash.png into generated C headers.

Usage:
    tools/sprites.py
    tools/sprites.py --convert

sprites.png is RGBA, 32x24, laid out as twelve 8x8 frames in a 4x3 grid.
splash.png is a full-screen RGBA bitmap. For both images, opaque dark pixels
become set bits; transparent/light pixels stay clear. This script only writes
headers; it never modifies the source PNGs.
"""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path

TILE = 8
COLUMNS = 4

FRAME_ORDER = [
    "wall",
    "player",
    "mushroom",
    "skeleton",
    "trap0",
    "trap1",
    "trap2",
    "bomb_x",
    "eyeball_north",
    "eyeball_east",
    "eyeball_south",
    "eyeball_west",
]

ENUM_NAMES = {
    "wall": "SpriteWall",
    "player": "SpritePlayer",
    "mushroom": "SpriteMushroom",
    "skeleton": "SpriteSkeleton",
    "trap0": "SpriteTrap0",
    "trap1": "SpriteTrap1",
    "trap2": "SpriteTrap2",
    "bomb_x": "SpriteBombX",
    "eyeball_north": "SpriteEyeballNorth",
    "eyeball_east": "SpriteEyeballEast",
    "eyeball_south": "SpriteEyeballSouth",
    "eyeball_west": "SpriteEyeballWest",
}

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def read_png(path: Path):
    data = path.read_bytes()
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("not a PNG file")

    pos = len(PNG_SIGNATURE)
    ihdr = None
    idat = bytearray()

    while pos < len(data):
        length = struct.unpack_from(">I", data, pos)[0]
        pos += 4
        tag = data[pos : pos + 4]
        payload = data[pos + 4 : pos + 4 + length]
        crc = struct.unpack_from(">I", data, pos + 4 + length)[0]
        pos += 8 + length

        if zlib.crc32(tag + payload) & 0xFFFFFFFF != crc:
            raise ValueError(f"bad CRC in PNG chunk {tag!r}")
        if tag == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", payload)
        elif tag == b"IDAT":
            idat.extend(payload)
        elif tag == b"IEND":
            break

    if ihdr is None:
        raise ValueError("PNG has no IHDR chunk")
    width, height, bit_depth, color_type, compression, filt, interlace = ihdr
    if bit_depth != 8 or compression != 0 or filt != 0 or interlace != 0:
        raise ValueError("only 8-bit non-interlaced PNGs are supported")
    if color_type not in (0, 2, 6):
        raise ValueError("only grayscale, RGB, and RGBA PNGs are supported")

    channels = {0: 1, 2: 3, 6: 4}[color_type]
    stride = width * channels
    raw = zlib.decompress(bytes(idat))
    if len(raw) != height * (stride + 1):
        raise ValueError("unexpected PNG data length")

    rows = []
    previous = bytearray(stride)
    pos = 0
    for _ in range(height):
        filter_type = raw[pos]
        pos += 1
        line = bytearray(raw[pos : pos + stride])
        pos += stride

        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = previous[i]
            c = previous[i - channels] if i >= channels else 0
            if filter_type == 1:
                line[i] = (line[i] + a) & 0xFF
            elif filter_type == 2:
                line[i] = (line[i] + b) & 0xFF
            elif filter_type == 3:
                line[i] = (line[i] + (a + b) // 2) & 0xFF
            elif filter_type == 4:
                line[i] = (line[i] + paeth(a, b, c)) & 0xFF
            elif filter_type != 0:
                raise ValueError(f"unsupported PNG filter {filter_type}")

        rows.append(line)
        previous = line

    return width, height, color_type, channels, rows


def pixel_is_ink(row: bytearray, x: int, color_type: int, channels: int) -> bool:
    offset = x * channels
    if color_type == 6:
        r, g, b, a = row[offset : offset + 4]
        return a >= 128 and (r + g + b) // 3 < 128
    if color_type == 2:
        r, g, b = row[offset : offset + 3]
        return (r + g + b) // 3 < 128
    return row[offset] < 128


def extract_frames(path: Path):
    width, height, color_type, channels, rows = read_png(path)
    frames = []

    for index, name in enumerate(FRAME_ORDER):
        ox = (index % COLUMNS) * TILE
        oy = (index // COLUMNS) * TILE
        if ox + TILE > width or oy + TILE > height:
            raise ValueError(f"sprite sheet too small for frame {name}")

        data = []
        for ly in range(TILE):
            byte = 0
            for lx in range(TILE):
                if pixel_is_ink(rows[oy + ly], ox + lx, color_type, channels):
                    byte |= 1 << lx
            data.append(byte)
        frames.append((name, data))

    return frames


def extract_splash_bitmap(path: Path):
    width, height, color_type, channels, rows = read_png(path)
    row_bytes = (width + 7) // 8
    data = []

    for y in range(height):
        for byte_index in range(row_bytes):
            byte = 0
            for bit in range(8):
                x = byte_index * 8 + bit
                if x < width and pixel_is_ink(rows[y], x, color_type, channels):
                    byte |= 1 << bit
            data.append(byte)

    return width, height, data


def render_splash_header(width: int, height: int, data) -> str:
    row_bytes = (width + 7) // 8
    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "",
        "// Generated by tools/sprites.py from splash.png. Do not edit by hand.",
        f"#define SPLASH_BITMAP_WIDTH {width}",
        f"#define SPLASH_BITMAP_HEIGHT {height}",
        f"#define SPLASH_BITMAP_ROW_BYTES {row_bytes}",
        "",
        "static const uint8_t splash_bitmap[SPLASH_BITMAP_HEIGHT * SPLASH_BITMAP_ROW_BYTES] = {",
    ]
    for i in range(0, len(data), 16):
        lines.append(
            "    " + ", ".join(f"0x{byte:02x}" for byte in data[i : i + 16]) + ","
        )
    lines.extend(
        [
            "};",
            "",
            "_Static_assert(",
            "    sizeof(splash_bitmap) == SPLASH_BITMAP_HEIGHT * SPLASH_BITMAP_ROW_BYTES,",
            '    "Splash bitmap size mismatch");',
            "",
        ]
    )
    return "\n".join(lines)


def render_header(frames) -> str:
    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "",
        "// Generated by tools/sprites.py from sprites.png. Do not edit by hand.",
        f"#define SPRITE_TILE {TILE}",
        f"#define SPRITE_COUNT {len(FRAME_ORDER)}",
        "",
        "typedef enum {",
    ]
    for index, name in enumerate(FRAME_ORDER):
        lines.append(f"    {ENUM_NAMES[name]} = {index},")
    lines.extend(
        [
            "    SpriteCount,",
            "} SpriteId;",
            "",
        ]
    )

    for name, data in frames:
        lines.append(f"static const uint8_t sprite_{name}[SPRITE_TILE] = {{")
        lines.append("    " + ", ".join(f"0x{byte:02x}" for byte in data) + ",")
        lines.append("};")
        lines.append("")

    lines.append("static const uint8_t* const SPRITES[SpriteCount] = {")
    for name in FRAME_ORDER:
        lines.append(f"    [ {ENUM_NAMES[name]} ] = sprite_{name},")
    lines.append("};")
    lines.append("")
    lines.append(
        '_Static_assert(SpriteCount == SPRITE_COUNT, "Sprite enum/table mismatch");'
    )
    lines.append("")
    return "\n".join(lines)


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--png", type=Path, default=root / "sprites.png")
    parser.add_argument("--header", type=Path, default=root / "src" / "sprites.h")
    parser.add_argument("--splash-png", type=Path, default=root / "splash.png")
    parser.add_argument(
        "--splash-header", type=Path, default=root / "src" / "screen_splash.h"
    )
    parser.add_argument(
        "--convert",
        action="store_true",
        help="explicit conversion mode; conversion is already the default",
    )
    args = parser.parse_args()

    frames = extract_frames(args.png)
    splash_width, splash_height, splash_data = extract_splash_bitmap(args.splash_png)

    args.header.parent.mkdir(parents=True, exist_ok=True)
    args.header.write_text(render_header(frames))
    args.splash_header.parent.mkdir(parents=True, exist_ok=True)
    args.splash_header.write_text(
        render_splash_header(splash_width, splash_height, splash_data)
    )
    print(f"Wrote {args.header} ({len(frames)} sprites)")
    print(f"Wrote {args.splash_header} ({splash_width}x{splash_height})")


if __name__ == "__main__":
    main()
