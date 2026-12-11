"""Eki Log phase 3: add station numbers and Japanese names to the station tables,
and build the 12 px Japanese glyph file.

Inputs:
  ../station_codes.csv    soltia48/suica-viewer (MIT): Japanese names per card code
  ../metrodroid_rail.csv  metrodroid (GPL-3): coordinates per card code
  wd_codes.json           Wikidata (CC0): station codes (P296) with labels/coords
Station rows become: 0xLL,0xSS,Line,Station,num,badge,code,line_ja,station_ja
Writes tools/jp_chars.txt (characters used); run tools/gen_font.py afterwards to draw them.
"""

import collections, csv, glob, json, math, os, re, struct, sys
from PIL import Image, ImageDraw, ImageFont

FILES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "files", "suica")


def norm(s):
    s = re.sub(r"[\s]*[（(].*?[)）]", "", s)
    return re.sub(r"(駅|停留場|停留所)$", "", s).strip()


def dist(a, b):
    (la1, lo1), (la2, lo2) = a, b
    x = math.radians(lo2 - lo1) * math.cos(math.radians((la1 + la2) / 2))
    y = math.radians(la2 - la1)
    return 6371000 * math.hypot(x, y)


def prefix(code):
    return re.sub(r"[\s]*\d+$", "", code)


def num(code):
    m = re.search(r"(\d+)$", code)
    return int(m.group(1)) if m else None


sc = {}
for r in csv.DictReader(open("../station_codes.csv", encoding="utf8")):
    try:
        k = (
            int(r["地区コード(16進)"], 16),
            int(r["線区コード(16進)"], 16),
            int(r["駅順コード(16進)"], 16),
        )
    except ValueError:
        continue
    sc[k] = r
coords = {}
md = {}
for r in csv.DictReader(open("../metrodroid_rail.csv", encoding="utf8")):
    try:
        md[(int(r["area"]), int(r["line"], 16), int(r["station"], 16))] = r
    except ValueError:
        pass
    try:
        la, lo = float(r["lat"]), float(r["lon"])
    except ValueError:
        continue
    if la or lo:
        coords[(int(r["area"]), int(r["line"], 16), int(r["station"], 16))] = (la, lo)

wd = []
for x in json.load(open("wd_codes.json", encoding="utf8")):
    code = x["code"].strip()
    if not re.fullmatch(r"[A-Za-z0-9\- ]*\d", code):
        continue  # telegraph codes (katakana) and the like
    c = None
    if "coord" in x:
        m = re.match(r"Point\(([-\d.]+) ([-\d.]+)\)", x["coord"])
        if m:
            c = (float(m.group(2)), float(m.group(1)))
    wd.append(
        dict(
            name=norm(x["ja"]),
            label=x["ja"],
            code=code.replace(" ", ""),
            op=x.get("opja", ""),
            line=x.get("lineja", ""),
            c=c,
        )
    )
by_name = collections.defaultdict(list)
for x in wd:
    by_name[x["name"]].append(x)


def station_ja(k):
    if k in sc:
        return sc[k]
    r = md.get(k)
    if r and r["name"] and r["oper"] != "試験":
        line = r["line_local"] or ""
        if line and not line.endswith("線"):
            line += "線"
        return {"駅名": r["name"], "線区名": line or "-", "会社名": r["oper"]}
    return None


def line_eq(a, b):
    f = lambda s: re.sub(r"(本線|線)$", "", s)
    return a and b and f(a) == f(b)


# ---- pass 0: typical position of each line, to catch wrong coordinates
files = sorted(glob.glob(FILES + "/Area*/line_*.txt"))
line_pts = collections.defaultdict(list)
for path in files:
    area = int(re.search(r"Area(\d)", path).group(1))
    for raw in open(path, encoding="utf8"):
        p = raw.rstrip("\r\n").split(",")
        try:
            k = (area, int(p[0], 16), int(p[1], 16))
        except (ValueError, IndexError):
            continue
        if k in coords:
            line_pts[(path, p[2])].append(coords[k])
line_mid = {
    g: (sorted(a for a, b in v)[len(v) // 2], sorted(b for a, b in v)[len(v) // 2])
    for g, v in line_pts.items()
}

# ---- pass 1: candidates per station row
table = {}  # path -> list of [fields...]
cands = {}  # (area,line,st) -> list of codes
verified = {}  # False when the station has no coordinates to check the match
for path in files:
    area = int(re.search(r"Area(\d)", path).group(1))
    rows = []
    for raw in open(path, encoding="utf8"):
        p = raw.rstrip("\r\n").split(",")
        if len(p) < 6:
            continue
        p = p[:6]
        rows.append(p)
        try:
            k = (area, int(p[0], 16), int(p[1], 16))
        except ValueError:
            continue
        s = station_ja(k)
        if not s:
            continue
        name, here = s["駅名"], coords.get(k)
        mid = line_mid.get((path, p[2]))
        if here and mid and dist(here, mid) > 150000:
            here = None  # coordinates far from the rest of the line: not trusted
        checked = True
        found = list(by_name.get(name, []))
        if here:  # labels like 大阪メトロ梅田駅: contain the name and are close by
            found += [
                x
                for x in wd
                if x["c"]
                and name in x["name"]
                and x["name"] != name
                and dist(here, x["c"]) < 600
            ]
            near = [x for x in found if x["c"] and dist(here, x["c"]) < 2000]
            # items without coordinates are trusted only when no same-name station
            # with coordinates exists anywhere (no homonym elsewhere in Japan)
            nocoord = [x for x in found if not x["c"]]
            checked = bool(near) or (
                bool(nocoord) and all(not x["c"] for x in by_name.get(name, []))
            )
            found = near or nocoord
        else:
            # no position for this station: trust the name only if it has no homonym
            checked = len({x["c"] for x in by_name.get(name, [])}) <= 1
        found = [x for x in found if not x["op"] or x["op"] == s["会社名"]]
        on_line = [x for x in found if line_eq(x["line"], s["線区名"])]
        if on_line:
            found = on_line
        cands[k] = sorted({x["code"] for x in found})
        verified[k] = checked
    table[path] = (area, rows)

# ---- pass 2: per line, keep the codes that fit the line's numbering prefix
chosen = {}
groups = []
for path, (area, rows) in table.items():
    by_line = collections.OrderedDict()
    for p in rows:
        try:
            k = (area, int(p[0], 16), int(p[1], 16))
        except ValueError:
            k = None
        by_line.setdefault(p[2], []).append(k)
    groups += list(by_line.values())
for keys in groups:
    votes = collections.Counter()
    for k in keys:
        if k and len(cands.get(k, [])) == 1 and verified.get(k):
            votes[prefix(cands[k][0])] += 1
    for k in keys:
        if not k or not cands.get(k):
            continue
        c = cands[k]
        if not verified.get(k):
            # same name elsewhere in Japan: only trust prefixes already seen on this line
            c = [x for x in c if votes.get(prefix(x), 0) >= 2]
        if votes:
            top, n = votes.most_common(1)[0]
            fit = [x for x in c if prefix(x) == top]
            if fit:
                c = fit
            elif len(c) > 1 or (n >= 3 and n >= 0.6 * sum(votes.values())):
                c = [] if len(c) > 1 else c
                if (
                    len(c) == 1
                    and n >= 3
                    and n >= 0.6 * sum(votes.values())
                    and prefix(c[0]) not in {p for p, m in votes.items() if m >= 2}
                ):
                    c = []
        if len(c) == 1:
            chosen[k] = c[0]
    # fill gaps where both neighbours share the prefix and the numbers step by the index
    idx = [k for k in keys if k]
    for i, k in enumerate(idx):
        if k in chosen:
            continue
        lo = next((j for j in range(i - 1, -1, -1) if idx[j] in chosen), None)
        hi = next((j for j in range(i + 1, len(idx)) if idx[j] in chosen), None)
        if (
            hi is None
            and lo is not None
            and lo >= 1
            and lo == i - 1
            and idx[lo - 1] in chosen
        ):
            # one past the end of the line: continue a clean run of two
            a, b = chosen[idx[lo - 1]], chosen[idx[lo]]
            if (
                prefix(a) == prefix(b)
                and num(a) is not None
                and num(b) is not None
                and abs(num(b) - num(a)) == 1
            ):
                n = num(b) + (num(b) - num(a))
                if n > 0:
                    chosen[k] = prefix(b) + str(n).zfill(len(b) - len(prefix(b)))
            continue
        if lo is None or hi is None:
            continue
        a, b = chosen[idx[lo]], chosen[idx[hi]]
        na, nb = num(a), num(b)
        if prefix(a) != prefix(b) or na is None or nb is None:
            continue
        step = 1 if nb > na else -1
        if abs(nb - na) != hi - lo:
            continue
        width = len(a) - len(prefix(a))
        chosen[k] = prefix(a) + str(na + step * (i - lo)).zfill(width)

# ---- JR East and JR Kyushu numbers start with J, JR Central ones with C: a JR
# station that got another letter took the number of a subway or private
# station with the same name (仙台 -> Sendai subway T07)
JR_FIRST = {"東日本旅客鉄道": "J", "九州旅客鉄道": "J", "東海旅客鉄道": "C"}
for k in list(chosen):
    s = station_ja(k)
    first = JR_FIRST.get(s["会社名"]) if s else None
    if first and not chosen[k].startswith(first):
        del chosen[k]
# ---- a prefix seen once or twice on a line where another one is common
for keys in groups:
    c = collections.Counter(prefix(chosen[k]) for k in keys if k in chosen)
    if not c:
        continue
    top, n = c.most_common(1)[0]
    if n >= 3:
        for k in keys:
            if k in chosen and prefix(chosen[k]) != top and c[prefix(chosen[k])] <= 2:
                del chosen[k]

# ---- a number used by two stations of one line is wrong for at least one: drop it
for keys in groups:
    seen = collections.Counter(chosen[k] for k in keys if k in chosen)
    for k in keys:
        if k in chosen and seen[chosen[k]] > 1:
            del chosen[k]

# ---- write tables and collect glyphs
chars = set()
tot = have = 0
for path, (area, rows) in table.items():
    out = []
    for p in rows:
        try:
            k = (area, int(p[0], 16), int(p[1], 16))
        except ValueError:
            k = None
        s = station_ja(k) if k else None
        code = chosen.get(k, "") if k else ""
        lj = s["線区名"] if s and s["線区名"] != "-" else ""
        sj = s["駅名"] if s else ""
        lj, sj = lj.replace(",", "、"), sj.replace(",", "、")
        chars.update(lj + sj)
        if s:
            tot += 1
            have += bool(code)
        out.append(",".join(p + [code, lj, sj]))
    open(path, "w", encoding="utf8", newline="\n").write("\n".join(out) + "\n")
print("stations", tot, "with number", have)

# Japanese menus (Eki Log UI)
chars.update(
    open(
        os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui_ja.txt"),
        encoding="utf8",
    )
    .read()
    .replace("\n", "")
)

# ---- characters for tools/gen_font.py (Shinonome 12 px, public domain)
cps = sorted(ord(c) for c in chars if ord(c) > 0x20 and ord(c) < 0x10000)
open(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "jp_chars.txt"),
    "w",
    encoding="utf8",
    newline="\n",
).write("".join(chr(c) for c in cps) + "\n")
print("characters", len(cps), "- now run tools/gen_font.py")
