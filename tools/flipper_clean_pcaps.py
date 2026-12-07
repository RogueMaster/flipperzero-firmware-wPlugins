#!/usr/bin/env python3
"""Delete every .pcap in the pwnagotchi pcap dir on the Flipper SD."""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flipper_pull_pcap import Cli, PCAP_DIR  # noqa: E402


def main():
    cli = Cli("COM3")
    cli.ser.reset_input_buffer()
    # Sync past the banner.
    cli.command("device_info")

    listing = cli.command(f'storage list "{PCAP_DIR}"').decode("ascii", "ignore")
    names = []
    for line in listing.splitlines():
        m = re.match(r"\s*\[F\]\s+(.+?)\s+\d+b\s*$", line)
        if m and m.group(1).lower().endswith(".pcap"):
            names.append(m.group(1))

    if not names:
        print("No .pcap files to remove")
        cli.close()
        return 0

    removed = 0
    for name in names:
        path = f"{PCAP_DIR}/{name}"
        resp = cli.command(f'storage remove "{path}"').decode("ascii", "ignore")
        ok = "Storage error" not in resp
        print(("removed " if ok else "failed  ") + path)
        if ok:
            removed += 1
    print(f"removed {removed}/{len(names)}")
    cli.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
