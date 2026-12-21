#!/usr/bin/env python3
"""Passerelle USB Linux pour l'application Flipper Codex Quotas."""

import argparse
import json
import math
from pathlib import Path
from queue import Empty, Queue
import shutil
import subprocess
from threading import Thread
import time

POLL_SECONDS = 30
MAX_RESET_SECONDS = 864_000
WINDOWS = (300, 10_080)
PROBE = b"CQ1?\n"
READY = b"CQ1 READY\n"
ERROR_FRAME = b"CQ1 E\n"


class SourceError(Exception):
    """Le serveur local n'a pas fourni de réponse exploitable."""


class Codex:
    def __init__(self, executable):
        self.process = subprocess.Popen(
            [executable, "app-server", "--listen", "stdio://"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1,
        )
        self.responses = Queue()
        self.request_id = 0
        self.reader = Thread(target=self._read_responses, daemon=True)
        self.reader.start()
        try:
            self.request(
                "initialize",
                {
                    "clientInfo": {"name": "flipper_codex_quotas", "version": "1.0"},
                },
            )
            self._send({"method": "initialized", "params": {}})
        except BaseException:
            self.close()
            raise

    def _read_responses(self):
        try:
            for line in self.process.stdout:
                try:
                    message = json.loads(line)
                except ValueError:
                    continue
                if isinstance(message, dict) and type(message.get("id")) is int:
                    self.responses.put(message)
        finally:
            self.responses.put(None)

    def _send(self, message):
        try:
            self.process.stdin.write(json.dumps(message, separators=(",", ":")) + "\n")
            self.process.stdin.flush()
        except OSError as error:
            raise SourceError("Le serveur local de Codex s'est arrêté.") from error

    def request(self, method, params=None):
        self.request_id += 1
        message = {"id": self.request_id, "method": method}
        if params is not None:
            message["params"] = params
        self._send(message)
        deadline = time.monotonic() + 12
        while True:
            try:
                response = self.responses.get(
                    timeout=max(0, deadline - time.monotonic())
                )
            except Empty as error:
                raise SourceError("Délai de réponse de Codex dépassé.") from error
            if response is None:
                raise SourceError("Le serveur local de Codex s'est arrêté.")
            if response.get("id") != self.request_id:
                continue
            if "error" in response or "result" not in response:
                raise SourceError(
                    "Codex ne renvoie pas les quotas. Vérifie ta connexion Internet "
                    "et lance `codex login status`."
                )
            return response["result"]

    def close(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        self.reader.join(timeout=2)
        try:
            self.process.stdin.close()
        except OSError:
            pass
        self.process.stdout.close()


def extract_windows(result, now):
    if not isinstance(result, dict):
        raise SourceError(
            "Réponse de quotas illisible. Vérifie la version de Codex CLI."
        )

    by_id = result.get("rateLimitsByLimitId")
    quota = by_id.get("codex") if isinstance(by_id, dict) else None
    if not isinstance(quota, dict):
        legacy = result.get("rateLimits")
        if isinstance(legacy, dict) and legacy.get("limitId") in (None, "codex"):
            quota = legacy
    windows = {duration: (-1, -1) for duration in WINDOWS}
    if not isinstance(quota, dict):
        return tuple(windows.values())

    for slot in ("primary", "secondary"):
        record = quota.get(slot)
        if not isinstance(record, dict):
            continue
        duration = record.get("windowDurationMins")
        used = record.get("usedPercent")
        if type(duration) is not int or duration not in windows:
            continue
        if type(used) is not int or not 0 <= used <= 999:
            continue

        timestamp = record.get("resetsAt")
        remaining = -1
        if type(timestamp) is int and 0 < timestamp <= 253_402_300_799:
            seconds = max(0, math.ceil(timestamp - now))
            if seconds <= MAX_RESET_SECONDS:
                remaining = seconds
        windows[duration] = (used, remaining)
    return tuple(windows.values())


def read_windows(source):
    result = source.request("account/rateLimits/read")
    return extract_windows(result, time.time())


def format_frame(windows, demo=False):
    kind = "D" if demo else "R"
    fields = " ".join(str(value) for window in windows for value in window)
    return f"CQ1 {kind} {fields}\n".encode("ascii")


def describe_usage(used):
    if used < 0:
        return "quota absent"
    return f"{max(0, 100 - used)} % restant · {used} % utilisé"


def flipper_ports(tty_root=Path("/sys/class/tty")):
    """Détecte les ports de console et de données à partir des descripteurs USB Linux."""
    ports = {}
    for tty in sorted(tty_root.glob("ttyACM*")):
        try:
            interface = (tty / "device").resolve(strict=True)
            device = interface.parent
            if (device / "idVendor").read_text().strip().lower() != "0483":
                continue
            if (device / "idProduct").read_text().strip().lower() != "5740":
                continue
            manufacturer = device / "manufacturer"
            serial = device / "serial"
            if not (
                (
                    manufacturer.exists()
                    and "Flipper Devices" in manufacturer.read_text()
                )
                or (serial.exists() and serial.read_text().strip().startswith("flip_"))
            ):
                continue
            number = int((interface / "bInterfaceNumber").read_text(), 16)
            ports[f"/dev/{tty.name}"] = number
        except (OSError, ValueError):
            # Un périphérique peut disparaître pendant l'énumération.
            continue
    return ports


def handshake(link):
    link.reset_input_buffer()
    for _ in range(3):
        link.write(PROBE)
        if link.read_until(READY, size=64).endswith(READY):
            return True
    return False


def session(link, executable, demo):
    # Wait for the Flipper app to answer before opening Codex or sending a reading.
    source = None
    last_error = None
    last_windows = None
    started = time.monotonic()
    try:
        while True:
            cycle = time.monotonic()
            try:
                if demo:
                    age = int(cycle - started)
                    windows = (
                        (min(100, 27 + age // 15), max(0, 7320 - age)),
                        (64, max(0, 192300 - age)),
                    )
                else:
                    if source is None:
                        source = Codex(executable)
                    windows = read_windows(source)
                link.write(format_frame(windows, demo))
                percentages = tuple(used for used, _ in windows)
                if percentages != last_windows or last_error is not None:
                    five_hours, weekly = map(describe_usage, percentages)
                    print(f"5 h [{five_hours}] | 7 jours [{weekly}]", flush=True)
                last_windows = percentages
                last_error = None
            except (SourceError, FileNotFoundError, PermissionError) as error:
                if source is not None:
                    source.close()
                    source = None
                link.write(ERROR_FRAME)
                if str(error) != last_error:
                    print(f"Codex · {error}", flush=True)
                    last_error = str(error)

            # Reading with a timeout also detects USB unplugging during the wait.
            until = cycle + POLL_SECONDS
            while time.monotonic() < until:
                link.read(64)
    finally:
        if source is not None:
            source.close()


def run_usb(executable, demo, explicit_port):
    try:
        import serial
    except ImportError as error:
        raise SourceError(
            "Installe pyserial avec `python -m pip install -r requirements.txt`."
        ) from error

    last_problem = None

    def report(message):
        nonlocal last_problem
        if message != last_problem:
            print(f"USB · {message}", flush=True)
            last_problem = message

    while True:
        detected = {} if explicit_port else flipper_ports()
        ports = (
            [explicit_port]
            if explicit_port
            else [path for path, number in detected.items() if number == 2]
        )
        if not ports:
            if detected:
                report(
                    "Flipper détecté, port de données absent. Ferme qFlipper et rouvre Codex Quotas sur le Flipper."
                )
            else:
                report("Aucun Flipper détecté. Vérifie le câble USB de données.")
        for path in ports:
            try:
                if explicit_port is None and not Path(path).exists():
                    report(f"{path} détecté. En attente du port série Linux.")
                    continue
                with serial.Serial(
                    path, 115200, timeout=0.7, write_timeout=2, exclusive=True
                ) as link:
                    if not handshake(link):
                        report(f"{path} ouvert. L’application Flipper ne répond pas.")
                        continue
                    print(f"Flipper connecté · {path}", flush=True)
                    last_problem = None
                    session(link, executable, demo)
            except (serial.SerialException, OSError) as error:
                report(str(error))
        time.sleep(1.5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument(
        "--demo", action="store_true", help="Utilise des valeurs fictives."
    )
    modes.add_argument(
        "--check", action="store_true", help="Vérifie les quotas sans Flipper."
    )
    parser.add_argument("--port", help="Port de données USB, par exemple /dev/ttyACM1.")
    arguments = parser.parse_args()

    try:
        executable = None if arguments.demo else shutil.which("codex")
        if not arguments.demo and executable is None:
            raise SourceError(
                "Codex CLI est introuvable dans le PATH. Consulte le guide."
            )
        if arguments.check:
            source = Codex(executable)
            try:
                for label, (used, reset) in zip(
                    ("5 h", "7 jours"), read_windows(source)
                ):
                    if used < 0:
                        print(f"{label} · quota absent")
                    else:
                        countdown = (
                            f"{reset} s avant réinitialisation"
                            if reset >= 0
                            else "date inconnue"
                        )
                        print(f"{label} · {describe_usage(used)} · {countdown}")
            finally:
                source.close()
        else:
            run_usb(executable, arguments.demo, arguments.port)
    except (SourceError, OSError) as error:
        parser.exit(1, f"{error}\n")
    except KeyboardInterrupt:
        print("\nRelais arrêté.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
