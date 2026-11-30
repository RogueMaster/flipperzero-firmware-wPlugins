# Generates app/images/qr_docs.png: the setup-guide URL as a QR code for the Flipper
# screen (2 px per module, 1-module quiet zone, black on white). Needs `segno`:
#   python3 -m venv /tmp/q && /tmp/q/bin/pip install segno && /tmp/q/bin/python art/qr.py
import os, struct, zlib, sys
import segno

URL = sys.argv[1] if len(sys.argv) > 1 else 'https://github.com/jdmills-edu/flipper-dstar-hotspot'
SCALE, BORDER = 2, 1
q = segno.make(URL, error='l', micro=False)
rows = [list(r) for r in q.matrix_iter(scale=SCALE, border=BORDER)]
h, w = len(rows), len(rows[0])
raw = b''.join(b'\x00' + bytes(0 if px else 255 for px in r) for r in rows)  # 8-bit gray
def chunk(t, d):
    return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'app', 'images', 'qr_docs.png')
with open(out, 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
print(f'{out}: {w}x{h}, QR version {q.version}, {URL}')
