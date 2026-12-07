#!/usr/bin/env python3
"""Writes VBE_Test_1K.nfc: the 'Card A' of the mockup, as an official Flipper .nfc MIFARE Classic 1K dump.
Values: S0B1=15, S1B1=2000, S4B0=2500, S8B2=120 (decrement-only, C1C2C3=001). Sector 9 is left unknown ('??')."""
import sys


def value_block(v, addr):
    b = bytearray(16)
    for k in range(4):
        x = (v >> (8 * k)) & 255
        b[k] = x
        b[k + 4] = ~x & 255
        b[k + 8] = x
    b[12] = addr
    b[13] = ~addr & 255
    b[14] = addr
    b[15] = ~addr & 255
    return bytes(b)


def access(c):  # c = 4 strings 'c1c2c3' for blocks 0..3
    c1 = sum(int(s[0]) << i for i, s in enumerate(c))
    c2 = sum(int(s[1]) << i for i, s in enumerate(c))
    c3 = sum(int(s[2]) << i for i, s in enumerate(c))
    return bytes(
        [((~c2 & 15) << 4) | (~c1 & 15), (c1 << 4) | (~c3 & 15), (c3 << 4) | c2]
    )


uid = bytes([0x4A, 0x3B, 0x2C, 0x1D])
blocks = [bytes(16) for _ in range(64)]
bcc = uid[0] ^ uid[1] ^ uid[2] ^ uid[3]
blocks[0] = uid + bytes(
    [bcc, 0x08, 0x04, 0x00, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69]
)
for s, b, v in [(0, 1, 15), (1, 1, 2000), (4, 0, 2500), (8, 2, 120)]:
    blocks[s * 4 + b] = value_block(v, s * 4 + b)
blocks[2 * 4] = b"CITY LAUNDRY 24h"
blocks[6 * 4] = bytes(
    [0xD0, 0x07, 0, 0, 0x4C, 0x41, 0x55, 0x4E, 0x44, 0x52, 0x59, 0, 0, 0, 0x01, 0x2A]
)
special = {1: ["000", "110", "000"], 8: ["000", "000", "001"]}
for s in range(16):
    acc = access(special.get(s, ["000"] * 3) + ["001"])
    key = bytes([0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5]) if s == 0 else b"\xff" * 6
    blocks[s * 4 + 3] = key + acc + bytes([0x69]) + b"\xff" * 6

unknown_sectors = {9}
out = [
    "Filetype: Flipper NFC device",
    "Version: 4",
    "# Nfc device type can be UID, Mifare Ultralight, Mifare Classic",
    "Device type: Mifare Classic",
    "# UID is common for all formats",
    "UID: " + " ".join(f"{x:02X}" for x in uid),
    "# ISO14443-3A specific data",
    "ATQA: 00 04",
    "SAK: 08",
    "# Mifare Classic specific data",
    "Mifare Classic type: 1K",
    "Data format version: 2",
    "# Mifare Classic blocks, '??' means unknown data",
]
for i, b in enumerate(blocks):
    if i // 4 in unknown_sectors:
        out.append(f"Block {i}: " + " ".join(["??"] * 16))
    else:
        out.append(f"Block {i}: " + " ".join(f"{x:02X}" for x in b))
path = sys.argv[1] if len(sys.argv) > 1 else "VBE_Test_1K.nfc"
open(path, "w").write("\n".join(out) + "\n")
print("wrote", path)
