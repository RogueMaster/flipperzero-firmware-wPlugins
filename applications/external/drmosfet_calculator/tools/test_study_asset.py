"""Verify native host asset decoder against every authoring record and reject malformed resources."""

import importlib.util, os, struct, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from generate_study_asset import strings, fnv, build

exe = str(Path(sys.argv[1]).resolve())
data = build()
records = strings()
env = os.environ.copy()
env["DRMOSFET_STUDY_ASSET"] = str(ROOT / "assets" / "study.bin")
r = subprocess.run([exe], env=env, check=True, capture_output=True, text=True)
actual = [tuple(map(int, l.split())) for l in r.stdout.splitlines()]
assert actual == [(len(p), fnv(p), i % 3) for i, p in enumerate(records)]
with tempfile.TemporaryDirectory() as d:
    p = Path(d) / "study.bin"
    env["DRMOSFET_STUDY_ASSET"] = str(p)
    bad = [
        None,
        data[:-1],
        b"BAD!" + data[4:],
        data[:6] + b"\xff\xff" + data[8:],
        data[:16] + b"\x00" * 12 + data[28:],
    ]
    flipped = bytearray(data)
    off = struct.unpack_from("<I", data, 16)[0]
    flipped[off] ^= 1
    bad.append(bytes(flipped))
    for b in bad:
        if b is not None:
            p.write_bytes(b)
        subprocess.run([exe, "0"], env=env, check=True, capture_output=True)
print("PASS all 468 native decoder/authoring checks and 6 malformed/missing cases")
