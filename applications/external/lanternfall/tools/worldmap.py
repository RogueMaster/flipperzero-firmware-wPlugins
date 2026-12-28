"""stdin from tools/worldmap.c -> a colour PNG: the island on the left, its dungeons on the right."""

import struct, sys, zlib

HEX = (
    "102a5c 2f6fb0 e6d69a 7fb35a 5f9a48 b6cf6a 2f6b34 24543a 888888 4d8a40 d9c39a cfc4b4 9a7446 b89a50 c0402f ffd84a "
    "20a0ff ff70c0 ff70c0 7a5a3a f2f6fa bfe2f2 ecc878 4a5a34 8aa050 6f9aa0 3f9a50 5a4a3a b04a6a c8a878 8a5a2a ff0000 "
    "804040 ffa040 101010 505058 ffb030 c8c0b0 e0d8c8 d04040 707880 ffd000 a08000 a040ff 40ff80"
).split()
C = [bytes.fromhex(h) for h in HEX]
d = sys.stdin.buffer.read()
S, DW, DH = 3, 48, 36
W, H = 256 * S + 2 * DW * 4 + 8, max(256 * S, 3 * DH * 4 + 8)
img = bytearray(b"\x18" * (W * H * 3))


def blit(ox, oy, w, h, s, b):
    for y in range(h):
        for x in range(w):
            for j in range(s):
                p = ((oy + y * s + j) * W + ox + x * s) * 3
                img[p : p + 3 * s] = C[b[y * w + x]] * s


blit(0, 0, 256, 256, S, d)
for i in range(6):
    o = 65536 + i * DW * DH
    blit(
        256 * S + 4 + (i % 2) * (DW * 4 + 4),
        (i // 2) * (DH * 4 + 4),
        DW,
        DH,
        4,
        d[o : o + DW * DH],
    )
raw = b"".join(b"\0" + bytes(img[y * W * 3 : (y + 1) * W * 3]) for y in range(H))
ch = (
    lambda t, b: struct.pack(">I", len(b))
    + t
    + b
    + struct.pack(">I", zlib.crc32(t + b))
)
open(sys.argv[1], "wb").write(
    b"\x89PNG\r\n\x1a\n"
    + ch(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
    + ch(b"IDAT", zlib.compress(raw))
    + ch(b"IEND", b"")
)
