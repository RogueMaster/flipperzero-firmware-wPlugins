#!/usr/bin/env python3
"""Read the Flipper Ultra Entropy USB stream.

The app shows up as a second virtual COM port (the first is the Flipper
CLI). On Linux with host/99-flipper-ultra-entropy.rules installed it is
/dev/flipper-ultra-entropy, otherwise usually /dev/ttyACM1; on macOS the
second of the /dev/cu.usbmodemflip_* ports.

Commands:
  stats  read bytes and print throughput and simple statistics
  dump   save bytes to a file (for ent, dieharder, PractRand, NIST tools)
  feed   mix bytes into the Linux kernel pool (/dev/random)

Python 3.8+, standard library only. SPDX-License-Identifier: MIT
"""
import argparse
import fcntl
import os
import struct
import sys
import time
import tty

RNDADDENTROPY = 0x40085203  # _IOW('R', 0x03, int[2])


def open_port(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOCTTY)
    if os.isatty(fd):
        tty.setraw(fd)  # no line discipline: bytes pass through untouched
    return fd


def read_exact(fd, n):
    chunks, have = [], 0
    while have < n:
        b = os.read(fd, min(65536, n - have))
        if not b:
            raise EOFError("port closed")
        chunks.append(b)
        have += len(b)
    return b"".join(chunks)


def human(n):
    for unit in ("B", "KiB", "MiB", "GiB"):
        if n < 1024 or unit == "GiB":
            return f"{n:.1f} {unit}" if unit != "B" else f"{n} B"
        n /= 1024
    return str(n)


def cmd_stats(args):
    fd = open_port(args.port)
    t0 = time.monotonic()
    data = read_exact(fd, args.bytes)
    dt = time.monotonic() - t0
    os.close(fd)

    n = len(data)
    hist = [0] * 256
    for b in data:
        hist[b] += 1
    expected = n / 256
    chi2 = sum((h - expected) ** 2 / expected for h in hist)
    ones = sum(bin(b).count("1") * c for b, c in enumerate(hist))
    mean = sum(b * c for b, c in enumerate(hist)) / n
    print(f"read       {human(n)} in {dt:.2f} s, {human(n / dt)}/s")
    print(f"mean       {mean:.3f}  (127.5 expected)")
    print(f"ones       {ones / (8 * n):.5f}  (0.5 expected)")
    # 255 degrees of freedom: 99% of random inputs land in about 200..315
    verdict = (
        "ok"
        if 200 < chi2 < 315
        else "SUSPICIOUS (re-run: about 2% of good runs land here)"
    )
    print(f"chi2 bytes {chi2:.1f}  {verdict}")


def cmd_dump(args):
    fd = open_port(args.port)
    left = args.bytes
    with open(args.file, "wb") as f:
        while left:
            b = os.read(fd, min(65536, left))
            if not b:
                raise EOFError("port closed")
            f.write(b)
            left -= len(b)
    os.close(fd)
    print(f"wrote {human(args.bytes)} to {args.file}")


def cmd_feed(args):
    if not sys.platform.startswith("linux"):
        sys.exit("feed works on Linux only")
    if args.credit and not 0 < args.credit <= 8:
        sys.exit("--credit must be in (0, 8] bits per byte")
    fd = open_port(args.port)
    rnd = os.open("/dev/random", os.O_WRONLY)
    fed = 0
    try:
        while True:
            data = read_exact(fd, args.chunk)
            if args.credit:
                bits = int(len(data) * args.credit)
                fcntl.ioctl(
                    rnd, RNDADDENTROPY, struct.pack("ii", bits, len(data)) + data
                )
            else:
                os.write(rnd, data)  # mixed in, no entropy credited
            fed += len(data)
            if args.verbose:
                print(f"fed {human(fed)}", end="\r", flush=True)
            time.sleep(args.interval)
    except KeyboardInterrupt:
        pass
    finally:
        os.close(rnd)
        os.close(fd)


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    p.add_argument(
        "port", help="serial port of the stream, e.g. /dev/flipper-ultra-entropy"
    )
    sub = p.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("stats", help="throughput and simple statistics")
    s.add_argument("-n", "--bytes", type=int, default=1 << 20)
    s.set_defaults(func=cmd_stats)

    d = sub.add_parser("dump", help="save bytes to a file")
    d.add_argument("file")
    d.add_argument("-n", "--bytes", type=int, default=16 << 20)
    d.set_defaults(func=cmd_dump)

    f = sub.add_parser("feed", help="mix bytes into /dev/random (Linux)")
    f.add_argument("--chunk", type=int, default=64, help="bytes per write (default 64)")
    f.add_argument(
        "--interval", type=float, default=1.0, help="seconds between writes (default 1)"
    )
    f.add_argument(
        "--credit",
        type=float,
        default=0,
        help="entropy to credit, bits per byte (needs root; default 0: mix only)",
    )
    f.add_argument("-v", "--verbose", action="store_true")
    f.set_defaults(func=cmd_feed)

    args = p.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
