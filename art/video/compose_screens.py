# Builds the video's Flipper screens that show a received callsign. They are real captures
# of the app (from the 2026-11-28 on-air session) with the callsign replaced by N0CALL,
# pasted from real N0CALL renders in the same fonts. Sources (with the real callsign)
# stay out of the repo: pass their folder as argv[1].
import os, struct, sys, zlib

SRC = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'screens')
ORANGE, BLACK = (254, 138, 44), (0, 0, 0)

def load(path):
    d = open(path, 'rb').read()
    w, h = struct.unpack('>II', d[16:24])
    i, idat = 8, b''
    while i < len(d):
        n = struct.unpack('>I', d[i:i + 4])[0]
        if d[i + 4:i + 8] == b'IDAT': idat += d[i + 8:i + 8 + n]
        i += 12 + n
    raw = zlib.decompress(idat)
    stride = 1 + w * 3
    s = w // 128  # captures are 128x64 times an integer scale
    return [[raw[(y * s) * stride + 1 + (x * s) * 3] == 0 for x in range(128)] for y in range(64)]

def save(path, g):
    rows = b''.join(b'\x00' + b''.join(bytes(BLACK if g[y][x] else ORANGE) for x in range(128)) for y in range(64))
    def chunk(t, c): return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c) & 0xFFFFFFFF)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 128, 64, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))

def cols(g, y0, y1, x0=0, x1=128):
    return [x for x in range(x0, x1) if any(g[y][x] for y in range(y0, y1))]

def crop(g, y0, y1, x0, x1):
    return [row[x0:x1] for row in g[y0:y1]]

def paste(g, bm, x, y):
    for dy, row in enumerate(bm):
        for dx, v in enumerate(row):
            if 0 <= y + dy < 64 and 0 <= x + dx < 128: g[y + dy][x + dx] = v

def clear(g, y0, y1, x0, x1):
    for y in range(y0, y1):
        for x in range(x0, x1): g[y][x] = False

def bottom(g, y0, y1, x0, x1):
    return max(y for y in range(y0, y1) if any(g[y][x] for x in range(x0, x1)))

def words(g, y0, y1, min_gap=3):
    """Split a text line into word spans (x0, x1) by runs of >= min_gap empty columns."""
    c = cols(g, y0, y1)
    spans, start, prev = [], c[0], c[0]
    for x in c[1:]:
        if x - prev > min_gap:
            spans.append((start, prev + 1)); start = x
        prev = x
    spans.append((start, prev + 1))
    return spans

# N0CALL as the app draws it: FontPrimary (old callsign page, centred at y=24) and
# FontSecondary (settings value, row 1).
prim = load(os.path.join(SRC, 'n0call-primary.png'))
px = cols(prim, 16, 31); prim_bm = crop(prim, 16, 31, px[0], px[-1] + 1)
sec = load(os.path.join(OUT, 'settings.png'))
sx = cols(sec, 12, 22, 80, 128); sec_bm = crop(sec, 12, 22, sx[0], sx[-1] + 1)

# "Your callsign? N0CALL": same position and font as the old page -> copy the band.
g = load(os.path.join(SRC, 'confirm.png'))
clear(g, 16, 31, 0, 128)
paste(g, prim_bm, px[0], 16)
save(os.path.join(OUT, 'w5-confirm.png'), g)

# "Did your radio show / N0CALL /FLPR ?": line 2 (FontPrimary, rows 13..24).
g = load(os.path.join(SRC, 'ask.png'))
spans = words(g, 13, 25)
call_x0, call_x1 = spans[0]
rest = crop(g, 13, 25, spans[1][0], spans[-1][1])
gap = spans[1][0] - call_x1
clear(g, 13, 25, 0, 128)
yb = bottom(prim, 16, 31, 0, 128) - 16  # prim_bm baseline row inside the bitmap
y_line = bottom(load(os.path.join(SRC, 'ask.png')), 13, 25, call_x0, call_x1)  # original baseline
paste(g, prim_bm, call_x0, y_line - yb)
paste(g, rest, call_x0 + len(prim_bm[0]) + gap, 13)
save(os.path.join(OUT, 'w8-ask.png'), g)

# "On frequency ... Heard: N0CALL": line 3 (FontSecondary, rows 33..43).
g = load(os.path.join(SRC, 'calibrated.png'))
spans = words(g, 33, 44, min_gap=2)
heard_end = spans[0][1]  # "Heard:"
x_call = spans[1][0]
y_line = bottom(g, 33, 44, x_call, 128)
clear(g, 33, 44, x_call, 128)
sb = bottom(sec, 12, 22, sx[0], sx[-1] + 1) - 12
paste(g, sec_bm, x_call, y_line - sb)
save(os.path.join(OUT, 'w4-calibrated.png'), g)

# "Key your radio ... Hearing you...": the new page with the footer of a receiving frame.
g = load(os.path.join(OUT, 'w3-keyup.png'))
src = load(os.path.join(SRC, 'hearing.png'))
for y in range(54, 64): g[y] = list(src[y])
save(os.path.join(OUT, 'w3b-hearing.png'), g)

# Transmitting (no callsign on it): as captured.
save(os.path.join(OUT, 'w7-transmitting.png'), load(os.path.join(SRC, 'transmitting.png')))
print('ok')
