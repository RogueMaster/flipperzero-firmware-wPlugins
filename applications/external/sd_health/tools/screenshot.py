# Grab the Flipper screen over the RPC protocol and save a PNG.
import os, sys, time, select

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fz
from PIL import Image


def varint(n):
    out = b""
    while True:
        b = n & 0x7F
        n >>= 7
        out += bytes([b | 0x80 if n else b])
        if not n:
            return out


def field_bytes(num, payload):
    return varint((num << 3) | 2) + varint(len(payload)) + payload


def field_int(num, v):
    return varint(num << 3) + varint(v)


def msg(cid, num, payload=b""):
    m = field_int(1, cid) + field_bytes(num, payload)
    return varint(len(m)) + m


def rd(fd, t=3):
    out = b""
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try:
                out += os.read(fd, 4096)
            except BlockingIOError:
                pass
    return out


def parse_varint(b, i):
    n = 0
    s = 0
    while True:
        c = b[i]
        i += 1
        n |= (c & 0x7F) << s
        s += 7
        if not c & 0x80:
            return n, i


def find_frame(buf):
    # walk length-delimited PB_Main messages, find field 22 -> field 1 bytes
    i = 0
    while i < len(buf):
        try:
            L, j = parse_varint(buf, i)
        except IndexError:
            return None
        m = buf[j : j + L]
        i = j + L
        k = 0
        while k < len(m):
            key, k = parse_varint(m, k)
            f, wt = key >> 3, key & 7
            if wt == 0:
                _, k = parse_varint(m, k)
            elif wt == 2:
                ln, k = parse_varint(m, k)
                val = m[k : k + ln]
                k += ln
                if f == 22:
                    q = 0
                    while q < len(val):
                        kk, q = parse_varint(val, q)
                        if kk >> 3 == 1 and kk & 7 == 2:
                            l2, q = parse_varint(val, q)
                            return val[q : q + l2]
                        elif kk & 7 == 0:
                            _, q = parse_varint(val, q)
                        else:
                            break
            else:
                break
    return None


def screenshot(path, scale=4):
    fd = fz.open_fz()
    fz.cmd(fd, "")
    os.write(fd, b"start_rpc_session\r")
    rd(fd, 1)
    os.write(fd, msg(1, 20))
    buf = rd(fd, 2)
    data = None
    i = buf.find(b"\x08\x01")  # skip garbage before first message
    for off in range(0, min(64, len(buf))):
        data = find_frame(buf[off:])
        if data and len(data) == 1024:
            break
    os.write(fd, msg(2, 21))
    rd(fd, 0.5)
    os.write(fd, msg(3, 19))
    rd(fd, 1)
    os.close(fd)
    if not data or len(data) != 1024:
        raise SystemExit("no frame")
    img = Image.new("RGB", (128, 64))
    px = img.load()
    for y in range(64):
        for x in range(128):
            on = (data[(y // 8) * 128 + x] >> (y % 8)) & 1
            px[x, y] = (0, 0, 0) if on else (254, 138, 44)  # qFlipper palette
    img = img.resize((128 * scale, 64 * scale), Image.NEAREST)
    img.save(path)
    print(path)


if __name__ == "__main__":
    screenshot(sys.argv[1])
