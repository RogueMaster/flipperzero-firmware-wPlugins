#!/usr/bin/env python3
"""Drive the pwnagotchi FAP over the Flipper CLI and pull the SD PCAP.

The FAP starts PCAP recording + Auto Passive on launch. We open Settings,
switch Auto Passive -> Auto Active (confirm), let it deauth/capture, then
close the app (which flushes the PCAP) and download the newest file.

Requires: Flipper on COM3, ESP UART wired to the Flipper (ESP USB unplugged).
"""

import os
import sys
import time

sys.path.insert(0, os.path.expanduser(r"~\.ufbt\current\scripts"))
from flipper.storage import FlipperStorage  # noqa: E402

PORT = "COM3"
PCAP_DIR = "/ext/apps_data/gotchiflip/pcap"
LOCAL_DIR = os.path.join(os.environ.get("TEMP", "."), "opencode")


def newest_pcap(storage):
    newest = None
    for path, _dirs, files in storage.walk(PCAP_DIR):
        for name in files:
            if not name.lower().endswith(".pcap"):
                continue
            full = f"{path}/{name}".replace("//", "/")
            if newest is None or full > newest:
                newest = full
    return newest


def main():
    capture_seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 90.0
    os.makedirs(LOCAL_DIR, exist_ok=True)

    with FlipperStorage(PORT) as storage:
        print("Driving UI: Main -> Settings -> Auto(Passive->Active) -> Confirm")
        for key in ("right", "right", "ok"):
            resp = storage.send_and_wait_prompt(f"input send {key} short\r")
            print(f"  {key}: {resp.decode('ascii', 'replace').strip()!r}")
            time.sleep(0.5)

        print(f"Capturing for {capture_seconds:.0f}s (Auto Active)...")
        time.sleep(capture_seconds)

        print("Closing app to flush PCAP")
        storage.send_and_wait_eol("loader close\r")
        for _ in range(4):
            tail = storage.read.until(storage.CLI_EOL).decode("ascii", "replace").strip()
            if tail:
                print(f"  {tail}")
        storage.read.until(storage.CLI_PROMPT)
        time.sleep(2.0)

        target = newest_pcap(storage)
        if not target:
            print("No PCAP found on SD")
            return 2
        print(f"Newest PCAP: {target}")

        local_path = os.path.join(LOCAL_DIR, os.path.basename(target))
        storage.receive_file(target, local_path)
        print(f"Saved: {local_path} ({os.path.getsize(local_path)} bytes)")
        return 0


if __name__ == "__main__":
    sys.exit(main())
