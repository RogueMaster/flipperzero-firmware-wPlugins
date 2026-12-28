"""tales.txt -> assets/tales.bin, the story's words. Run after editing tales.txt; checks as it goes.

Layout, little endian: "LT1", 0, u16 storyteller[7], u16 boss[6], u16 log[6][8], then at those offsets
  storyteller: name\\0, then { conditions, 0, u16 passage }, 0xff
  passage:     text\\0, count, then { conditions, 0, label\\0, effects, 0, u16 next (0 none) }
  log:         text\\0
A condition or effect is two bytes: what (tale.c has the same list) and its argument.
"""

import re, struct, sys, pathlib

NPC = "MAREN ISOLDE CORIN MERRIN YARA TOBIN VERITY".split()
TALE = "maren loom ferry bell well letter".split()
FLAG = "lit roads kept rest spared ferry rang shared opened truth".split()
MAT = "timber stone iron herb".split()
LOOT = "gel pelt tusk ember bone silk venom horn".split()
ITEM = "bread tonic stew stone rod".split()
LAST = dict(maren=6, loom=3, ferry=3, bell=3, well=3, letter=3)
TEXT, LABEL, EFFECTS = 419, 26, 6
used, linked = set(), set()


def num(v, top):
    assert 0 <= int(v) <= top, f"{v} is over {top}"
    return int(v)


def pair(kind, i, n):  # which of 8, how many of 32
    return bytes([kind, i << 5 | num(n, 31)])


def cond(s):
    w = s.split()
    neg = w[0].startswith("!")
    op = w[0].lstrip("!")
    if op == "st":
        return bytes([1, TALE.index(w[1]) << 4 | num(w[2], LAST[w[1]])])
    if op == "flag":
        used.add(w[1])
        return bytes([3 if neg else 2, FLAG.index(w[1])])
    if op == "relic":
        return bytes([5 if neg else 4, num(w[1], 5)])
    if op == "shards":
        return bytes([7 if neg else 6, num(w[1], 5)])
    sys.exit(f"condition? {s}")


def effect(s):
    w = s.split()
    if w[0] == "st":
        return bytes([1, TALE.index(w[1]) << 4 | num(w[2], LAST[w[1]])])
    if w[0] == "flag":
        linked.add(w[1])
        return bytes([2, FLAG.index(w[1])])
    if w[0] == "coins":  # by the five
        return bytes([3, num(w[1], 255)])
    if w[0] == "xp":  # by the five
        return bytes([4, num(w[1], 255)])
    if w[0] == "give":
        return pair(5, MAT.index(w[1]), w[2])
    if w[0] == "loot":
        return pair(6, LOOT.index(w[1]), w[2])
    if w[0] == "item":
        return pair(7, ITEM.index(w[1]), w[2])
    sys.exit(f"effect? {s}")


def items(s, f):
    out = [f(p.strip()) for p in s.split(",") if p.strip()]
    assert len(out) <= EFFECTS, s
    return b"".join(out) + b"\0"


def words(s, top, what):
    # {dirN} {wayN} {townN} become a control byte and a digit; they print as up to 24 letters
    grown = re.sub(r"\{\w+\}", "x" * 16, s)
    assert len(grown) <= top, f"{what}: {len(grown)} is over {top}"
    s = re.sub(r"\{dir(\d)\}", "\x01\\1", s)
    s = re.sub(r"\{way(\d)\}", "\x02\\1", s)
    s = re.sub(r"\{town(\d)\}", "\x03\\1", s)
    assert "{" not in s and all(
        32 <= ord(c) < 127 or c in "\x01\x02\x03" for c in s
    ), what
    return s.encode() + b"\0"


root = pathlib.Path(__file__).resolve().parent.parent
npc, node, boss, log, cur = {}, {}, {}, {}, None
for ln, line in enumerate((root / "tales.txt").read_text().splitlines(), 1):
    line = line.strip()
    if not line or line.startswith("#"):
        continue
    part = [p.strip() for p in line.split("|")]
    if line.startswith("@npc"):
        cur = npc[part[0].split()[1]] = dict(name=part[1], when=[])
    elif line.startswith("@node"):
        name = line.split()[1]
        assert name not in node, f"line {ln}: {name} twice"
        cur = node[name] = dict(text="", opt=[])
    elif line.startswith("@boss"):
        boss[int(part[0].split()[1])] = part[1]
    elif line.startswith("@log"):
        _, t, s = part[0].split()
        log[TALE.index(t), int(s)] = part[1]
    elif line.startswith("when"):
        cur["when"].append((part[0][4:], part[1]))
    elif line.startswith(">"):
        part += [""] * (4 - len(part))
        cur["opt"].append((part[0][1:].strip(), *part[1:4]))
    else:
        cur["text"] = (cur["text"] + " " + line).strip()

assert list(npc) and set(npc) == set(NPC) and set(boss) == set(range(6))
out = bytearray(b"LT1\0" + bytes(2 * (7 + 6 + 48)))
at, fix = {}, []
seen = set(boss.values()) | {n for p in npc.values() for _, n in p["when"]}
for name, n in node.items():
    at[name] = len(out)
    out += words(n["text"], TEXT, name)
    assert (
        not n["opt"]
        or any(not c for _, c, _, _ in n["opt"])
        or name in ("m2", "i2a", "n2", "t2")
    ), name
    out.append(len(n["opt"]))
    for label, c, e, nxt in n["opt"]:
        out += items(c, cond) + words(label, LABEL, name) + items(e, effect)
        fix.append((len(out), nxt))
        seen.add(nxt)
        out += b"\0\0"
assert not (lost := set(node) - seen), f"never reached: {lost}"
for i, k in enumerate(NPC):
    struct.pack_into("<H", out, 4 + 2 * i, len(out))
    out += words(npc[k]["name"], 24, k)
    assert npc[k]["when"][-1][0].strip() == "", f"{k} can be left speechless"
    for c, n in npc[k]["when"]:
        out += items(c, cond)
        fix.append((len(out), n))
        out += b"\0\0"
    out.append(255)
for i in range(6):
    fix.append((4 + 14 + 2 * i, boss[i]))
for (t, s), text in log.items():
    struct.pack_into("<H", out, 4 + 14 + 12 + 16 * t + 2 * s, len(out))
    out += words(text, TEXT, f"log {t} {s}")
for o, n in fix:
    struct.pack_into("<H", out, o, at[n] if n else 0)
assert used <= linked, f"flags never set: {used - linked}"
assert len(out) < 65536
(root / "assets").mkdir(exist_ok=True)
(root / "assets/tales.bin").write_bytes(out)
print(
    f"{len(node)} passages, {sum(len(n['text'].split()) for n in node.values())} words, {len(out)} bytes"
)
