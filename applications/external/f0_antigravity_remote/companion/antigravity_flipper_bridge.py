#!/usr/bin/env python3
"""Antigravity -> Flipper Zero USB telemetry bridge (v2.0).

Supports both:
- Antigravity Desktop App: polls `agy usage --json` every 45s (if `agy` CLI is installed & signed in)
- Antigravity CLI: watches ~/.gemini/antigravity-cli/flipper_state.txt from statusline_hook.py

Install pyserial:
    python3 -m pip install pyserial

Run:
    python3 antigravity_flipper_bridge.py
    python3 antigravity_flipper_bridge.py --demo
"""

import argparse
import json
import pathlib
import re
import shutil
import subprocess
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    print("Missing dependency: pyserial. Install with: python3 -m pip install pyserial")
    sys.exit(1)


FLIPPER_VID = 0x0483
FLIPPER_PID = 0x5740
STATE_FILE = pathlib.Path.home() / ".gemini" / "antigravity-cli" / "flipper_state.txt"
USAGE_POLL_SECONDS = 45.0


def port_sort_key(device):
    nums = re.findall(r"\d+", device)
    return (device.rstrip("0123456789"), int(nums[-1]) if nums else 0, device)


def probe_telemetry_port(device, baud):
    """Send AGY_PING and check for AGY_PONG so we never attach to the Flipper CLI port."""
    try:
        with serial.Serial(device, baud, timeout=0.25, write_timeout=0.5) as ser:
            ser.reset_input_buffer()
            ser.write(b"AGY_PING\n")
            ser.flush()
            deadline = time.monotonic() + 0.5
            while time.monotonic() < deadline:
                line = ser.readline().decode("utf-8", errors="ignore").strip()
                if line == "AGY_PONG":
                    return True
    except (serial.SerialException, OSError):
        return False
    return False


def find_flipper_telemetry_port(baud=115200):
    """Find Flipper Zero's secondary CDC port (interface 1) when usb_cdc_dual is active."""
    flipper_ports = [
        p.device
        for p in serial.tools.list_ports.comports()
        if p.vid == FLIPPER_VID and p.pid == FLIPPER_PID
    ]
    if not flipper_ports:
        return None

    flipper_ports.sort(key=port_sort_key)

    for dev in flipper_ports:
        if probe_telemetry_port(dev, baud):
            return dev

    # Fallback for v1.x firmware without AGY_PONG: pick the higher-numbered port.
    if len(flipper_ports) >= 2:
        return flipper_ports[1]
    return flipper_ports[0]


def format_reset(seconds):
    if seconds is None:
        return ""
    try:
        sec = int(seconds)
    except (TypeError, ValueError):
        return ""
    if sec <= 0:
        return "now"
    hours, rem = divmod(sec, 3600)
    mins = rem // 60
    if hours > 0:
        return f"{hours}h{mins:02d}m" if mins else f"{hours}h"
    return f"{mins}m"


def parse_frame_fields(frame):
    out = {}
    if not frame or not frame.startswith("AGY|"):
        return out
    for part in frame[4:].split("|"):
        if "=" in part:
            k, v = part.split("=", 1)
            out[k.strip()] = v.strip()
    return out


def build_frame_from_fields(fields):
    order = ("m", "s", "e", "md", "q", "r", "c")
    parts = ["AGY"]
    for k in order:
        val = str(fields.get(k, "")).replace("|", "/").strip()
        if val != "":
            parts.append(f"{k}={val}")
    return "|".join(parts)


def read_cached_frame():
    if not STATE_FILE.exists():
        return None
    try:
        text = STATE_FILE.read_text(encoding="utf-8").strip()
        return text if text.startswith("AGY|") else None
    except OSError:
        return None


def parse_agy_usage_json(data):
    """Extract lowest remaining quota bucket and model label from `agy usage --json`."""
    best_pct = -1
    best_reset = ""
    best_model = ""

    def inspect_entry(entry, label=""):
        nonlocal best_pct, best_reset, best_model
        if not isinstance(entry, dict) or entry.get("disabled"):
            return
        frac = entry.get("remaining_fraction")
        pct = None
        if frac is not None:
            try:
                pct = max(0, min(100, int(round(float(frac) * 100))))
            except (TypeError, ValueError):
                pct = None
        elif entry.get("remaining_percentage") is not None:
            try:
                pct = max(0, min(100, int(round(float(entry["remaining_percentage"])))))
            except (TypeError, ValueError):
                pct = None

        if pct is not None and (best_pct == -1 or pct < best_pct):
            best_pct = pct
            best_reset = format_reset(entry.get("reset_in_seconds"))
            if label:
                best_model = label[:22]

    if isinstance(data, dict):
        # Support both {"quota": {...}} and direct bucket/list structures.
        if isinstance(data.get("quota"), dict):
            for k, v in data["quota"].items():
                inspect_entry(v, k)
        for list_key in ("limits", "buckets", "quotas", "usage"):
            items = data.get(list_key)
            if isinstance(items, list):
                for item in items:
                    if isinstance(item, dict):
                        lbl = str(
                            item.get("model_group")
                            or item.get("group")
                            or item.get("name")
                            or ""
                        )
                        inspect_entry(item, lbl)
            elif isinstance(items, dict):
                for k, v in items.items():
                    inspect_entry(v, k)
        if best_pct == -1:
            for k, v in data.items():
                inspect_entry(v, k)
    elif isinstance(data, list):
        for item in data:
            if isinstance(item, dict):
                lbl = str(
                    item.get("model_group")
                    or item.get("group")
                    or item.get("name")
                    or ""
                )
                inspect_entry(item, lbl)

    return best_pct, best_reset, best_model


def poll_agy_usage(debug=False):
    agy_bin = shutil.which("agy")
    if not agy_bin:
        return None
    try:
        res = subprocess.run(
            [agy_bin, "usage", "--json"],
            capture_output=True,
            text=True,
            timeout=15,
            check=False,
        )
        if res.returncode != 0 or not res.stdout.strip():
            if debug:
                print(
                    f"[debug] agy usage rc={res.returncode} stderr={res.stderr.strip()}"
                )
            return None
        data = json.loads(res.stdout)
        if debug:
            print(f"[debug] agy usage json={res.stdout.strip()[:240]}")
        pct, reset_str, model = parse_agy_usage_json(data)
        if pct < 0:
            return None
        fields = {"q": str(pct)}
        if reset_str:
            fields["r"] = reset_str
        if model:
            fields["m"] = model
        return fields
    except (OSError, subprocess.SubprocessError, json.JSONDecodeError) as exc:
        if debug:
            print(f"[debug] agy usage error: {exc}")
        return None


def merge_frame(usage_fields, hook_frame):
    merged = {"m": "Antigravity", "s": "idle"}
    if usage_fields:
        merged.update(usage_fields)
    if hook_frame:
        merged.update(parse_frame_fields(hook_frame))
    return build_frame_from_fields(merged)


def status_line(msg):
    print(f"\r{msg:<72}", end="", flush=True)


def format_short_status(port, frame):
    fields = parse_frame_fields(frame)
    model = fields.get("m", "AGY")
    quota = fields.get("q", "--")
    reset = fields.get("r", "")
    state = fields.get("s", "idle")
    rst = f" ({reset})" if reset else ""
    return f"[OK] {port} | {model} {quota}%{rst} | {state}"


def run_demo(ser, port="USB"):
    frames = [
        "AGY|m=Neon|e=high|q=86|r=3h40m|c=28|s=idle|md=plan",
        "AGY|m=Neon|e=high|q=84|r=3h39m|c=34|s=working|md=plan",
        "AGY|m=Neon|e=xhigh|q=81|r=3h38m|c=47|s=tool_use|md=auto",
        "AGY|m=Neon|e=xhigh|q=80|r=3h37m|c=52|s=reviewing|md=auto",
        "AGY|m=Helium|e=med|q=95|r=4h15m|c=19|s=idle|md=edits",
    ]
    idx = 0
    while True:
        frame = frames[idx % len(frames)]
        ser.write((frame + "\n").encode("utf-8"))
        ser.flush()
        status_line(f"[DEMO] {format_short_status(port, frame)[5:]}")
        idx += 1
        time.sleep(2.5)


def run_live(ser, port="USB", debug=False):
    has_agy = shutil.which("agy") is not None
    if debug:
        print(f"Live mode on {port} (agy={'yes' if has_agy else 'no'})")

    last_sent = ""
    last_mtime = 0.0
    last_poll = 0.0
    usage_fields = None
    hook_frame = read_cached_frame()

    if has_agy:
        usage_fields = poll_agy_usage(debug=debug)
        last_poll = time.monotonic()

    if usage_fields or hook_frame:
        frame = merge_frame(usage_fields, hook_frame)
        ser.write((frame + "\n").encode("utf-8"))
        ser.flush()
        last_sent = frame
        status_line(format_short_status(port, frame))
    else:
        hint = "warte auf agy-Daten" if has_agy else "agy CLI fehlt (nutze --demo)"
        status_line(f"[OK] {port} | {hint}")

    while True:
        now = time.monotonic()

        if ser.in_waiting > 0:
            incoming = ser.readline().decode("utf-8", errors="ignore").strip()
            if incoming == "AGY_PING":
                if has_agy and (now - last_poll) > 5.0:
                    polled = poll_agy_usage(debug=debug)
                    if polled:
                        usage_fields = polled
                    last_poll = now
                hook_frame = read_cached_frame() or hook_frame
                frame = (
                    merge_frame(usage_fields, hook_frame)
                    if (usage_fields or hook_frame)
                    else "AGY|m=Antigravity|s=idle"
                )
                ser.write((frame + "\n").encode("utf-8"))
                ser.flush()
                last_sent = frame
                if debug:
                    print(f"\n[PING] -> {frame}")
                else:
                    status_line(format_short_status(port, frame))

        if has_agy and (now - last_poll) >= USAGE_POLL_SECONDS:
            polled = poll_agy_usage(debug=debug)
            last_poll = now
            if polled:
                usage_fields = polled
                frame = merge_frame(usage_fields, hook_frame)
                if frame != last_sent:
                    ser.write((frame + "\n").encode("utf-8"))
                    ser.flush()
                    last_sent = frame
                    if debug:
                        print(f"\n[USAGE] -> {frame}")
                    else:
                        status_line(format_short_status(port, frame))

        if STATE_FILE.exists():
            try:
                mtime = STATE_FILE.stat().st_mtime
            except OSError:
                mtime = last_mtime
            if mtime != last_mtime:
                last_mtime = mtime
                hook_frame = read_cached_frame()
                if hook_frame:
                    frame = merge_frame(usage_fields, hook_frame)
                    if frame != last_sent:
                        ser.write((frame + "\n").encode("utf-8"))
                        ser.flush()
                        last_sent = frame
                        if debug:
                            print(f"\n[HOOK] -> {frame}")
                        else:
                            status_line(format_short_status(port, frame))

        time.sleep(0.15)


def main():
    parser = argparse.ArgumentParser(
        description="Antigravity -> Flipper Zero USB Telemetry Bridge v2.1"
    )
    parser.add_argument("--port", help="Serial port path (e.g. COM5, /dev/ttyACM1)")
    parser.add_argument(
        "--baud", type=int, default=115200, help="Baud rate (default: 115200)"
    )
    parser.add_argument(
        "--demo",
        action="store_true",
        help="Send demo telemetry frames to test Flipper UI",
    )
    parser.add_argument(
        "--debug", action="store_true", help="Print verbose debug output"
    )
    args = parser.parse_args()

    while True:
        port = args.port or find_flipper_telemetry_port(args.baud)
        if not port:
            status_line("[..] Warte auf Flipper Zero (USB)...")
            time.sleep(1.5)
            continue

        try:
            with serial.Serial(port, args.baud, timeout=0.1) as ser:
                if args.demo:
                    run_demo(ser, port=port)
                else:
                    run_live(ser, port=port, debug=args.debug)
        except KeyboardInterrupt:
            print("\nBeendet.")
            break
        except serial.SerialException:
            status_line("[..] Verbindung getrennt, verbinde neu...")
            time.sleep(2.0)


if __name__ == "__main__":
    main()
