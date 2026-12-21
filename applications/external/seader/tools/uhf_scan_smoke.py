#!/usr/bin/env python3
"""Repeat Scan UHF transitions on a physical Flipper and save the evidence.

Run one group per invocation and reboot the Flipper between groups. This tool
never runs CLI logging while an RPC session is open.
"""

import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import time
import traceback
from pathlib import Path

try:
    import serial
except ImportError as exc:
    raise SystemExit("pyserial is required for the physical smoke runner") from exc


KEYS = {"up": 0, "down": 1, "right": 2, "left": 3, "ok": 4, "back": 5}
STATE_TEXT = {
    "sam_menu": ("Read UHF", "UHF Settings", "USB SAM Reader"),
    "recovery": ("Previous scan found", "Damaged previous scan"),
    "live": ("Recent sightings",),
    "list": ("tags", "reads"),
    "hunt": ("Hunt selected tag",),
    "menu": ("Hunt", "Read TID", "Save list"),
    "pick": ("OK Hunt this tag",),
    "tid": ("TID:",),
    "saved": ("List sa",),
}


def varint(value):
    out = bytearray()
    while value > 127:
        out.append((value & 127) | 128)
        value >>= 7
    out.append(value)
    return bytes(out)


def field(number, value):
    if isinstance(value, int):
        return varint(number << 3) + varint(value)
    return varint((number << 3) | 2) + varint(len(value)) + value


def fields(data):
    offset = 0
    while offset < len(data):
        key, offset = read_varint(data, offset)
        kind = key & 7
        if kind == 0:
            value, offset = read_varint(data, offset)
        elif kind == 2:
            size, offset = read_varint(data, offset)
            if size > len(data) - offset:
                raise ValueError("truncated protobuf field")
            value = data[offset : offset + size]
            offset += size
        else:
            raise ValueError(f"unsupported protobuf wire type {kind}")
        yield key >> 3, value


def read_varint(data, offset):
    value = 0
    for shift in range(0, 35, 7):
        if offset >= len(data):
            raise ValueError("truncated varint")
        byte = data[offset]
        offset += 1
        value |= (byte & 127) << shift
        if byte < 128:
            return value, offset
    raise ValueError("oversized varint")


def read_exact(port, size):
    data = bytearray()
    while len(data) < size:
        chunk = port.read(size - len(data))
        if not chunk:
            raise TimeoutError("Flipper RPC response timed out")
        data.extend(chunk)
    return bytes(data)


def wait_cli_prompt(port):
    deadline = time.monotonic() + 6
    output = bytearray()
    while time.monotonic() < deadline:
        byte = port.read(1)
        if byte:
            output.extend(byte)
            if output.endswith(b">: "):
                return
    raise TimeoutError("Flipper CLI prompt did not appear")


def recover_rpc(port_name):
    """Explicit diagnostic rescue, never part of a passing smoke cycle."""
    with serial.Serial(port_name, 115200, timeout=0.2, exclusive=True) as port:
        port.write(b"\x01\x00")  # Invalid Main closes an orphan RPC session.
        time.sleep(0.2)
        port.write(b"\x00")  # Wake rpc_cli's blocked pipe_receive().
        time.sleep(0.2)
        port.write(b"\r")  # Request a fresh CLI prompt.
        wait_cli_prompt(port)


class Rpc:
    def __init__(self, port_name):
        self.port = serial.Serial(port_name, 115200, timeout=3, exclusive=True)
        self.next_id = 1
        self.stream_active = False
        self.rpc_started = False

    def __enter__(self):
        try:
            wait_cli_prompt(self.port)
            self.port.write(b"start_rpc_session\r")
            self.rpc_started = True
            echoed = bytearray()
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline and b"start_rpc_session\r" not in echoed:
                echoed.extend(self.port.read(1))
            if b"start_rpc_session\r" not in echoed:
                raise TimeoutError("RPC command echo did not appear")
            time.sleep(0.1)
            self.port.reset_input_buffer()
            return self
        except Exception:
            self.close_rpc()
            raise

    def __exit__(self, *_):
        try:
            if self.stream_active:
                self.call(21, b"")
        except (TimeoutError, ValueError, RuntimeError):
            pass
        self.close_rpc()

    def close_rpc(self):
        try:
            if self.rpc_started:
                command_id = self.next_id
                self.next_id += 1
                self.send(command_id, 19, b"")
                try:
                    for _ in range(100):
                        if self.recv().get(1) == command_id:
                            break
                except (TimeoutError, ValueError):
                    pass
                # The firmware checks session_close_request only after the
                # next byte wakes rpc_cli's pipe_receive().
                time.sleep(0.1)
                self.port.write(b"\x00")
                deadline = time.monotonic() + 5
                output = bytearray()
                while time.monotonic() < deadline:
                    byte = self.port.read(1)
                    if byte:
                        output.extend(byte)
                        if output.endswith(b">: "):
                            break
                else:
                    raise TimeoutError("RPC StopSession did not restore the CLI prompt")
        finally:
            self.port.close()

    def recv(self):
        length = 0
        for shift in range(0, 35, 7):
            byte = read_exact(self.port, 1)[0]
            length |= (byte & 127) << shift
            if byte < 128:
                break
        if length > 8192:
            raise ValueError("oversized RPC response")
        payload = read_exact(self.port, length)
        try:
            return dict(fields(payload))
        except ValueError as exc:
            raise ValueError(f"invalid RPC frame {payload[:64].hex()}: {exc}") from exc

    def call(self, content_field, content):
        command_id = self.next_id
        self.next_id += 1
        self.send(command_id, content_field, content)
        for _ in range(100):
            response = self.recv()
            if response.get(1) == command_id:
                if response.get(2, 0) != 0:
                    raise RuntimeError(f"Flipper RPC status {response[2]}")
                return response
        raise TimeoutError("no matching RPC response")

    def send(self, command_id, content_field, content):
        message = field(1, command_id) + field(content_field, content)
        self.port.write(varint(len(message)) + message)

    def key(self, name):
        for phase in (0, 2, 1):
            self.call(23, field(1, KEYS[name]) + field(2, phase))
        time.sleep(0.12)

    def screen(self):
        command_id = self.next_id
        self.next_id += 1
        self.send(command_id, 20, b"")
        self.stream_active = True
        for _ in range(100):
            response = self.recv()
            if 22 in response:
                frame = dict(fields(response[22])).get(1)
                if frame is None or len(frame) != 1024:
                    raise ValueError("invalid screen frame")
                self.call(21, b"")
                self.stream_active = False
                return frame
        raise TimeoutError("no screen frame")


def cli(port_name, command):
    with serial.Serial(port_name, 115200, timeout=0.2, exclusive=True) as port:
        wait_cli_prompt(port)
        port.write(command.encode("ascii") + b"\r")
        deadline = time.monotonic() + 5
        output = bytearray()
        while time.monotonic() < deadline:
            output.extend(port.read(4096))
            if b">: " in output:
                return output.decode("utf-8", "replace")
    raise TimeoutError(f"CLI did not answer {command!r}")


def metrics(port_name):
    loader = cli(port_name, "loader info")
    if 'Application "Seader" is running' not in loader:
        raise RuntimeError(f"Seader is not running: {loader!r}")
    free = cli(port_name, "free")
    values = {
        name: int(value) for name, value in re.findall(r"([^\r\n:]+): (\d+)", free)
    }
    for required in ("Free heap size", "Maximum heap block"):
        if required not in values:
            raise RuntimeError(f"missing {required} in CLI free output")
    return values


def save_screen(frame, path):
    width, height = 128, 64
    pixels = bytearray(width * height)
    for page in range(8):
        for x in range(width):
            bits = frame[page * width + x]
            for bit in range(8):
                pixels[(page * 8 + bit) * width + x] = 0 if bits & (1 << bit) else 255
    try:
        from PIL import Image

        image = Image.frombytes("L", (width, height), bytes(pixels))
        image.resize((width * 8, height * 8)).save(path.with_suffix(".png"))
        return path.with_suffix(".png")
    except ImportError:
        pgm = path.with_suffix(".pgm")
        pgm.write_bytes(f"P5\n{width} {height}\n255\n".encode() + pixels)
        return pgm


def ocr(path):
    if not shutil.which("tesseract"):
        raise RuntimeError("tesseract is required for fail-closed screen checks")
    result = subprocess.run(
        ["tesseract", str(path), "stdout", "--psm", "6"],
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def observe(port_name, directory, name):
    with Rpc(port_name) as rpc:
        frame = rpc.screen()
    path = save_screen(frame, directory / name)
    return {"screen": str(path), "text": ocr(path), "metrics": metrics(port_name)}


def expect(observation, state):
    text = observation["text"].lower()
    markers = STATE_TEXT[state]
    matched = (
        all(marker.lower() in text for marker in markers)
        if state == "list"
        else any(marker.lower() in text for marker in markers)
    )
    if not matched:
        raise RuntimeError(f"expected {state} screen; OCR saw {observation['text']!r}")


def press(port_name, *keys):
    with Rpc(port_name) as rpc:
        for key in keys:
            rpc.key(key)


def selected_menu_item(frame):
    from PIL import Image, ImageOps

    pixels = bytearray(128 * 64)
    for page in range(8):
        for x in range(128):
            bits = frame[page * 128 + x]
            for bit in range(8):
                pixels[(page * 8 + bit) * 128 + x] = 0 if bits & (1 << bit) else 255
    image = Image.frombytes("L", (128, 64), bytes(pixels))
    dark_rows = [
        y
        for y in range(64)
        if sum(image.getpixel((x, y)) < 128 for x in range(120)) > 105
    ]
    if not dark_rows:
        raise RuntimeError("menu selection bar not found")
    groups = [[dark_rows[0]]]
    for y in dark_rows[1:]:
        if y - groups[-1][-1] <= 4:
            groups[-1].append(y)
        else:
            groups.append([y])
    bar = max(groups, key=lambda rows: rows[-1] - rows[0])
    crop = ImageOps.invert(
        image.crop((0, max(0, bar[0] - 1), 115, min(64, bar[-1] + 2)))
    )
    buffer = io.BytesIO()
    crop.resize((crop.width * 8, crop.height * 8)).save(buffer, format="PNG")
    result = subprocess.run(
        ["tesseract", "stdin", "stdout", "--psm", "7"],
        input=buffer.getvalue(),
        capture_output=True,
        check=True,
    )
    return result.stdout.decode("utf-8", "replace").strip()


def wait_screen(port_name, directory, label, state, seconds=30):
    deadline = time.monotonic() + seconds
    last = None
    while time.monotonic() < deadline:
        last = observe(port_name, directory, label)
        try:
            expect(last, state)
            return last
        except RuntimeError:
            time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for {state}; last OCR: {last['text']!r}")


def wait_scan_entry(port_name, directory, label, seconds=30):
    deadline = time.monotonic() + seconds
    last = None
    while time.monotonic() < deadline:
        last = observe(port_name, directory, label)
        for state in ("recovery", "live"):
            try:
                expect(last, state)
                return state, last
            except RuntimeError:
                pass
        time.sleep(0.5)
    raise RuntimeError(f"timed out waiting for scan entry; last OCR: {last['text']!r}")


def reads_shown(observation):
    """Reads count from the live screen. The line is read alone: full-screen OCR garbles it."""
    from PIL import Image

    buffer = io.BytesIO()
    Image.open(observation["screen"]).crop((0, 13 * 8, 1024, 26 * 8)).save(
        buffer, format="PNG"
    )
    result = subprocess.run(
        ["tesseract", "stdin", "stdout", "--psm", "7"],
        input=buffer.getvalue(),
        capture_output=True,
        check=True,
    )
    match = re.search(r"Reads\s*(\d+)", result.stdout.decode("utf-8", "replace"))
    return int(match.group(1)) if match else None


def soak(args, directory, index):
    """Holds the live scan for --live-seconds and checks that reads keep arriving."""
    samples = []
    deadline = time.monotonic() + args.live_seconds
    last_reads, last_progress = None, time.monotonic()
    while time.monotonic() < deadline:
        time.sleep(args.soak_interval)
        sample = observe(args.port, directory, f"{index:03d}-soak")
        text = sample["text"]
        reads = reads_shown(sample)
        samples.append(
            {
                "at": round(args.live_seconds - (deadline - time.monotonic()), 1),
                "reads": reads,
                "text": text,
                "metrics": sample["metrics"],
            }
        )
        (directory / "soak.json").write_text(json.dumps(samples, indent=2) + "\n")
        if (
            "recent sightings" not in text.lower()
            and "saving batch" not in text.lower()
        ):
            raise RuntimeError(f"scan left the live screen during soak: {text!r}")
        # Any change counts: OCR misreads a digit now and then, so "higher" is not reliable.
        if reads is not None and reads != last_reads:
            last_reads, last_progress = reads, time.monotonic()
        elif time.monotonic() - last_progress > 120:
            raise RuntimeError(f"no new reads for two minutes; last OCR: {text!r}")
    return samples


def enter_scan(port_name):
    with Rpc(port_name) as rpc:
        for _ in range(16):
            selected = selected_menu_item(rpc.screen())
            if selected == "Scan UHF":
                rpc.key("ok")
                return
            rpc.key("down")
    raise RuntimeError("Scan UHF was not found in the menu")


def run(args):
    directory = args.output_dir
    directory.mkdir(parents=True, exist_ok=False)
    if args.install:
        if args.port.endswith("1") and Path(args.port[:-1] + "3").exists():
            raise RuntimeError(
                "dual CDC app is active; exit Hardware Exerciser before installing"
            )
        environment = os.environ.copy()
        environment.pop("SEADER_USB_TEST_MODE", None)
        environment.pop("SEADER_RESOURCE_TRANSITION_LOG", None)
        with (directory / "install.log").open("w") as install_log:
            subprocess.run(
                ["ufbt", "launch", "APPID=seader", f"FLIP_PORT={args.port}"],
                check=True,
                env=environment,
                stdout=install_log,
                stderr=subprocess.STDOUT,
                timeout=90,
            )
    fap = Path("dist/seader.fap")
    if not fap.is_file():
        raise RuntimeError("normal FAP missing; run ufbt before the smoke test")
    evidence = {
        "group": args.group,
        "cycles_requested": args.cycles,
        "local_fap_sha256": hashlib.sha256(fap.read_bytes()).hexdigest(),
        "git_head": subprocess.check_output(
            ["git", "rev-parse", "HEAD"], text=True
        ).strip(),
        "installed_by_runner": args.install,
        "device_info": cli(args.port, "device_info"),
        "cycles": [],
    }
    evidence["baseline"] = metrics(args.port)
    wait_screen(args.port, directory, "initial-menu", "sam_menu", 90)
    if args.group == "recovery":
        enter_scan(args.port)
        seed_state, _ = wait_scan_entry(args.port, directory, "recovery-seed")
        if seed_state == "recovery":
            press(args.port, "back")
        else:
            press(args.port, "ok")
            wait_screen(
                args.port, directory, "recovery-seed-list", "list", args.stop_timeout
            )
            press(args.port, "back")
        wait_screen(args.port, directory, "recovery-seed-exit", "sam_menu")
    for index in range(args.cycles):
        cycle = {"index": index + 1}
        started = time.monotonic()
        enter_scan(args.port)
        entry_state, first = wait_scan_entry(args.port, directory, f"{index:03d}-entry")
        cycle["entry"] = first
        if args.group == "recovery":
            if entry_state != "recovery":
                raise RuntimeError("expected retained recovery prompt")
            press(args.port, "back")
        else:
            if entry_state == "recovery":
                if not args.allow_discard_current:
                    raise RuntimeError(
                        "old scan present; pass --allow-discard-current after backing it up"
                    )
                press(args.port, "down")
            wait_screen(args.port, directory, f"{index:03d}-live", "live")
            if args.group == "soak":
                cycle["samples"] = soak(args, directory, index)
            else:
                time.sleep(args.live_seconds)
            if args.group == "pick":
                # Choose the second recent tag, home in on it, then return to the scan.
                press(args.port, "down")
                wait_screen(args.port, directory, f"{index:03d}-pick", "pick")
                press(args.port, "down")
                press(args.port, "ok")
                cycle["hunt"] = wait_screen(
                    args.port, directory, f"{index:03d}-pick-hunt", "hunt"
                )
                time.sleep(1)
                press(args.port, "back")
                # OCR misreads a count now and then, so look until two readings rise.
                counts = []
                for sample in range(8):
                    count = reads_shown(
                        wait_screen(
                            args.port,
                            directory,
                            f"{index:03d}-resumed-{sample}",
                            "live",
                        )
                    )
                    if count is not None:
                        counts.append(count)
                    if len(counts) >= 2 and counts[-1] > counts[0]:
                        break
                    time.sleep(1)
                else:
                    raise RuntimeError(
                        f"scan did not resume after hunt: reads {counts}"
                    )
                cycle["resumed_reads"] = counts
            stop_started = time.monotonic()
            press(args.port, "ok")
            listing = wait_screen(
                args.port, directory, f"{index:03d}-list", "list", args.stop_timeout
            )
            cycle["stop_seconds"] = time.monotonic() - stop_started
            cycle["list"] = listing
            if args.group == "hunt":
                if "no tags" in listing["text"].lower():
                    raise RuntimeError("hunt group requires a tag in the field")
                press(args.port, "ok")
                wait_screen(args.port, directory, f"{index:03d}-menu", "menu")
                press(args.port, "ok")
                wait_screen(args.port, directory, f"{index:03d}-hunt", "hunt")
                press(args.port, "back")
                wait_screen(args.port, directory, f"{index:03d}-after-hunt", "list")
            if args.group == "tid":
                if "no tags" in listing["text"].lower():
                    raise RuntimeError("tid group requires a tag in the field")
                # A tag seen once at the edge of the field cannot be asked for its TID:
                # move down to a row that was read often.
                for row in range(32):
                    seen = re.search(
                        r"^(\S+?)\s*reads\s*RSSI", listing["text"], re.MULTILINE
                    )
                    count = (
                        seen.group(1).replace("l", "1").replace("O", "0")
                        if seen
                        else ""
                    )
                    if count.isdigit() and int(count) >= 10:
                        break
                    press(args.port, "down")
                    time.sleep(0.3)
                    listing = observe(args.port, directory, f"{index:03d}-row-{row}")
                else:
                    raise RuntimeError("tid group found no tag with ten reads")
                press(args.port, "ok")
                wait_screen(args.port, directory, f"{index:03d}-menu", "menu")
                press(args.port, "down", "ok")
                # A tag that has left the field shows "TID read failed"; that fails the cycle.
                cycle["tid"] = wait_screen(
                    args.port, directory, f"{index:03d}-tid", "tid"
                )
                press(args.port, "back")
                wait_screen(args.port, directory, f"{index:03d}-after-tid", "list")
                press(args.port, "ok")
                wait_screen(args.port, directory, f"{index:03d}-menu-2", "menu")
                save_started = time.monotonic()
                press(args.port, "down", "down", "ok")
                wait_screen(args.port, directory, f"{index:03d}-saved", "saved")
                cycle["save_seconds"] = time.monotonic() - save_started
                press(args.port, "ok")
                wait_screen(args.port, directory, f"{index:03d}-after-save", "list")
            press(args.port, "back")
        cycle["exit_seconds"] = time.monotonic() - started
        cycle["after_exit"] = wait_screen(
            args.port, directory, f"{index:03d}-after-exit", "sam_menu"
        )
        evidence["cycles"].append(cycle)
        (directory / "result.json").write_text(json.dumps(evidence, indent=2) + "\n")
        recent = [
            item["after_exit"]["metrics"]["Maximum heap block"]
            for item in evidence["cycles"][-5:]
        ]
        if len(recent) == 5 and all(a > b for a, b in zip(recent, recent[1:])):
            if recent[0] - recent[-1] > 1024:
                raise RuntimeError(
                    "largest free block declined on five consecutive exits"
                )
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument(
        "--group", choices=("recovery", "live", "hunt", "pick", "tid", "soak")
    )
    parser.add_argument("--soak-interval", type=float, default=30)
    parser.add_argument("--cycles", type=int, default=20)
    parser.add_argument("--live-seconds", type=float, default=2)
    parser.add_argument("--stop-timeout", type=float, default=30)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--allow-discard-current", action="store_true")
    parser.add_argument("--no-install", dest="install", action="store_false")
    parser.add_argument("--recover-rpc", action="store_true")
    args = parser.parse_args()
    if args.recover_rpc:
        if args.group or args.output_dir:
            parser.error("--recover-rpc cannot be combined with a smoke group")
        try:
            recover_rpc(args.port)
            print(
                "CLI prompt restored; this was a diagnostic rescue, not a passing test"
            )
        except Exception as exc:
            print(f"RPC recovery failed: {exc}", file=sys.stderr)
            raise SystemExit(1) from exc
        return
    if not args.group or not args.output_dir:
        parser.error("--group and --output-dir are required for a smoke test")
    if args.cycles < 1 or args.live_seconds < 0 or args.stop_timeout <= 0:
        parser.error("cycles, live seconds, and stop timeout must be positive")
    try:
        result = run(args)
        print(
            f"passed {len(result['cycles'])} {args.group} cycles; evidence: {args.output_dir}"
        )
    except Exception as exc:
        if args.output_dir.is_dir():
            (args.output_dir / "failure.txt").write_text(traceback.format_exc())
        print(f"smoke test failed: {exc}", file=sys.stderr)
        raise SystemExit(1) from exc


if __name__ == "__main__":
    main()
