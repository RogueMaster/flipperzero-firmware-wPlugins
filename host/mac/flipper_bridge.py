#!/usr/bin/env python3
"""The Flipper's MMDVM serial port on a Mac, relayed to MMDVMHost in a container over UDP.

Containers on a Mac (Docker Desktop, podman machine) run in a Linux VM that can't see the
Mac's USB serial ports. MMDVMHost has a UDP modem transport (Protocol=udp): it sends the
MMDVM byte stream as datagrams to ModemAddress:ModemPort and reads the replies from there.
This script is that address: it owns /dev/cu.usbmodemflip_* on the Mac and copies bytes both
ways. Only the standard library, so there is nothing to install.

usage: flipper_bridge.py check            find the MMDVM port, make sure it answers, print it
       flipper_bridge.py relay [--port P] [--listen 127.0.0.1:3334]

check: with the app's USB setting on "PC" the Flipper is two ports (CLI first, MMDVM second);
on "Pi-Star" it is one port, the MMDVM one. If the MMDVM port is there but silent, the app is
relaunched once over the CLI (the same recovery as host/mmdvmhost/preflight.sh on Linux).
relay: the container's MMDVMHost reaches the Mac at host.docker.internal (or
host.containers.internal); Docker Desktop and podman deliver that traffic to the Mac's
loopback, so the bridge listens on 127.0.0.1 only. It answers the first peer that writes to
it, sends nothing until then, and exits if the Flipper disconnects (the app exited).
"""
import glob
import os
import re
import select
import signal
import socket
import sys
import termios
import time
import tty

APP_FAP = "/ext/apps/Sub-GHz/dstar_hotspot.fap"
GET_VERSION = b"\xe0\x03\x00"


def log(msg):
    print(f"bridge: {msg}", file=sys.stderr, flush=True)


def flipper_ports():
    """Flipper serial ports, in interface order (the CLI comes first)."""
    def key(p):
        m = re.search(r"(\d+)$", p)
        return (re.sub(r"\d+$", "", p), int(m.group(1)) if m else 0)
    return sorted(glob.glob("/dev/cu.usbmodemflip_*"), key=key)


def open_raw(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        tty.setraw(fd)
        attrs = termios.tcgetattr(fd)
        attrs[4] = attrs[5] = termios.B115200
        attrs[2] |= termios.CLOCAL | termios.CREAD
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
        termios.tcflush(fd, termios.TCIOFLUSH)
    except Exception:
        os.close(fd)
        raise
    return fd


def probe(path, wait=2.0):
    """True if GET_VERSION on this port gets an MMDVM frame back (E0, length, 00)."""
    try:
        fd = open_raw(path)
    except OSError:
        return False
    try:
        os.write(fd, GET_VERSION)
        got = b""
        end = time.monotonic() + wait
        while len(got) < 3 and time.monotonic() < end:
            r, _, _ = select.select([fd], [], [], max(0.0, end - time.monotonic()))
            if r:
                got += os.read(fd, 64)
        return len(got) >= 3 and got[0] == 0xE0 and got[2] == 0x00
    except OSError:
        return False
    finally:
        os.close(fd)


def cli_send(line):
    """One line to the Flipper CLI (the first port); it may vanish as the app re-enumerates USB."""
    ports = flipper_ports()
    if not ports:
        return False
    try:
        fd = open_raw(ports[0])
        os.write(fd, f"\r{line}\r".encode())
        time.sleep(0.2)
        os.close(fd)
        return True
    except OSError:
        return False


def wait_ports(n, timeout=15.0):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if len(flipper_ports()) == n:
            time.sleep(1)
            return True
        time.sleep(0.5)
    return False


def find_mmdvm():
    ports = flipper_ports()
    if len(ports) == 1:
        if probe(ports[0]):
            log(f"Flipper MMDVM port: {ports[0]} (answering; the app's USB setting is Pi-Star)")
            return ports[0]
        log("No Flipper MMDVM port: the Flipper is connected but the app isn't running.")
        log("Start the D-STAR Hotspot app on the Flipper (Apps > Sub-GHz).")
        return None
    if len(ports) < 2:
        log("No Flipper found (/dev/cu.usbmodemflip_*). Plug it in and start the D-STAR Hotspot app.")
        return None
    port = ports[-1]
    if os.environ.get("PREFLIGHT_FORCE_RELAUNCH") or not probe(port):
        log("The Flipper's MMDVM port isn't answering; relaunching the app once...")
        cli_send("loader close")
        wait_ports(1)
        cli_send(f"loader open {APP_FAP}")
        wait_ports(2)
        ports = flipper_ports()
        port = ports[-1] if len(ports) >= 2 else None
        if not port or not probe(port):
            log("Still no answer. Quit qFlipper or any other program using the Flipper,")
            log("exit and restart the D-STAR Hotspot app on the Flipper, then run this again.")
            return None
    log(f"Flipper MMDVM port: {port} (answering)")
    return port


def relay(port, listen):
    host, _, p = listen.rpartition(":")
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((host or "127.0.0.1", int(p)))
    fd = open_raw(port)
    peer = None
    stop = []
    for s in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(s, lambda *_: stop.append(1))
    log(f"relaying {port} <-> udp {host}:{p}")
    try:
        while not stop:
            try:
                r, _, _ = select.select([fd, sock], [], [], 0.5)
            except InterruptedError:
                continue
            if sock in r:
                data, addr = sock.recvfrom(2048)
                if peer is None:
                    peer = addr
                    log(f"MMDVMHost connected from {addr[0]}:{addr[1]}")
                elif addr != peer:
                    if addr[0] != peer[0]:
                        continue  # someone else; MMDVMHost always writes from the same place
                    peer = addr   # MMDVMHost restarted on a new source port
                view = memoryview(data)
                while view:
                    try:
                        view = view[os.write(fd, view):]
                    except BlockingIOError:
                        select.select([], [fd], [], 0.5)
            if fd in r:
                data = os.read(fd, 4096)
                if not data:
                    raise OSError("end of file")
                if peer is not None:
                    sock.sendto(data, peer)
    except OSError as e:
        if stop:
            return 0
        log(f"The Flipper's port closed ({e}): the app exited or the Flipper was unplugged.")
        return 1
    finally:
        os.close(fd)
        sock.close()
    return 0


def main(argv):
    if not argv or argv[0] not in ("check", "relay"):
        print(__doc__, file=sys.stderr)
        return 2
    if argv[0] == "check":
        port = find_mmdvm()
        if not port:
            return 1
        print(port)
        return 0
    port, listen = None, "127.0.0.1:3334"
    args = argv[1:]
    while args:
        a = args.pop(0)
        if a == "--port" and args:
            port = args.pop(0)
        elif a == "--listen" and args:
            listen = args.pop(0)
        else:
            print(__doc__, file=sys.stderr)
            return 2
    port = port or find_mmdvm()
    if not port:
        return 1
    return relay(port, listen)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
