#!/usr/bin/env python3
"""Builds models.h: the low-poly meshes, original to Brightwake (after the browser game's station and raider).
x is right, y is up, z is forward. Each part names its centre so every face can be turned to look outwards.
Usage: python3 tools/gen_models.py   (then ufbt format, which lays the tables out)"""
import math, pathlib, random

OUTLINE, DOUBLE, LIT, DARK, BLINK = 1, 2, 4, 8, 16


class Mesh:
    def __init__(self, name):
        self.name, self.verts, self.faces = name, [], []

    def v(self, p):
        p = tuple(float(c) for c in p)
        for i, q in enumerate(self.verts):
            if max(abs(a - b) for a, b in zip(p, q)) < 1e-6:
                return i
        self.verts.append(p)
        return len(self.verts) - 1

    def face(self, pts, centre, flags=OUTLINE):
        a, b, c = pts[0], pts[1], pts[2]
        u, w = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        n = [
            u[1] * w[2] - u[2] * w[1],
            u[2] * w[0] - u[0] * w[2],
            u[0] * w[1] - u[1] * w[0],
        ]
        d = math.sqrt(sum(k * k for k in n))
        assert d > 1e-6, "flat face"
        n = [k / d for k in n]
        mid = [sum(p[i] for p in pts) / len(pts) for i in range(3)]
        if sum(n[i] * (mid[i] - centre[i]) for i in range(3)) < 0:
            n = [-k for k in n]
        self.faces.append(([self.v(p) for p in pts], n, flags))

    def line(self, a, b, flags=0):
        self.faces.append(([self.v(a), self.v(b)], [0, 0, 0], flags | DOUBLE))

    def lamp(self, p, flags=BLINK):
        self.faces.append(([self.v(p)], [0, 0, 0], flags | DOUBLE))

    def box(self, x0, x1, y0, y1, z0, z1, skip="", flags=OUTLINE):
        c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
        P = lambda i, j, k: ((x0, x1)[i], (y0, y1)[j], (z0, z1)[k])
        sides = {
            "l": [P(0, 0, 0), P(0, 1, 0), P(0, 1, 1), P(0, 0, 1)],
            "r": [P(1, 0, 0), P(1, 1, 0), P(1, 1, 1), P(1, 0, 1)],
            "d": [P(0, 0, 0), P(1, 0, 0), P(1, 0, 1), P(0, 0, 1)],
            "u": [P(0, 1, 0), P(1, 1, 0), P(1, 1, 1), P(0, 1, 1)],
            "b": [P(0, 0, 0), P(1, 0, 0), P(1, 1, 0), P(0, 1, 0)],
            "f": [P(0, 0, 1), P(1, 0, 1), P(1, 1, 1), P(0, 1, 1)],
        }
        for k, q in sides.items():
            if k not in skip:
                self.face(q, c, flags)

    def lathe(self, prof, n, turn=0.0, caps=True):
        """prof: (radius, y) from top to bottom, each band convex about its own middle"""
        ring = lambda r, y: [
            (
                r * math.sin(2 * math.pi * (i + turn) / n),
                y,
                r * math.cos(2 * math.pi * (i + turn) / n),
            )
            for i in range(n)
        ]
        for (r0, y0), (r1, y1) in zip(prof, prof[1:]):
            a, b, c = ring(r0, y0), ring(r1, y1), (0, (y0 + y1) / 2, 0)
            for i in range(n):
                j = (i + 1) % n
                self.face([a[i], a[j], b[j], b[i]], c)
        if caps:
            for (r, y), s in ((prof[0], 1), (prof[-1], -1)):
                self.face(ring(r, y), (0, y - s, 0))


def station():
    m = Mesh("STATION")
    m.lathe(
        [(14, 92), (18, 62), (40, 48), (40, -26), (22, -44), (10, -70)], 6, 0.5
    )  # crown, hub, keel
    m.line((0, 92, 0), (0, 132, 0))
    m.lamp((0, 133, 0))
    m.lamp((0, -73, 0))
    # the arm, with the bay the pilot flies into. Its mouth looks along +z.
    m.box(-18, 18, -24, 4, 34, 84, skip="b")
    m.face(
        [(-13, -19, 85.5), (13, -19, 85.5), (13, -1, 85.5), (-13, -1, 85.5)],
        (0, -10, 0),
        OUTLINE | LIT,
    )
    for s in (1, -1):
        for i in range(3):  # approach lights
            m.lamp((s * 22, -26, 92 + i * 15))
    return m


def arrays():
    m = Mesh("ARRAYS")
    for s in (1, -1):  # solar arrays on a boom above the ring
        m.line((s * 14, 80, 0), (s * 98, 80, 0))
        for i in (0, 1):
            x0, x1 = s * (22 + i * 40), s * (56 + i * 40)
            m.face(
                [(x0, 74, 15), (x1, 74, 15), (x1, 86, -15), (x0, 86, -15)],
                (0, 0, 0),
                OUTLINE | DOUBLE,
            )
    return m


def tanks():
    """A pair of storage tanks held out on struts, one each side of the hub."""
    m = Mesh("TANKS")
    for s in (1, -1):
        cx = s * 66
        ring = lambda r, y: [
            (cx + r * math.sin(math.pi * i / 3), y, r * math.cos(math.pi * i / 3))
            for i in range(6)
        ]
        prof = [(8, 24), (17, 14), (17, -26), (8, -36)]
        for (r0, y0), (r1, y1) in zip(prof, prof[1:]):
            a, b = ring(r0, y0), ring(r1, y1)
            for i in range(6):
                j = (i + 1) % 6
                m.face([a[i], a[j], b[j], b[i]], (cx, (y0 + y1) / 2, 0))
        m.face(ring(8, 24), (cx, 0, 0)), m.face(ring(8, -36), (cx, 0, 0))
        m.line((s * 36, 8, 0), (s * 50, 8, 0)), m.line(
            (s * 36, -16, 0), (s * 50, -16, 0)
        )
        m.lamp((cx, 27, 0))
    return m


def crown():
    m, n = Mesh("CROWN"), 8
    at = lambda i, r, y: (
        r * math.sin(2 * math.pi * i / n),
        y,
        r * math.cos(2 * math.pi * i / n),
    )
    for i in range(n):
        j, c = i + 1, at(i + 0.5, 60, 68)
        for (r0, y0), (r1, y1) in (
            ((65, 63), (65, 73)),
            ((65, 73), (56, 73)),
            ((56, 73), (56, 63)),
            ((56, 63), (65, 63)),
        ):
            m.face([at(i, r0, y0), at(j, r0, y0), at(j, r1, y1), at(i, r1, y1)], c)
    for k in range(4):
        m.line(at(k * 2 + 0.5, 16, 68), at(k * 2 + 0.5, 54, 68))
    return m


def ring():
    m, n = Mesh("RING"), 14
    at = lambda i, r, y: (
        r * math.sin(2 * math.pi * i / n),
        y,
        r * math.cos(2 * math.pi * i / n),
    )
    for i in range(n):
        j = i + 1
        c = at(i + 0.5, 101, 30)
        for (r0, y0), (r1, y1) in (
            ((109, 22), (109, 38)),
            ((109, 38), (94, 38)),
            ((94, 38), (94, 22)),
            ((94, 22), (109, 22)),
        ):
            m.face([at(i, r0, y0), at(j, r0, y0), at(j, r1, y1), at(i, r1, y1)], c)
    for k in range(4):
        a = k * n / 4 + 0.5
        m.line(at(a, 38, 30), at(a, 94, 30))
    for k in range(7):
        m.lamp(at(k * 2 + 0.5, 112, 30))
    return m


def raider():
    """A blunt hull slung between two long jaws, a horn standing on each, engines glowing behind."""
    m = Mesh("RAIDER")
    c = (0, 0, -4)
    nose, top, keel = (0, -0.5, 12), (0, 6.5, -7), (0, -5, -7)
    l, r = (-7.5, 0, -10), (7.5, 0, -10)
    for a, b in ((top, r), (r, keel), (keel, l), (l, top)):
        m.face([nose, a, b], c)
    m.face([top, r, keel, l], c)
    for s in (1, -1):
        tip, back = (s * 9.5, -2, 25), (s * 19, -4, -11)
        ridge, inner = (s * 15.5, 3.5, -5), (s * 9.5, -3.5, -3)
        m.face(
            [(s * 5, 0, -9), (s * 3.5, 0, 1), inner, back], (0, -9, 0), OUTLINE | DOUBLE
        )
        cj = (s * 13, -1.5, 0)
        for f in (
            (tip, back, ridge),
            (tip, ridge, inner),
            (tip, inner, back),
            (ridge, back, inner),
        ):
            m.face(list(f), cj)
        m.face([ridge, back, (s * 21.5, 11, -15)], (0, 0, 0), OUTLINE | DOUBLE)
        m.lamp((s * 3.6, 0.6, -10.5), LIT)
    return m


def body(m, secs, flags=OUTLINE):
    """secs: (z, half width, bottom, top) from nose to tail; a width of nought closes to an edge"""
    for a, b in zip(secs, secs[1:]):
        c = (0, (a[2] + a[3] + b[2] + b[3]) / 4, (a[0] + b[0]) / 2)
        P = lambda q: [
            (-q[1], q[2], q[0]),
            (q[1], q[2], q[0]),
            (q[1], q[3], q[0]),
            (-q[1], q[3], q[0]),
        ]
        A, B = P(a), P(b)
        for i in range(4):
            j = (i + 1) % 4
            q = []
            for p in (A[i], A[j], B[j], B[i]):
                if p not in q:
                    q.append(p)
            if len(q) > 2:
                m.face(q, c, flags)
    z = secs[-1]
    m.face(
        [
            (-z[1], z[2], z[0]),
            (z[1], z[2], z[0]),
            (z[1], z[3], z[0]),
            (-z[1], z[3], z[0]),
        ],
        (0, 0, 0),
        flags,
    )


def hauler():
    """A blunt cab, a long spine, and crates slung in pairs along it."""
    m = Mesh("HAULER")
    body(m, [(24, 3.5, -3, 1), (18, 5, -4, 5), (11, 5, -4, 5)])
    m.line((0, 0, 11), (0, 0, -20))
    for z0, z1 in ((-2, 8), (-15, -5)):
        for s in (1, -1):
            m.box(*sorted((s * 1.5, s * 10)), -5, 4, z0, z1)
    m.box(-5, 5, -4, 4, -23, -17)
    m.lamp((-3, 0, -24), LIT), m.lamp((3, 0, -24), LIT), m.lamp((0, 7, 14))
    return m


def warden():
    """A flat wedge with a fin standing at each wing tip and a lamp bar across the back."""
    m = Mesh("WARDEN")
    nose, top, keel = (0, 0, 20), (0, 5, -6), (0, -3, -6)
    for s in (1, -1):
        w = (s * 17, -0.5, -9)
        m.face([nose, top, w], (0, 0, -4)), m.face([nose, keel, w], (0, 0, -4)), m.face(
            [top, w, keel], (0, 0, 0)
        )
        m.face(
            [(s * 17, -5, -12), (s * 17, -0.5, 1), (s * 17, 8, -13)],
            (0, 0, 0),
            OUTLINE | DOUBLE,
        )
        m.lamp((s * 5, 1, -8.5), LIT)
    m.lamp((0, 6.5, -6))
    return m


def wing(m, s, root, tip, flags=OUTLINE | DOUBLE):
    """root, tip: (x, y, front z, back z)"""
    m.face(
        [
            (s * root[0], root[1], root[2]),
            (s * tip[0], tip[1], tip[2]),
            (s * tip[0], tip[1], tip[3]),
            (s * root[0], root[1], root[3]),
        ],
        (0, -99, 0),
        flags,
    )


def wren():
    """The courier the pilot starts in: a stub of a hull, swept wings with a pod on each tip, one tall fin."""
    m = Mesh("SHIP_WREN")
    body(m, [(14, 0.4, -0.4, 0.3), (5, 2.4, -1.3, 1.2), (-8, 2.8, -1.6, 1.4)])
    body(m, [(6, 0.6, 1.2, 1.3), (2.5, 1.2, 1.2, 2.7), (-3, 1, 1.3, 2.2)])  # canopy
    for s in (1, -1):
        wing(m, s, (2.7, -0.2, 0.5, -6.5), (10, -1, -2.5, -7.5))
        m.box(*sorted((s * 9.6, s * 10.9)), -1.6, 0.4, -8.5, 0.5)
        m.lamp((s * 1.6, 0, -8.8), LIT)
    m.face([(0, 1.4, -3.5), (0, 6, -8.5), (0, 1.4, -8)], (-1, 0, 0), OUTLINE | DOUBLE)
    return m


def heron():
    """The freighter: a broad body with a cargo pod slung each side and short wings outside them."""
    m = Mesh("SHIP_HERON")
    body(m, [(18, 1.5, -1.4, 0.6), (12, 3.7, -1.8, 1.5), (-9, 4.6, -2, 2)])
    body(m, [(12, 1, 1.5, 1.6), (8.5, 1.8, 1.6, 3.2), (5, 1.7, 1.8, 3)])
    for s in (1, -1):
        m.box(*sorted((s * 5, s * 8.4)), -2.2, 1.8, -8, 5)
        wing(m, s, (8.4, -0.2, -1, -7), (13.4, 0.2, -4, -8.5))
        m.lamp((s * 3, 0, -9.8), LIT)
    m.face([(0, 2, -4), (0, 7, -9.5), (0, 2, -9)], (-1, 0, 0), OUTLINE | DOUBLE)
    m.lamp((0, 1, -9.8), LIT)
    return m


def shrike():
    """The interceptor: a needle nose and wings swept forward, two canted fins."""
    m = Mesh("SHIP_SHRIKE")
    body(m, [(20, 0.2, -0.2, 0.2), (6, 1.8, -1, 1), (-8, 2.2, -1.2, 1)])
    body(m, [(8, 0.4, 0.8, 0.9), (4, 0.9, 1, 2.1), (-1, 0.8, 1, 1.7)])
    for s in (1, -1):
        wing(m, s, (2, 0, -3, -8), (11, 0.3, 3.5, 0))
        wing(m, s, (1.5, 0.2, 10, 7), (4.8, 0.4, 8, 6.4))
        m.line((s * 11, 0.3, 0), (s * 11, 0.3, 8))
        m.face(
            [(s * 2, 1, -4), (s * 4.6, 5.2, -9.5), (s * 2, 1, -8.5)],
            (0, 0, 0),
            OUTLINE | DOUBLE,
        )
        m.lamp((s * 1.2, 0, -8.6), LIT)
    return m


def pod():
    m = Mesh("POD")
    m.lathe([(2, 4), (3.6, 2.6), (3.6, -2.6), (2, -4)], 5)
    m.lamp((0, 5, 0))
    return m


def rock(name, seed, squash):
    m, r = Mesh(name), random.Random(seed)
    g = (1 + 5**0.5) / 2
    vs = (
        [(s * 1, t * g, 0) for s in (-1, 1) for t in (-1, 1)]
        + [(0, s * 1, t * g) for s in (-1, 1) for t in (-1, 1)]
        + [(t * g, 0, s * 1) for s in (-1, 1) for t in (-1, 1)]
    )
    k = 10 / math.sqrt(1 + g * g)
    tri = [
        (a, b, c)
        for a in range(12)
        for b in range(a)
        for c in range(b)
        if all(
            abs(math.dist(vs[p], vs[q]) - 2) < 1e-6 for p, q in ((a, b), (b, c), (a, c))
        )
    ]
    assert len(tri) == 20
    vs = [
        tuple(c * k * f * q for c, q in zip(v, squash))
        for v in vs
        for f in [r.uniform(0.74, 1.12)]
    ]
    for t in tri:
        m.face([vs[i] for i in t], (0, 0, 0))
    return m


LOGO = {
    "B": "######.|##...##|##...##|######.|##...##|##...##|##...##|######.",
    "R": "######.|##...##|##...##|######.|##.##..|##..##.|##...##|##...##",
    "I": "##|##|##|##|##|##|##|##",
    "G": ".#####.|##...##|##.....|##.....|##.####|##...##|##...##|.#####.",
    "H": "##...##|##...##|##...##|#######|##...##|##...##|##...##|##...##",
    "T": "######|..##..|..##..|..##..|..##..|..##..|..##..|..##..",
    "W": "##.....##|##.....##|##..#..##|##..#..##|##.###.##|####.####|###...###|##.....##",
    "A": "..###..|.##.##.|##...##|##...##|#######|##...##|##...##|##...##",
    "K": "##...##|##..##.|##.##..|####...|####...|##.##..|##..##.|##...##",
    "E": "#######|##.....|##.....|#####..|##.....|##.....|##.....|#######",
}


def logo(word):
    rows = [".".join(LOGO[c].split("|")[y] for c in word) for y in range(8)]
    w = len(rows[0])
    assert all(len(r) == w for r in rows) and w <= 96, w
    vals = [
        sum((r[i] == "#") << (i % 32) for i in range(k, min(w, k + 32)))
        for r in rows
        for k in (0, 32, 64)
    ]
    return [
        "#define LOGO_W %d" % w,
        "static const uint32_t LOGO[8][3] = {%s};"
        % ", ".join(
            "{%s}" % ", ".join("0x%08x" % v for v in vals[y * 3 : y * 3 + 3])
            for y in range(8)
        ),
    ]


out = [
    "// Generated by tools/gen_models.py. Do not edit.",
    "#pragma once",
    "#include <stdint.h>",
    "",
    "enum { F_OUTLINE = %d, F_DOUBLE = %d, F_LIT = %d, F_DARK = %d, F_BLINK = %d };"
    % (OUTLINE, DOUBLE, LIT, DARK, BLINK),
    "typedef struct { uint8_t n, flags; int8_t nx, ny, nz; uint8_t v[6]; } Face;",
    "typedef struct { const int8_t (*v)[3]; const Face* f; uint8_t nv, nf; float scale, radius; } Mesh;",
    "",
]
size = 0
for m in (
    station(),
    arrays(),
    tanks(),
    crown(),
    ring(),
    raider(),
    hauler(),
    warden(),
    wren(),
    heron(),
    shrike(),
    pod(),
    rock("ROCK_A", 5, (1.1, 0.85, 1)),
    rock("ROCK_B", 11, (0.8, 1, 1.2)),
):
    big = max(abs(c) for p in m.verts for c in p)
    s = big / 127
    out.append(
        "static const int8_t %s_V[][3] = {%s};"
        % (
            m.name,
            ", ".join("{%d, %d, %d}" % tuple(round(c / s) for c in p) for p in m.verts),
        )
    )
    out.append(
        "static const Face %s_F[] = {%s};"
        % (
            m.name,
            ", ".join(
                "{%d, %d, %d, %d, %d, {%s}}"
                % (len(f), fl, *(round(c * 127) for c in n), ", ".join(map(str, f)))
                for f, n, fl in m.faces
            ),
        )
    )
    rad = max(math.dist(p, (0, 0, 0)) for p in m.verts)
    out.append(
        "static const Mesh %s = {%s_V, %s_F, %d, %d, %.6ff, %.3ff};"
        % (m.name, m.name, m.name, len(m.verts), len(m.faces), s, rad)
    )
    size += len(m.verts) * 3 + len(m.faces) * 11
    print(f"{m.name}: {len(m.verts)} points, {len(m.faces)} faces, radius {rad:.1f}")
out += logo("BRIGHTWAKE")
print(f"{size} bytes of model data")
pathlib.Path(__file__).parent.parent.joinpath("models.h").write_text(
    "\n".join(out) + "\n"
)
