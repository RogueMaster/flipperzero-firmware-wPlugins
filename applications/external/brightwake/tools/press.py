# Presses real buttons on the Flipper over USB, and takes pictures. For checking a build on the device.
# Usage: ~/.ufbt/toolchain/arm64-darwin/bin/python3.11 tools/press.py ok down:3 wait:2 hold:left back shot:/path/out.png ...
# hold:left is Back and Left together.
import glob, subprocess, sys, time, serial, pathlib

PORT = (
    glob.glob("/dev/cu.usbmodemflip_*")
    + glob.glob("/dev/ttyACM*")
    + ["no Flipper found"]
)[0]


def port():
    p = serial.Serial(PORT, 230400, timeout=0.05)
    time.sleep(0.2)
    p.write(b"\x03\r")
    time.sleep(0.2)
    return p


s = port()
for a in sys.argv[1:]:
    k, _, n = a.partition(":")
    if k == "wait":
        time.sleep(float(n))
    elif k == "shot":
        s.close()
        subprocess.run(
            [sys.executable, str(pathlib.Path(__file__).with_name("screen.py")), n],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        s = port()
    elif k == "hold":
        for q in (
            "back press",
            f"{n} press",
            f"{n} short",
            f"{n} release",
            "back release",
        ):
            s.write(f"input send {q}\r".encode())
            time.sleep(0.06)
    else:
        for _ in range(int(n or 1)):
            for e in ("press", "short", "release"):
                s.write(f"input send {k} {e}\r".encode())
                time.sleep(0.06)
            time.sleep(0.08)
s.close()
