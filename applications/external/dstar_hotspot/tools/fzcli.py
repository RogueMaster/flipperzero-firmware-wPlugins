#!/usr/bin/env python3
"""Small helpers for driving the Flipper and the D-STAR Hotspot app from the host.

Everything uses /dev/serial/by-id paths and write timeouts, so a wedged Flipper
fails a call instead of hanging it. Needs pyserial (the ufbt toolchain's python3 has it).

    from fzcli import Flipper
    f = Flipper()
    f.cmd('loader info')
    f.key('ok', 'short')          # press + short + release (a lone 'short' is dropped)
    f.launch(); f.close_app()     # 'loader open' / 'loader close' (the app re-enumerates USB)
    f.mmdvm_version()             # GET_VERSION on the app's MMDVM port, or None

Long presses (which arm TX / start the test transmission) are refused unless
allow_long=True is passed explicitly.
"""
import glob, time

import serial

APP_PATH = '/ext/apps/Sub-GHz/dstar_hotspot.fap'


def by_id(suffix):
    hits = sorted(glob.glob(f'/dev/serial/by-id/usb-Flipper_Devices*-{suffix}'))
    return hits[0] if hits else None


def wait_ports(n, timeout=15.0):
    """Wait until exactly n Flipper CDC ports exist (1 = CLI only, 2 = app running)."""
    end = time.time() + timeout
    while time.time() < end:
        if len(glob.glob('/dev/serial/by-id/usb-Flipper_Devices*')) == n:
            time.sleep(0.3)
            return True
        time.sleep(0.2)
    return False


class Flipper:
    def __init__(self):
        self.port = by_id('if00')
        if not self.port:
            raise RuntimeError('no Flipper CLI port under /dev/serial/by-id')

    def cmd(self, line, wait=0.5):
        """Run one CLI command; returns its output ('' if the port vanished, e.g. on app exit)."""
        try:
            s = serial.Serial(self.port, timeout=0.2, write_timeout=2)
        except serial.SerialException:
            return ''
        try:
            s.write(b'\r')
            time.sleep(0.2)
            s.read(4096)
            s.write(line.encode() + b'\r')
            time.sleep(wait)
            out, end = b'', time.time() + 3
            while time.time() < end:
                b = s.read(4096)
                if not b:
                    break
                out += b
            text = out.decode(errors='replace').replace('\r', '')
            return text.replace('>:', '').replace(line, '', 1).strip()
        except (serial.SerialException, OSError):
            return ''
        finally:
            try:
                s.close()
            except Exception:
                pass

    def key(self, name, kind='short', allow_long=False):
        if kind not in ('short', 'long'):
            raise ValueError(kind)
        if kind == 'long' and not allow_long:
            raise PermissionError('long presses arm TX / start the test TX: pass allow_long=True')
        try:
            s = serial.Serial(self.port, timeout=0.2, write_timeout=2)
        except serial.SerialException:
            return
        try:
            for t in ('press', kind, 'release'):
                s.write(f'input send {name} {t}\r'.encode())
                time.sleep(0.08)
            time.sleep(0.2)
            s.read(4096)
        except (serial.SerialException, OSError):
            pass  # the app may exit on Back and take the port with it
        finally:
            try:
                s.close()
            except Exception:
                pass

    def app_running(self):
        return 'D-STAR Hotspot' in self.cmd('loader info')

    def launch(self):
        self.cmd(f'loader open {APP_PATH}', wait=1.0)
        ok = wait_ports(2)
        self.port = by_id('if00')
        return ok

    def close_app(self):
        self.cmd('loader close', wait=1.0)
        ok = wait_ports(1)
        self.port = by_id('if00')
        return ok


def mmdvm_version(tries=3):
    """Ask the app's MMDVM port for its version; returns the description or None."""
    port = by_id('if02')
    if not port:
        return None
    try:
        s = serial.Serial(port, 115200, timeout=0.5, write_timeout=2)
    except serial.SerialException:
        return None
    try:
        for _ in range(tries):
            s.write(b'\xE0\x03\x00')
            time.sleep(0.3)
            r = s.read(128)
            if len(r) > 23 and r[0] == 0xE0 and r[2] == 0x00:
                return r[23:r[1]].decode(errors='replace')
        return None
    except (serial.SerialException, OSError):
        return None
    finally:
        s.close()
