# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
"""The sector data that never changes, made offline (used by fztex.py).

For every map E1Mx a lump E1MxSEC with what P_GroupLines worked out in the
zone at every level start: each sector's lines, its sound origin and the
blockmap cells it covers (widened by MAXRADIUS, for P_CheckSector). The
engine keeps only the line count and where the list starts, and reads the
rest through the page cache when needed (a door's sound, a lift moving).

Computed exactly as the engine did (same order, same fixed point quirks):

    uint16 sectors
    sectors x { int16 soundorg x, y; uint8 blockbox[4] (top, bottom, left, right) }
    uint16 first[sectors + 1]   index of the sector's first line in lines[]
    uint16 lines[]              line numbers
"""
import struct

FRACBITS = 16
MAPBLOCKSHIFT = FRACBITS + 7
MAXRADIUS = 32 << FRACBITS
BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT = 0, 1, 2, 3
INT32_MIN, INT32_MAX = -(1 << 31), (1 << 31) - 1
NO_INDEX = 0xFFFF


def c_div(a, b):
    """C integer division (truncates toward zero)"""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


def sector_lump(data, lumps, map_index):
    """lumps: the WAD directory [(name, pos, size, ...)], map_index: where the
    map's marker (E1Mx) is; its lumps follow it"""
    names = {}
    i = map_index + 1
    while i < len(lumps) and lumps[i][0] in (
        "THINGS",
        "LINEDEFS",
        "SIDEDEFS",
        "VERTEXES",
        "SEGS",
        "SSECTORS",
        "NODES",
        "SECTORS",
        "REJECT",
        "BLOCKMAP",
    ):
        names[lumps[i][0]] = lumps[i]
        i += 1

    _, pos, size = names["LINEDEFS"][:3]
    lines = []
    for k in range(size // 15):
        v1x, v1y, v2x, v2y, front, back, flags, special, tag = struct.unpack_from(
            "<hhhhhhBbb", data, pos + 15 * k
        )
        lines.append((v1x, v1y, v2x, v2y, front & 0xFFFF, back & 0xFFFF))

    _, pos, size = names["SIDEDEFS"][:3]
    side_sector = [data[pos + 7 * k + 6] for k in range(size // 7)]

    _, pos, size = names["SECTORS"][:3]
    numsectors = size // 12  # mapsector_t with FLAT_SPAN

    _, pos, _ = names["BLOCKMAP"][:3]
    orgx, orgy, bmapwidth, bmapheight = struct.unpack_from("<hhhh", data, pos)
    orgx <<= FRACBITS
    orgy <<= FRACBITS

    # the lines of each sector, in P_GroupLines' order
    sector_lines = [[] for _ in range(numsectors)]
    for num, (_, _, _, _, front, back) in enumerate(lines):
        fs = side_sector[front]
        sector_lines[fs].append(num)
        if back != NO_INDEX and side_sector[back] != fs:
            sector_lines[side_sector[back]].append(num)

    records = bytearray()
    for s in range(numsectors):
        assert sector_lines[s], f"sector {s} has no lines"
        box = [INT32_MIN, INT32_MAX, INT32_MAX, INT32_MIN]  # M_ClearBox
        for num in sector_lines[s]:
            v1x, v1y, v2x, v2y = lines[num][:4]
            for x, y in (
                (v1x << FRACBITS, v1y << FRACBITS),
                (v2x << FRACBITS, v2y << FRACBITS),
            ):
                if x < box[BOXLEFT]:  # M_AddToBox, else-if and all
                    box[BOXLEFT] = x
                elif x > box[BOXRIGHT]:
                    box[BOXRIGHT] = x
                if y < box[BOXBOTTOM]:
                    box[BOXBOTTOM] = y
                elif y > box[BOXTOP]:
                    box[BOXTOP] = y
        sx = (c_div(box[BOXRIGHT], 2) + c_div(box[BOXLEFT], 2)) >> FRACBITS
        sy = (c_div(box[BOXTOP], 2) + c_div(box[BOXBOTTOM], 2)) >> FRACBITS

        assert bmapwidth <= 256 and bmapheight <= 256
        top = (box[BOXTOP] - orgy + MAXRADIUS) >> MAPBLOCKSHIFT
        bottom = (box[BOXBOTTOM] - orgy - MAXRADIUS) >> MAPBLOCKSHIFT
        right = (box[BOXRIGHT] - orgx + MAXRADIUS) >> MAPBLOCKSHIFT
        left = (box[BOXLEFT] - orgx - MAXRADIUS) >> MAPBLOCKSHIFT
        blockbox = [
            min(top, bmapheight - 1),
            max(bottom, 0),
            max(left, 0),
            min(right, bmapwidth - 1),
        ]
        records += struct.pack("<hh4B", sx, sy, *blockbox)

    first = [0]
    for s in range(numsectors):
        first.append(first[-1] + len(sector_lines[s]))
    out = (
        struct.pack("<H", numsectors)
        + records
        + struct.pack(f"<{numsectors + 1}H", *first)
    )
    out += struct.pack(f"<{first[-1]}H", *(n for sl in sector_lines for n in sl))
    return out


def sight_lump(data, lumps, map_index):
    """E1MxSGT: for every seg, in SEGS order, what a line of sight check needs
    of it in one place (P_CrossSubsector):

        uint16 linenum; int16 line v1 x, y, v2 x, y; uint8 front, back sector

    The engine read the seg from SEGS and then its line (vertices) from
    LINEDEFS, scattered over the lump: two or more SD pages per seg. A
    subsector's segs are consecutive, so here its records share a page."""
    names = {}
    i = map_index + 1
    while i < len(lumps) and lumps[i][0] in (
        "THINGS",
        "LINEDEFS",
        "SIDEDEFS",
        "VERTEXES",
        "SEGS",
        "SSECTORS",
        "NODES",
        "SECTORS",
        "REJECT",
        "BLOCKMAP",
    ):
        names[lumps[i][0]] = lumps[i]
        i += 1
    _, pos, size = names["LINEDEFS"][:3]
    line_vertices = [
        struct.unpack_from("<hhhh", data, pos + 15 * k) for k in range(size // 15)
    ]
    _, pos, size = names["SEGS"][:3]
    out = bytearray()
    for k in range(
        size // 18
    ):  # seg_t: v1, v2, offset, angle, sidenum, linenum, front, back
        linenum, front, back = struct.unpack_from("<HBB", data, pos + 18 * k + 14)
        out += struct.pack("<HhhhhBB", linenum, *line_vertices[linenum], front, back)
    return bytes(out)


NF_SUBSECTOR = 0x8000


def box_low(base, span, q):
    """a box's bottom or left side from its 4-bit code: rounded down"""
    return base + ((q * span) >> 4)


def box_high(base, span, q):
    """its top or right side: rounded up"""
    return base + (((q + 1) * span + 15) >> 4)


def nodes_lump(data, lumps, map_index):
    """E1MxNOD: the BSP nodes in 16 bytes instead of 28 (as kilograham did on
    the RP2040), the same numbers:

        int16 root box (top, bottom, left, right)
        nodes x { int16 x, y, dx, dy; uint16 children[2];
                  uint8 box[2][2] }

    A child's box is four 4-bit codes on a 16x16 grid inside its node's box
    (top << 4 | bottom, left << 4 | right), rounded outwards: the renderer
    only skips a subtree outside the view, so a box a little too big costs
    a look, never a wall. The codes are against the node's box as the engine
    decodes it, from the root down."""
    names = {}
    i = map_index + 1
    while i < len(lumps) and lumps[i][0] in (
        "THINGS",
        "LINEDEFS",
        "SIDEDEFS",
        "VERTEXES",
        "SEGS",
        "SSECTORS",
        "NODES",
        "SECTORS",
        "REJECT",
        "BLOCKMAP",
    ):
        names[lumps[i][0]] = lumps[i]
        i += 1
    _, pos, size = names["NODES"][:3]
    nodes = [
        struct.unpack_from("<4h8h2H", data, pos + 28 * k) for k in range(size // 28)
    ]
    codes = [None] * len(nodes)

    def encode(box, child):
        top, bottom, left, right = box
        h, w = top - bottom, right - left
        t, b, l, r = child
        assert top >= t and bottom <= b and left <= l and right >= r, (
            "a child outside its node",
            box,
            child,
        )
        qb = max(q for q in range(16) if box_low(bottom, h, q) <= b)
        qt = min(q for q in range(16) if box_high(bottom, h, q) >= t)
        ql = max(q for q in range(16) if box_low(left, w, q) <= l)
        qr = min(q for q in range(16) if box_high(left, w, q) >= r)
        return bytes([qt << 4 | qb, ql << 4 | qr]), (
            box_high(bottom, h, qt),
            box_low(bottom, h, qb),
            box_low(left, w, ql),
            box_high(left, w, qr),
        )

    root = len(nodes) - 1
    boxes = nodes[root][4:8], nodes[root][8:12]
    root_box = (
        max(boxes[0][0], boxes[1][0]),
        min(boxes[0][1], boxes[1][1]),
        min(boxes[0][2], boxes[1][2]),
        max(boxes[0][3], boxes[1][3]),
    )
    stack = [(root, root_box)]
    while stack:
        num, box = stack.pop()
        node = nodes[num]
        out = b""
        for c in range(2):
            code, dec = encode(box, node[4 + 4 * c : 8 + 4 * c])
            out += code
            if not node[12 + c] & NF_SUBSECTOR:
                stack.append((node[12 + c], dec))
        codes[num] = out
    lump = struct.pack("<4h", *root_box)
    for num, node in enumerate(nodes):
        lump += struct.pack("<4h2H", *node[:4], *node[12:14]) + codes[num]
    return lump


def sector_lumps(data, lumps):
    """[(name, lump)] for every map: E1MxSEC, E1MxSGT and E1MxNOD"""
    out = []
    for i, entry in enumerate(lumps):
        name = entry[0]
        if len(name) == 4 and name[0] == "E" and name[2] == "M":
            out.append(((name + "SEC").encode("latin1"), sector_lump(data, lumps, i)))
            out.append(((name + "SGT").encode("latin1"), sight_lump(data, lumps, i)))
            out.append(((name + "NOD").encode("latin1"), nodes_lump(data, lumps, i)))
    return out
