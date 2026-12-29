# Sends lines to the Flipper's command line and prints what comes back.
# Usage: ~/.ufbt/toolchain/arm64-darwin/bin/python3.11 tools/cli.py [-t seconds] "loader info" "log info" ...
# -t is how long to listen after the last one (default 1), for reading the log of a timing build.
import glob, sys, time, serial

PORT = (
    glob.glob("/dev/cu.usbmodemflip_*")
    + glob.glob("/dev/ttyACM*")
    + ["no Flipper found"]
)[0]
args, secs = sys.argv[1:], 1.0
if args[:1] == ["-t"]:
    secs, args = float(args[1]), args[2:]
s = serial.Serial(PORT, 230400, timeout=0.2)
time.sleep(0.3)
s.write(b"\x03\r")  # leave a log that is still running
time.sleep(0.5)
s.read(65536)


def listen(t):
    end = time.time() + t
    while time.time() < end:
        b = s.read(4096)
        if b:
            sys.stdout.write(b.decode("utf-8", "replace").replace("\r", ""))
            sys.stdout.flush()


for i, a in enumerate(args):
    s.write(a.encode() + b"\r")
    listen(secs if i == len(args) - 1 else 1.0)
s.write(b"\x03")
print()
