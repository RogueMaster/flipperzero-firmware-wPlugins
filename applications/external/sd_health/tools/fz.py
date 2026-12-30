import os, time, select, sys, glob, tty


def open_fz():
    fd = os.open(
        sorted(glob.glob("/dev/ttyACM*"))[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK
    )
    tty.setraw(fd)
    return fd


def cmd(fd, c, t=6):
    os.write(fd, c.encode() + b"\r\n")
    out = b""
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try:
                out += os.read(fd, 32768)
            except BlockingIOError:
                pass
            if out.rstrip().endswith(b">:"):
                break
    return out.decode(errors="replace")


if __name__ == "__main__":
    fd = open_fz()
    cmd(fd, "")
    cmd(fd, "")
    for c in sys.argv[1:]:
        print(cmd(fd, c, 20))
