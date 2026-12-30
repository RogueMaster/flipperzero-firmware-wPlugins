#!/usr/bin/env python3
"""Claude Viewer helper: sends your Claude plan limits to a Flipper Zero over USB or Bluetooth.

Start it, choose USB or Bluetooth, and open Claude Viewer on the Flipper. Works on macOS, Linux
and Windows with Python 3.9 or newer, and needs Claude Code, signed in to a paid Claude plan
(Pro or higher).

The numbers come from Claude Code's own /usage command, which costs no tokens. This script
never sees your login. Only the plan name, percentages, times and credits spent go to the
Flipper, and nothing goes anywhere else.

Unofficial: not made or endorsed by Anthropic or Flipper Devices. MIT license.
"""
import argparse
import asyncio
import atexit
import errno
import glob
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import venv
from datetime import datetime, timezone

try:
    import fcntl
    import select
    import termios
    import tty
except ImportError:  # Windows
    import msvcrt

    termios = None

VERSION = "1.2"
EVERY_S = 300  # between updates
RETRY_S = 60  # after Claude Code had a problem
POLL_S = 3  # between looks for an update request from the Flipper
FOLDER = "/ext/apps_data/claude_viewer"
LINUX = sys.platform.startswith("linux")
WINDOWS = sys.platform == "win32"
VENV = os.path.expanduser("~/.claude-viewer-helper")  # holds bleak, for Bluetooth
APP = "/ext/apps/Tools/claude_viewer.fap"
GUIDE = "github.com/tommfr38/claude-viewer/blob/main/GUIDE.md"
NEWEST = "github.com/tommfr38/claude-viewer/releases/latest"

BUSY = (
    "Another program is using the Flipper",
    "Close qFlipper, Flipper Lab in the browser, or a second helper",
)
SILENT = ("The Flipper does not answer", "Unplug it, plug it in again, and unlock it")
NO_CARD = (
    "The Flipper could not store the numbers",
    "Check that an SD card is in the Flipper",
)


class Problem(Exception):
    """What went wrong, and what the user can do about it."""

    def __init__(self, text, hint=""):
        super().__init__(text)
        self.text, self.hint = text, hint


# ---- Claude Code ----


def money(amount, currency):
    whole = currency in ("JPY", "KRW", "CLP", "VND")  # no cents
    return f"{amount if whole else amount / 100:.{0 if whole else 2}f} {currency}"


def parse_usage(output, plan):
    """Takes Claude Code's stream-json output.

    Returns [(name, percent, reset time or 0)] and the credits spent this month as
    (cents, currency), or None if credits are off or not reported.
    """
    limits, spent = [], None
    for line in output.splitlines():
        try:
            event = json.loads(line)
        except ValueError:
            continue
        report = event.get("usage_report") if isinstance(event, dict) else None
        rates = (report or {}).get("rate_limits") or {}
        extra = rates.get("extra_usage") or {}
        used = extra.get("used_credits")
        if used is not None and (extra.get("is_enabled") or used):
            spent = used, extra.get("currency") or "USD"
        for limit in rates.get("limits") or []:
            name = {"session": "5-hour", "weekly_all": "Week"}.get(limit["kind"])
            if (
                limit["kind"] == "weekly_scoped" and plan != "pro"
            ):  # a weekly limit for one model
                name = ((limit.get("scope") or {}).get("model") or {}).get(
                    "display_name"
                )
            if not name:
                continue
            resets = limit.get("resets_at")
            resets = int(datetime.fromisoformat(resets).timestamp()) if resets else 0
            limits.append(
                (name.split()[0][:7], min(int(limit["percent"]), 100), resets)
            )
    if not limits:
        raise Problem(
            "Claude Code reported no plan limits", "Update it with: claude update"
        )
    return limits[:3], spent  # three fit on the Flipper's screen


def claude(*args):
    names = [shutil.which("claude")]
    names += [os.path.expanduser(f"~/.local/bin/claude{end}") for end in ("", ".exe")]
    path = next((name for name in names if name and os.path.exists(name)), None)
    if not path:
        raise Problem(
            "Claude Code is not installed", "Get it at https://claude.com/claude-code"
        )
    try:
        return subprocess.run(
            [path, *args],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            stdin=subprocess.DEVNULL,
            encoding="utf-8",
            errors="replace",
            timeout=60,
        ).stdout
    except (OSError, subprocess.TimeoutExpired):
        raise Problem("Claude Code gave no answer", "Check your internet connection")


def settings_file():
    """Turns hooks off for these calls. A file, because Windows mangles quotes in arguments."""
    if not hasattr(settings_file, "path"):
        fd, settings_file.path = tempfile.mkstemp(
            suffix=".json", prefix="claude-viewer-"
        )
        with os.fdopen(fd, "w") as file:
            file.write('{"disableAllHooks": true}')
        atexit.register(os.remove, settings_file.path)
    return settings_file.path


def login():
    """Returns Claude Code's login status, or raises a Problem if it is not signed in."""
    try:
        status = json.loads(claude("auth", "status"))
    except ValueError:
        status = {}
    if not status.get("loggedIn"):
        raise Problem("Claude Code is not signed in", "Run: claude auth login")
    return status


def read_usage():
    """Returns the plan name, the limits and the credits spent."""
    plan = login().get("subscriptionType")
    if plan in (None, "", "free"):
        raise Problem(
            "This needs a paid Claude plan",
            "The free plan does not work. Sign in with Pro or higher: claude auth login",
        )
    output = claude(
        "-p", "/usage", "--output-format", "stream-json", "--verbose", "--strict-mcp-config",
        "--no-session-persistence", "--settings", settings_file(),
    )  # fmt: skip
    try:
        return (plan, *parse_usage(output, plan))
    except Problem:
        login()  # Claude Code only notices an expired login when it uses it, as it just did
        raise
    except (KeyError, TypeError, ValueError, AttributeError):
        raise Problem(
            "Claude Code's answer has changed", f"Get the newest helper: {NEWEST}"
        )


# ---- Flipper ----


class UnixPort:
    """macOS and Linux, without extra packages."""

    @staticmethod
    def find():
        mac, linux = "/dev/cu.usbmodemflip_*", "/dev/serial/by-id/*[Ff]lipper*"
        return (glob.glob(mac) + glob.glob(linux) + [None])[0]

    def __init__(self, name):
        try:
            self.fd = os.open(name, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        except OSError as error:
            if error.errno == errno.EACCES:
                raise Problem(
                    "No permission to use the USB port",
                    "Run: sudo usermod -aG dialout $USER  (on Arch: uucp), then log in again",
                )
            if error.errno == errno.EBUSY:
                raise Problem(*BUSY)
            raise Problem(
                f"USB error: {error.strerror}",
                "Unplug the Flipper and plug it in again",
            )
        try:
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
            tty.setraw(self.fd)
        except (OSError, termios.error):
            self.close()
            raise Problem(*SILENT)

    def read(self):
        """What has arrived, after waiting up to 0.2 s for something."""
        if not select.select([self.fd], [], [], 0.2)[0]:
            return b""
        try:
            return os.read(self.fd, 4096)
        except BlockingIOError:
            return b""

    def write(self, data):
        os.write(self.fd, data)

    def close(self):
        os.close(self.fd)


class SerialPort:
    """Windows, with the pyserial package."""

    @staticmethod
    def find():
        from serial.tools import list_ports

        for port in list_ports.comports():
            if "flip" in (port.serial_number or "").lower():
                return port.device
        return None

    def __init__(self, name):
        import serial

        try:
            self.port = serial.Serial(name, timeout=0.2, write_timeout=5)
        except serial.SerialException:
            raise Problem(*BUSY)

    def read(self):
        return self.port.read(self.port.in_waiting or 1)

    def write(self, data):
        self.port.write(data)

    def close(self):
        self.port.close()


Port = UnixPort if termios else SerialPort


class Flipper:
    """The Flipper's command line. The port is only open while an update is sent."""

    def __init__(self, name):
        self.port = Port(name)
        try:
            self.wait_for(">: ")
        except (Problem, OSError):
            self.port.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.port.close()

    def wait_for(self, end):
        data, limit = b"", time.time() + 5
        while not data.endswith(end.encode()):
            if time.time() > limit:
                raise Problem(*SILENT)
            data += self.port.read()
        return data.decode(errors="replace")

    def command(self, text):
        self.port.write(text.encode() + b"\r")
        return self.wait_for(">: ")

    def clock(self):
        m = re.search(r"\d{4}-\d\d-\d\d \d\d:\d\d:\d\d", self.command("date"))
        if not m:
            raise Problem(*SILENT)
        return datetime.strptime(m[0] + " +0000", "%Y-%m-%d %H:%M:%S %z").timestamp()

    def clock_offset(self):
        """The Flipper's clock has no time zone. Returns what to add to a Unix time.

        It only shows whole seconds, so this waits for the moment when the second changes.
        """
        first, limit = self.clock(), time.time() + 3
        while time.time() < limit:
            shown = self.clock()
            if shown != first:
                return round(shown - time.time())
        raise Problem(*SILENT)

    def write(self, name, data):
        """Writes next to the old file, then swaps, so the app never reads half a file."""
        self.command("storage mkdir /ext/apps_data")
        self.command(f"storage mkdir {FOLDER}")
        self.command(f"storage remove {FOLDER}/new")
        self.port.write(f"storage write_chunk {FOLDER}/new {len(data)}\r".encode())
        try:
            self.wait_for("Ready\r\n")
        except Problem:
            raise Problem(*NO_CARD)
        self.port.write(data)
        self.wait_for(">: ")
        self.command(f"storage remove {FOLDER}/{name}")
        self.command(f"storage rename {FOLDER}/new {FOLDER}/{name}")
        if f"Size: {len(data)}" not in self.command(f"storage read {FOLDER}/{name}"):
            raise Problem(*NO_CARD)

    def take_request(self):
        """Whether Up was held in the app. Removing the file also tells whether it was there."""
        return "error" not in self.command(f"storage remove {FOLDER}/refresh").lower()

    def has_app(self):
        return "size:" in self.command(f"storage stat {APP}").lower()


# ---- Flipper over Bluetooth ----

# The Flipper's own serial service, which its phone app also uses. It carries protobuf messages:
# https://github.com/flipperdevices/flipperzero-protobuf
BLE_ADVERTISED = re.compile("0000308[0-9a-f]-0000-1000-8000-00805f9b34fb")
BLE_SEND = "19ed82ae-ed21-4c9d-4145-228e62fe0000"
BLE_RECEIVE = "19ed82ae-ed21-4c9d-4145-228e61fe0000"
LINUX_PAIR = 'To retry pairing, press "p"'  # in the live view, see Worker.can_pair
WINDOWS_PAIR = "press q, then: py helper.py --pair"
NOT_EXIST, EXIST = 7, 6  # the protocol's error numbers


def varint(number):
    out = b""
    while number > 127:
        out += bytes([number & 127 | 128])
        number >>= 7
    return out + bytes([number])


def field(number, value):
    """One protobuf field: a number, text or bytes."""
    if isinstance(value, int):
        return varint(number << 3) + varint(value)
    value = value.encode() if isinstance(value, str) else value
    return varint(number << 3 | 2) + varint(len(value)) + value


def read_varint(data, at):
    number = shift = 0
    while True:
        byte = data[at]
        at += 1
        number |= (byte & 127) << shift
        shift += 7
        if byte < 128:
            return number, at


def read_fields(data):
    """Returns {field number: value}, which is enough for the messages used here."""
    at, out = 0, {}
    while at < len(data):
        key, at = read_varint(data, at)
        value, at = read_varint(data, at)
        if key & 7 == 2:
            value, at = data[at : at + value], at + value
        elif key & 7:
            raise ValueError("unexpected protobuf field")
        out[key >> 3] = value
    return out


class Wireless(Flipper):
    """The same as Flipper, over Bluetooth. The connection stays open, because it is slow to make."""

    def __init__(self):
        self.loop = asyncio.new_event_loop()
        threading.Thread(target=self.loop.run_forever, daemon=True).start()
        self.client = None
        self.not_paired = None  # on Linux, the Problem to show after pairing has failed
        self.running = None  # the Bluetooth work that wait() waits for
        self.received = b""
        self.answers = None
        self.last_id = 0
        atexit.register(self.close)

    def __enter__(self):
        if not (self.client and self.client.is_connected):
            self.wait(self.connect(), 90)  # long enough to type the pairing code
        return self

    def __exit__(self, *_):
        pass

    def wait(self, work, seconds):
        """Runs Bluetooth work in its own thread and turns every failure into a Problem."""
        future = asyncio.run_coroutine_threadsafe(
            asyncio.wait_for(work, seconds), self.loop
        )
        self.running = future
        try:
            return future.result(seconds + 5)
        except Problem:
            raise
        except Exception:  # each system's Bluetooth fails in its own way
            self.close()
            raise Problem(
                "The Bluetooth connection failed",
                (
                    LINUX_PAIR
                    if LINUX
                    else (
                        f"Come closer. To pair again, {WINDOWS_PAIR}"
                        if WINDOWS
                        else "Come closer. If it stays: forget the Flipper in the Bluetooth settings, pair again"
                    )
                ),
            )

    async def connect(self):
        from bleak import BleakClient, BleakScanner
        from bleak.exc import BleakError

        if WINDOWS:
            return await self.connect_windows()
        # Without a pairing, connecting makes Linux pair, and the desktop asks for the code. Only
        # once: the question would come back again and again.
        paired = not LINUX or await is_paired()
        if not paired and self.not_paired:
            raise self.not_paired
        try:
            found = await BleakScanner.discover(5, return_adv=True)
        except (BleakError, OSError):
            raise Problem(
                "Bluetooth is not available",
                "Turn it on, and allow it for your terminal app",
            )
        flippers = [
            (seen.rssi, device)
            for device, seen in found.values()
            if any(BLE_ADVERTISED.fullmatch(uuid) for uuid in seen.service_uuids)
        ]
        if not flippers:
            raise Problem(
                "No Flipper found over Bluetooth",
                (
                    f"Turn on its Bluetooth. {LINUX_PAIR}"
                    if LINUX
                    else "On the Flipper: Settings > Bluetooth > ON. Disconnect it from other devices"
                ),
            )
        nearest = max(flippers, key=lambda flipper: flipper[0])[1]
        self.received, self.answers = b"", asyncio.Queue()
        self.client = BleakClient(nearest)
        if not paired:
            self.not_paired = Problem("The Flipper is not paired", LINUX_PAIR)
        await self.client.connect()
        await self.client.start_notify(BLE_RECEIVE, self.on_data)
        self.not_paired = None

    async def connect_windows(self):
        """Uses the paired Flipper without looking for it: Windows connects to it by itself, and
        a connected Flipper cannot be found."""
        from bleak import BleakClient
        from bleak.backends.device import BLEDevice
        from bleak.exc import BleakCharacteristicNotFoundError
        from winrt.windows.devices.bluetooth import (
            BluetoothConnectionStatus,
            BluetoothLEDevice,
        )

        # Windows keeps a dropped connection reserved for its old client, so that has to go first.
        await self.release()
        flippers = []
        for paired in await windows_paired():
            device = await BluetoothLEDevice.from_id_async(paired.id)
            if device:
                address = ":".join(
                    f"{byte:02X}"
                    for byte in device.bluetooth_address.to_bytes(6, "big")
                )
                connected = (
                    device.connection_status == BluetoothConnectionStatus.CONNECTED
                )
                flippers.append((not connected, address, paired.name))
                device.close()
        if not flippers:
            # Connecting anyway would make Windows ask to set up the Flipper, again and again.
            raise Problem("The Flipper is not paired", f"To pair it, {WINDOWS_PAIR}")
        for _, address, name in sorted(flippers):  # the connected one first
            self.received, self.answers = b"", asyncio.Queue()
            self.client = BleakClient(BLEDevice(address, name, None), timeout=15)
            try:
                await self.client.connect()
            except Exception:  # not in reach, or its Bluetooth is off
                await self.release()
                continue
            try:
                return await self.client.start_notify(BLE_RECEIVE, self.on_data)
            except (
                BleakCharacteristicNotFoundError
            ):  # Windows hides it while it is in use
                await self.release()
                raise Problem(
                    "Another program is using the Flipper", "Close a second helper"
                )
        raise Problem(
            "The Flipper does not answer over Bluetooth",
            "On the Flipper: Settings > Bluetooth > ON, then leave the menu",
        )

    async def release(self):
        client, self.client = self.client, None
        if client:
            try:
                await asyncio.wait_for(client.disconnect(), 5)
            except Exception:
                pass

    def on_data(self, _, data):
        """Collects pieces until a whole message is there: its length, then the message."""
        self.received += bytes(data)
        while self.received:
            try:
                size, start = read_varint(self.received, 0)
            except IndexError:
                return
            if len(self.received) < start + size:
                return
            self.answers.put_nowait(read_fields(self.received[start : start + size]))
            self.received = self.received[start + size :]

    async def request(self, kind, body):
        self.last_id += 1
        message = field(1, self.last_id) + field(kind, body)
        message = varint(len(message)) + message
        piece = max(20, min(self.client.mtu_size - 3, 240))
        for at in range(0, len(message), piece):
            await self.client.write_gatt_char(
                BLE_SEND, message[at : at + piece], response=True
            )
        while True:
            answer = await self.answers.get()
            if answer.get(1) == self.last_id:
                return answer

    def call(self, kind, body=b"", allow=()):
        """Sends a request. Returns the answer, or None for an error number in allow."""
        answer = self.wait(self.request(kind, body), 60)
        error = answer.get(2, 0)
        if error and error not in allow:
            raise Problem(*NO_CARD)
        return None if error else answer

    def clock(self):
        now = read_fields(read_fields(self.call(35)[36])[1])
        parts = [now.get(part, 0) for part in (6, 5, 4, 1, 2, 3)]  # year to second
        return datetime(*parts, tzinfo=timezone.utc).timestamp()

    def size(self, path):
        answer = self.call(24, field(1, path), allow=[NOT_EXIST])
        return read_fields(read_fields(answer[25])[1]).get(3, 0) if answer else None

    def write(self, name, data):
        self.call(13, field(1, "/ext/apps_data"), allow=[EXIST])
        self.call(13, field(1, FOLDER), allow=[EXIST])
        self.call(11, field(1, f"{FOLDER}/new") + field(2, field(4, data)))
        self.call(12, field(1, f"{FOLDER}/{name}"), allow=[NOT_EXIST])
        self.call(30, field(1, f"{FOLDER}/new") + field(2, f"{FOLDER}/{name}"))
        if self.size(f"{FOLDER}/{name}") != len(data):
            raise Problem(*NO_CARD)

    def take_request(self):
        if self.size(f"{FOLDER}/refresh") is None:
            return False
        self.call(12, field(1, f"{FOLDER}/refresh"), allow=[NOT_EXIST])
        return True

    def has_app(self):
        return self.size(APP) is not None

    def cancel(self):
        """Stops the work that is going on, so that pairing does not have to wait for it."""
        if self.running:
            self.running.cancel()

    def close(self):
        """Linux would keep the connection after the helper ends, and the Flipper stays busy."""
        client, self.client = self.client, None
        if client:
            work = asyncio.wait_for(client.disconnect(), 3)
            try:
                asyncio.run_coroutine_threadsafe(work, self.loop).result(4)
            except Exception:
                pass


# ---- Pairing on Windows ----

# If a program connects to a Flipper that is not paired, Windows shows a message to set it up. That
# pairing fails as soon as the program disconnects. So the helper pairs first, and asks for the code.


async def windows_paired():
    """The Flippers that are paired with this computer."""
    from winrt.windows.devices.bluetooth import BluetoothLEDevice
    from winrt.windows.devices.enumeration import DeviceInformation

    paired = BluetoothLEDevice.get_device_selector_from_pairing_state(True)
    found = await DeviceInformation.find_all_async_aqs_filter(paired)
    return [device for device in found if device.name.lower().startswith("flipper")]


async def windows_pair(again):
    from bleak import BleakScanner
    from winrt.windows.devices.bluetooth import BluetoothLEDevice
    from winrt.windows.devices.enumeration import (
        DeviceInformation,
        DevicePairingKinds,
        DevicePairingResultStatus,
    )

    print("\nOn the Flipper, open Settings > Bluetooth, and turn it ON.")
    if again:
        print(
            "Also forget all paired devices there. Your other devices then have to pair again too."
        )
    print("Then leave the menu, because the setting only takes effect after that.")
    print("If Windows shows a message to set up the Flipper, do not click it.")
    await ask_code("Press Enter when that is done: ")
    for old in await windows_paired():
        await old.pairing.unpair_async()
    print("Looking for the Flipper...")
    found = await BleakScanner.discover(8, return_adv=True)
    flippers = [
        (seen.rssi, device)
        for device, seen in found.values()
        if any(BLE_ADVERTISED.fullmatch(uuid) for uuid in seen.service_uuids)
    ]
    if not flippers:
        raise Problem(
            "No Flipper found over Bluetooth",
            "Disconnect it from other devices, and come closer",
        )
    nearest = max(flippers, key=lambda flipper: flipper[0])[1]
    address = int(nearest.address.replace(":", ""), 16)
    device = await BluetoothLEDevice.from_bluetooth_address_async(address)
    if not device:
        raise Problem("Windows lost the Flipper", "Try again")
    loop, kinds = asyncio.get_running_loop(), DevicePairingKinds

    async def answer(args, deferral):
        try:
            if args.pairing_kind == kinds.PROVIDE_PIN:
                args.accept(await ask_code("\nType the code that the Flipper shows: "))
            elif args.pairing_kind == kinds.CONFIRM_PIN_MATCH:
                await ask_code(
                    f"\nDoes the Flipper show {args.pin}? Confirm it there, then press Enter here."
                    " If it shows something else, press Ctrl+C: "
                )
                args.accept()
            else:
                if args.pairing_kind == kinds.DISPLAY_PIN:
                    print(f"\nThe code is {args.pin}")
                args.accept()
        finally:
            deferral.complete()

    def on_request(_, args):  # Windows calls this in a thread of its own
        asyncio.run_coroutine_threadsafe(answer(args, args.get_deferral()), loop)

    try:
        information = await DeviceInformation.create_from_id_async(
            device.device_information.id
        )
        custom = information.pairing.custom
        token = custom.add_pairing_requested(on_request)
        print(f"Found {nearest.name or 'it'}. Pairing, look at the Flipper...")
        try:
            result = await asyncio.wait_for(
                custom.pair_async(
                    kinds.PROVIDE_PIN
                    | kinds.CONFIRM_PIN_MATCH
                    | kinds.DISPLAY_PIN
                    | kinds.CONFIRM_ONLY
                ),
                90,
            )
        except asyncio.TimeoutError:
            raise Problem(
                "The pairing took too long", "Start again with: py helper.py --pair"
            )
        finally:
            custom.remove_pairing_requested(token)
    finally:
        device.close()
    if result.status not in (
        DevicePairingResultStatus.PAIRED,
        DevicePairingResultStatus.ALREADY_PAIRED,
    ):
        reason = DevicePairingResultStatus(result.status).name.lower().replace("_", " ")
        raise Problem(
            f"The pairing failed: {reason}", "Start again with: py helper.py --pair"
        )
    print("\nDone! From now on, do not forget the pairing on either side.")


def prepare_windows(again):
    """Pairs the Flipper if it is not paired yet, or again with --pair."""
    try:
        if again or not asyncio.run(windows_paired()):
            asyncio.run(windows_pair(again))
    except Problem as problem:
        sys.exit(f"\n{problem.text}\n{problem.hint}".rstrip())


# ---- Pairing on Linux ----

# Some Linux desktops fail to pair the Flipper, so the helper can do it as a backup. It talks to
# BlueZ, the Bluetooth service of Linux, with dbus-fast, which bleak brings along there.
BLUEZ_ADAPTER, BLUEZ_DEVICE = "org.bluez.Adapter1", "org.bluez.Device1"
BLUEZ_AGENT = "/claude_viewer/agent"
TURN_ON = ["sudo", "systemctl", "enable", "--now", "bluetooth"]


async def ask_code(text):
    """Like input(), but Bluetooth goes on meanwhile, and nothing keeps reading after a failure."""
    loop, answer = asyncio.get_running_loop(), asyncio.Queue()
    if not termios:  # Windows cannot wait for the keyboard this way

        def read():
            try:
                line = input(text)
            except EOFError:
                line = ""
            try:
                loop.call_soon_threadsafe(answer.put_nowait, line)
            except RuntimeError:  # stopped in the meantime
                pass

        threading.Thread(target=read, daemon=True).start()
        return (await answer.get()).strip()
    keyboard = sys.stdin.fileno()
    print(text, end="", flush=True)
    loop.add_reader(keyboard, lambda: answer.put_nowait(os.read(keyboard, 1024)))
    try:
        return (await answer.get()).decode(errors="replace").strip()
    finally:
        loop.remove_reader(keyboard)


def pairing_agent():
    """Answers the questions BlueZ asks while it pairs."""
    from dbus_fast.service import ServiceInterface, dbus_method

    class Agent(ServiceInterface):
        @dbus_method()
        async def RequestPasskey(self, device: "o") -> "u":
            while True:
                code = (
                    await ask_code("\nType the code that the Flipper shows: ")
                ).replace(" ", "")
                if code.isdecimal() and len(code) <= 6:
                    return int(code)
                print("The code has 6 digits.")

        @dbus_method()
        async def RequestPinCode(self, device: "o") -> "s":
            return await ask_code("\nType the code that the Flipper shows: ")

        @dbus_method()
        async def RequestConfirmation(self, device: "o", passkey: "u"):
            await ask_code(
                f"\nDoes the Flipper show {passkey:06d}? Confirm it there, then press Enter here."
                " If it shows something else, press Ctrl+C: "
            )

        @dbus_method()
        def DisplayPasskey(self, device: "o", passkey: "u", entered: "q"):
            print(f"\nThe code is {passkey:06d}")

        @dbus_method()
        def DisplayPinCode(self, device: "o", pincode: "s"):
            print(f"\nThe code is {pincode}")

        @dbus_method()
        def RequestAuthorization(self, device: "o"):
            pass

        @dbus_method()
        def AuthorizeService(self, device: "o", uuid: "s"):
            pass

        @dbus_method()
        def Cancel(self):
            print("\nThe pairing was cancelled.")

        @dbus_method()
        def Release(self):
            pass

    return Agent("org.bluez.Agent1")


class BlueZ:
    """The few calls to BlueZ that pairing needs. Use with: async with BlueZ() as bluez"""

    async def __aenter__(self):
        from dbus_fast import BusType
        from dbus_fast.aio import MessageBus

        try:
            self.bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
        except Exception:
            raise Problem(
                "Bluetooth is not available", "This Linux has no D-Bus system bus"
            )
        return self

    async def __aexit__(self, *_):
        self.bus.disconnect()

    async def call(self, path, interface, member, signature="", *body, seconds=20):
        from dbus_fast import Message, MessageType

        message = Message(
            destination="org.bluez", path=path, interface=interface, member=member,
            signature=signature, body=list(body),
        )  # fmt: skip
        try:
            reply = await asyncio.wait_for(self.bus.call(message), seconds)
        except asyncio.TimeoutError:
            raise Problem(f"Bluetooth gave no answer ({member})", "Try again")
        if reply.message_type == MessageType.ERROR:
            raise Problem(
                f"{member}: {reply.body[0] if reply.body else reply.error_name}"
            )
        return reply.body

    async def objects(self, interface):
        """Returns {path: properties} of all adapters or devices."""
        manager = "org.freedesktop.DBus.ObjectManager"
        found = (await self.call("/", manager, "GetManagedObjects"))[0]
        return {
            path: {name: value.value for name, value in parts[interface].items()}
            for path, parts in found.items()
            if interface in parts
        }

    async def adapter(self):
        try:
            adapters = await self.objects(BLUEZ_ADAPTER)
        except Problem:
            adapters = {}
        for path, state in adapters.items():
            if state.get("Powered"):
                return path
        raise Problem("Bluetooth is off on this computer", 'To turn it on, press "p"')

    async def power_on(self):
        """Turns the adapter on, like the switch in the settings."""
        from dbus_fast import Variant

        on = BLUEZ_ADAPTER, "Powered", Variant("b", True)
        for path in await self.objects(BLUEZ_ADAPTER):
            await self.call(path, "org.freedesktop.DBus.Properties", "Set", "ssv", *on)

    async def flippers(self):
        return {
            path: device
            for path, device in (await self.objects(BLUEZ_DEVICE)).items()
            if any(BLE_ADVERTISED.fullmatch(uuid) for uuid in device.get("UUIDs", []))
        }

    async def find(self, adapter, seconds=20):
        """Returns the path and properties of the nearest Flipper that is sending right now."""
        from dbus_fast import Variant

        only_le = {"Transport": Variant("s", "le")}
        await self.call(adapter, BLUEZ_ADAPTER, "SetDiscoveryFilter", "a{sv}", only_le)
        await self.call(adapter, BLUEZ_ADAPTER, "StartDiscovery")
        try:
            for _ in range(seconds):
                await asyncio.sleep(1)
                near = [
                    (device["RSSI"], path, device)
                    for path, device in (await self.flippers()).items()
                    if "RSSI" in device and path.startswith(adapter + "/")
                ]
                if near:
                    return max(near, key=lambda flipper: flipper[0])[1:]
        finally:
            await self.call(adapter, BLUEZ_ADAPTER, "StopDiscovery")
        raise Problem(
            "No Flipper found over Bluetooth", f"Turn on its Bluetooth. {LINUX_PAIR}"
        )

    async def disconnect(self, path):
        try:
            await self.call(path, BLUEZ_DEVICE, "Disconnect")
        except Problem:  # it was not connected
            pass


async def is_paired():
    """Whether this computer has a paired Flipper. Also ends open connections to it, such as the
    one that stays after pairing in the settings, because a connected Flipper cannot be found.
    """
    async with BlueZ() as bluez:
        await bluez.adapter()
        paired = {p: d for p, d in (await bluez.flippers()).items() if d.get("Paired")}
        for path, device in paired.items():
            if device.get("Connected"):
                await bluez.disconnect(path)
        return bool(paired)


async def pair():
    """Removes the old pairing on this computer, pairs again, and tests the connection."""
    from dbus_fast import Variant

    async with BlueZ() as bluez:
        adapter = await bluez.adapter()
        bluez.bus.export(BLUEZ_AGENT, pairing_agent())
        manager = "org.bluez.AgentManager1"
        await bluez.call(
            "/org/bluez", manager, "RegisterAgent", "os", BLUEZ_AGENT, "KeyboardDisplay"
        )
        for path, device in (await bluez.flippers()).items():
            if device.get("Connected"):
                await bluez.disconnect(path)
        print("Looking for the Flipper...")
        path, device = await bluez.find(adapter)
        if device.get("Paired"):
            await bluez.call(adapter, BLUEZ_ADAPTER, "RemoveDevice", "o", path)
            path, device = await bluez.find(adapter)
        print(f"Found {device.get('Alias', 'it')}. Pairing, look at the Flipper...")
        await bluez.call(path, BLUEZ_DEVICE, "Pair", seconds=90)
        properties = "org.freedesktop.DBus.Properties"
        trusted = BLUEZ_DEVICE, "Trusted", Variant("b", True)
        await bluez.call(path, properties, "Set", "ssv", *trusted)
        print("Paired. Testing the connection...")
        await bluez.disconnect(path)
        await asyncio.sleep(3)
        try:
            await bluez.call(path, BLUEZ_DEVICE, "Connect", seconds=30)
            await asyncio.sleep(4)
            if not (await bluez.flippers()).get(path, {}).get("Connected"):
                raise Problem("The Flipper drops the connection")
        finally:
            await bluez.disconnect(path)
        print("\nDone! From now on, do not forget the pairing on either side.")


def need_service():
    """Offers to start the Bluetooth service, which is off by default on Arch, for example. Returns
    whether it was off."""
    try:
        if subprocess.call(["systemctl", "is-active", "--quiet", "bluetooth"]) == 0:
            return False
    except OSError:  # a Linux without systemd
        return False
    print("The Bluetooth service of this computer is off.")
    question = (
        "Turn it on, now and after every restart? This asks for your password. [Y/n] "
    )
    if input(question).strip().lower() in ("", "y", "yes"):
        subprocess.call(TURN_ON)
        time.sleep(1)  # until the adapter is there
    return True


async def is_off():
    """Turns Bluetooth on if it is off. Returns whether it was off."""
    async with BlueZ() as bluez:
        try:
            await bluez.adapter()
            return False
        except Problem:
            await bluez.power_on()
            await asyncio.sleep(1)
            await bluez.adapter()
            return True


def pair_from_view(wireless):
    """The pairing screen, after "p" in the live view, which comes back afterwards."""
    sys.stdout.write("\x1b[?1049h\x1b[H\x1b[J")  # own screen
    print(f"\n  {paint('Claude Viewer', 'orange')}{paint('  pairing', 'dim')}\n")
    print("Leave Bluetooth ON on the Flipper. It shows a code in a moment.")
    try:
        was_off = need_service()
        was_off = asyncio.run(is_off()) or was_off
        if was_off and asyncio.run(is_paired()):
            return  # Bluetooth was the only problem
        asyncio.run(pair())
        wireless.not_paired = None
    except Problem as problem:
        if "Bluetooth" in problem.text:  # it is off, here or on the Flipper
            wireless.not_paired = problem
        else:
            wireless.not_paired = Problem(
                f"Pairing failed: {problem.text}",
                'On the Flipper, forget all paired devices. Then press "p"',
            )
    finally:
        sys.stdout.write("\x1b[?1049l")
        sys.stdout.flush()


def connection(port):
    return port if isinstance(port, Wireless) else Flipper(port)


def make_file(plan, limits, spent, updated, offset):
    lines = [f"plan {plan}", f"updated {updated + offset}"]
    # The app has room for 15 characters of credits and refuses the whole file if there are more.
    lines += [f"spent {money(*spent)}"] if spent and len(money(*spent)) <= 15 else []
    lines += [
        f"limit {name} {pct} {at + offset if at else 0}" for name, pct, at in limits
    ]
    return ("\n".join(lines) + "\nend\n").encode()


def send(port, usage, fetched):
    """Returns whether the app is installed on the Flipper."""
    plan, limits, spent = usage
    try:
        with connection(port) as flipper:
            data = make_file(plan, limits, spent, int(fetched), flipper.clock_offset())
            flipper.write("usage.txt", data)
            return flipper.has_app()
    except OSError:
        raise Problem("The USB connection was lost", "Plug the Flipper in again")


def requested(port):
    """Whether the user asked for an update on the Flipper, or None if it could not be reached."""
    try:
        with connection(port) as flipper:
            return flipper.take_request()
    except (Problem, OSError):  # busy or just unplugged: the next look may work
        return None


# ---- Work in the background ----


class Worker(threading.Thread):
    """Fetches the numbers, and sends them whenever they are new or a Flipper is plugged in."""

    def __init__(self, wireless=None):
        super().__init__(daemon=True)
        self.wireless = wireless
        self.wake = threading.Event()
        self.stopping = False
        self.sending = False
        # What the screen shows.
        self.usage = None
        self.fetched = 0
        self.fetching = False
        self.next_fetch = 0
        self.next_poll = 0
        self.claude_problem = None
        self.port = None
        self.sent = 0
        self.has_app = True
        self.flipper_problem = None

    def can_pair(self):
        """Whether "p" pairs the Flipper. Only on Linux, and only if Bluetooth fails, or while it
        waits for the first pairing: not every desktop asks for the code."""
        if not LINUX or not isinstance(self.port, Wireless) or self.sent:
            return False
        return bool(self.flipper_problem or self.port.not_paired)

    def refresh(self):
        self.next_fetch = 0
        self.wake.set()

    def fetch(self):
        self.fetching = True
        try:
            self.usage = read_usage()
            self.fetched = time.time()
            self.claude_problem = None
            self.sent = 0
        except Problem as problem:
            self.claude_problem = problem
        self.next_fetch = time.time() + (RETRY_S if self.claude_problem else EVERY_S)
        self.fetching = False

    def step(self):
        port = self.wireless or Port.find()
        if port != self.port:
            self.port, self.sent, self.flipper_problem = port, 0, None
        if port and self.sent and time.time() >= self.next_poll:
            asked = requested(port)
            if asked:
                self.next_fetch = 0
            elif (
                asked is None and self.wireless
            ):  # out of range: send again, or show why not
                self.sent = 0
            self.next_poll = time.time() + POLL_S
        # Without a Flipper, one look at Claude Code is enough.
        if time.time() >= self.next_fetch and (port or not self.usage):
            self.fetch()
        if port and self.usage and not self.sent and not self.stopping:
            self.sending = True
            try:
                self.has_app = send(port, self.usage, self.fetched)
                self.sent, self.flipper_problem = time.time(), None
            except Problem as problem:
                self.flipper_problem = problem
            self.sending = False

    def run(self):
        while not self.stopping:
            self.step()
            self.wake.wait(5 if self.flipper_problem else 1)
            self.wake.clear()


# ---- Screen ----

COLORS = {
    "bold": 1,
    "dim": 2,
    "red": 31,
    "green": 32,
    "yellow": 33,
    "orange": "38;5;208",
}


def paint(text, color):
    return f"\x1b[{COLORS[color]}m{text}\x1b[0m"


def clip(line, width):
    """Cuts a painted line to the width of the window."""
    out = ""
    for part in re.split(r"(\x1b\[[0-9;]*m)", line):
        if part.startswith("\x1b"):
            out += part
        else:
            out += part[:width]
            width -= len(part[:width])
    return out


def duration(seconds):
    minutes = int(seconds) // 60
    days, hours = minutes // 1440, minutes // 60 % 24
    if days:
        return f"{days}d {hours}h"
    return f"{hours}h {minutes % 60}m" if hours else f"{minutes}m" if minutes else "<1m"


def limit_line(name, percent, resets, now, width):
    if resets and now >= resets:
        percent = 0
    size = max(min(width - 48, 30), 8)
    full = min((percent * size + 99) // 100, size)
    color = "red" if percent >= 95 else "yellow" if percent >= 80 else "green"
    bar = paint("█" * full, color) + paint("░" * (size - full), "dim")
    when = "not started"
    if resets:
        clock = time.strftime(
            "%H:%M" if resets - now < 86400 else "%a %H:%M", time.localtime(resets)
        )
        when = (
            f"resets in {duration(resets - now + 59)} ({clock})"
            if resets > now
            else "reset"
        )
    return f"  {name:<8} {bar} {percent:>3}%  {paint(when, 'dim')}"


def screen(work, now, width):
    """All lines of the live view."""
    good, bad, wait = paint("✓", "green"), paint("✗", "red"), paint("…", "yellow")
    lines = [
        "",
        "  " + paint("Claude Viewer", "orange") + paint(f"  helper {VERSION}", "dim"),
        "",
    ]

    def status(mark, name, text, hint=""):
        lines.append(f"  {mark} {name:<12} {text}")
        if hint:
            lines.append(f"    {paint('→ ' + hint, 'yellow')}")

    if work.claude_problem:
        status(bad, "Claude Code", work.claude_problem.text, work.claude_problem.hint)
    elif work.usage:
        status(good, "Claude Code", f"{work.usage[0].capitalize()} plan")
    else:
        status(wait, "Claude Code", "reading your limits")

    by_air = isinstance(work.port, Wireless)
    if not work.port:
        status(
            wait,
            "Flipper",
            "not connected",
            "Plug it in with a USB data cable, or restart and choose Bluetooth",
        )
    elif work.flipper_problem:
        status(bad, "Flipper", work.flipper_problem.text, work.flipper_problem.hint)
    elif work.sent and not work.has_app:
        status(good, "Flipper", "connected", f"Install the app: {GUIDE}")
    elif work.sent:
        status(good, "Flipper", "up to date" + (" over Bluetooth" if by_air else ""))
    elif by_air and work.sending:
        hint = 'No question for the code? Press "p"' if work.can_pair() else ""
        status(
            wait,
            "Flipper",
            "connecting. Type the code it shows, if you are asked",
            hint,
        )
    else:
        status(wait, "Flipper", "connected" if not work.usage else "sending")

    if work.usage:
        _, limits, spent = work.usage
        lines += [""] + [limit_line(*limit, now, width) for limit in limits]
        if spent:
            lines += ["", f"  {'Credits':<8} {money(*spent)} spent this month"]

    lines.append("")
    if work.fetching:
        lines.append(paint("  Updating…", "dim"))
    elif work.port or work.claude_problem:
        left = max(int(work.next_fetch - now), 0)
        lines.append(paint(f"  Next update in {left // 60}:{left % 60:02}", "dim"))
    elif work.usage:
        lines.append(
            paint(
                f"  Read at {time.strftime('%H:%M', time.localtime(work.fetched))}",
                "dim",
            )
        )
    pair_key = f"{paint('p', 'bold')} pair   " if work.can_pair() else ""
    lines.append(
        f"  {paint('r', 'bold')} update now   {pair_key}{paint('q', 'bold')} quit"
    )
    return [clip(line, width) for line in lines]


def key(wait):
    """The key pressed within this time, or an empty string."""
    if termios:
        if select.select([sys.stdin], [], [], wait)[0]:
            return (
                os.read(sys.stdin.fileno(), 1).decode(errors="replace").lower() or "q"
            )
        return ""
    end = time.time() + wait
    while time.time() < end:
        if msvcrt.kbhit():
            return msvcrt.getwch().lower()
        time.sleep(0.05)
    return ""


def live(wireless):
    """Shows the live view until the user quits. Returns whether to pair the Flipper again."""
    pair_again = False
    work = Worker(wireless)
    work.start()
    old = None
    if termios:
        old = termios.tcgetattr(sys.stdin)
        tty.setcbreak(sys.stdin)
    else:
        os.system("")  # makes older Windows consoles understand colors
    sys.stdout.write("\x1b[?1049h\x1b[?25l")  # own screen, no cursor
    try:
        while work.is_alive():
            size = shutil.get_terminal_size()
            lines = screen(work, time.time(), size.columns)[: size.lines]
            sys.stdout.write("\x1b[H" + "\x1b[K\n".join(lines) + "\x1b[J")
            sys.stdout.flush()
            pressed = key(0.25)
            if pressed in ("q", "\x03"):
                break
            if pressed == "p" and work.can_pair():
                pair_again = True
                break
            if pressed in ("r", "\r", "\n") and not work.fetching:
                work.refresh()
    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write("\x1b[?25h\x1b[?1049l")
        sys.stdout.flush()
        if old:
            termios.tcsetattr(sys.stdin, termios.TCSADRAIN, old)
        work.stopping = True
        if pair_again:
            wireless.cancel()
            work.wake.set()  # it may be waiting for the next try
            work.join(10)
            wireless.close()
        elif work.sending:
            work.join(10)  # let the Flipper finish its file
    return pair_again


def plain(once, wireless):
    """One line per update, for logs and scripts."""
    while True:
        problem = None
        try:
            usage = read_usage()
            port = wireless or Port.find()
            if not port:
                raise Problem("No Flipper on USB", "Plug it in with a USB data cable")
            send(port, usage, time.time())
            parts = [f"{name} {percent}%" for name, percent, _ in usage[1]]
            parts += [f"spent {money(*usage[2])}"] if usage[2] else []
            text = "Sent: " + ", ".join(parts)
        except Problem as error:
            problem = error
            hint = error.hint.replace(
                LINUX_PAIR, "To pair, run: python3 helper.py --pair"
            )  # no keys here
            text = error.text + (f". {hint}" if hint else "")
        print(time.strftime("%H:%M"), text, flush=True)
        if once:
            return 1 if problem else 0
        end = time.time() + (RETRY_S if problem else EVERY_S)
        while time.time() < end:
            time.sleep(POLL_S)
            port = wireless or Port.find()
            if port and requested(port):
                break


def need_pyserial(ask):
    """Windows has no simple way to talk to USB serial ports, so it needs one package."""
    try:
        import serial  # noqa: F401

        return
    except ImportError:
        pass
    print(
        "This helper needs the free package pyserial to talk to the Flipper on Windows."
    )
    if ask and input("Install it now? [Y/n] ").strip().lower() in ("", "y", "yes"):
        if subprocess.call([sys.executable, "-m", "pip", "install", "pyserial"]) == 0:
            return
    # Not "py": it may start a different Python than the one running this script.
    python = (
        f'& "{sys.executable}"' if " " in sys.executable else sys.executable
    )  # PowerShell
    sys.exit(f"Install it yourself with: {python} -m pip install pyserial")


def choose_wireless():
    """Asks how to connect. Returns whether the answer is Bluetooth."""
    print("How do you want to connect the Flipper?\n  1  USB cable\n  2  Bluetooth")
    while True:
        answer = input("Type 1 or 2 (Enter = USB): ").strip().lower()
        if answer in ("", "1", "usb"):
            return False
        if answer in ("2", "ble", "bluetooth"):
            return True


def need_bleak(ask):
    """Bluetooth needs one package. It goes into its own folder, because many systems do not let
    pip change their Python. The helper then restarts with the Python in that folder."""
    try:
        import bleak  # noqa: F401

        return
    except ImportError:
        pass
    python = os.path.join(
        VENV, *(["bin", "python"] if termios else ["Scripts", "python.exe"])
    )
    if os.path.realpath(sys.prefix) == os.path.realpath(VENV):
        sys.exit(f"The Bluetooth package does not work. Delete {VENV} and try again.")
    check = [python, "-c", "import bleak"]
    if not os.path.exists(python) or subprocess.call(check, stderr=subprocess.DEVNULL):
        print("Bluetooth needs the free package bleak.")
        print(f"It goes into its own folder: {VENV}")
        if not ask or input("Install it now? [Y/n] ").strip().lower() not in (
            "",
            "y",
            "yes",
        ):
            sys.exit("Not installed. The helper still works over USB.")
        try:
            venv.create(VENV, with_pip=True, system_site_packages=True)
        except (OSError, subprocess.CalledProcessError):
            sys.exit(
                "That did not work. On Debian and Ubuntu, first: sudo apt install python3-venv"
            )
        if subprocess.call([python, "-m", "pip", "install", "bleak"]):
            sys.exit("That did not work. Check your internet connection and try again.")
    options = [option for option in sys.argv[1:] if option != "--wireless"]
    try:
        code = subprocess.call(
            [python, os.path.abspath(__file__), "--wireless", *options]
        )
    except KeyboardInterrupt:
        sys.exit()
    if sys.platform == "darwin" and code == -signal.SIGABRT:
        # macOS kills programs whose terminal app never declared that it uses Bluetooth.
        sys.stdout.write(
            "\x1b[?25h\x1b[?1049l"
        )  # the killed helper could not restore the screen
        subprocess.call(["stty", "sane"], stderr=subprocess.DEVNULL)
        sys.exit(
            "macOS probably blocked Bluetooth for this terminal app. Use the Terminal app of macOS."
        )
    sys.exit(code)


def main():
    parser = argparse.ArgumentParser(
        description="Sends your Claude plan limits to the Claude Viewer app on a Flipper Zero."
    )
    parser.add_argument(
        "--once", action="store_true", help="send one update, then stop"
    )
    parser.add_argument(
        "--plain", action="store_true", help="simple text output, for logs"
    )
    parser.add_argument(
        "--wireless", action="store_true", help="use Bluetooth, without asking"
    )
    if LINUX or WINDOWS:
        parser.add_argument(
            "--pair", action="store_true", help="pair the Flipper over Bluetooth"
        )
    parser.add_argument("--version", action="version", version=f"%(prog)s {VERSION}")
    args = parser.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    terminal = sys.stdin.isatty() and sys.stdout.isatty()
    simple = args.once or args.plain or not terminal or os.environ.get("TERM") == "dumb"
    pair_again = (LINUX or WINDOWS) and args.pair
    if pair_again and not terminal:
        sys.exit("--pair asks questions, so it needs a terminal.")
    if args.wireless or pair_again or not simple and choose_wireless():
        need_bleak(ask=terminal)
        if WINDOWS and terminal:
            prepare_windows(pair_again)
        wireless = Wireless()
        if LINUX and pair_again:
            pair_from_view(wireless)
    else:
        wireless = None
        if not termios:
            need_pyserial(ask=terminal)
    if simple:
        return plain(args.once, wireless)
    while live(wireless):
        pair_from_view(wireless)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
