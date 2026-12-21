"""Provision an attached Codex Quotas Devboard over its USB serial port."""

import argparse
import base64
from getpass import getpass
from pathlib import Path
import re
import time
from urllib.parse import urlsplit

import serial


def validated_url(value):
    url = urlsplit(value)
    if (
        url.scheme != "https"
        or url.path != "/v1/quotas"
        or not url.hostname
        or url.username
        or url.password
        or url.fragment
        or url.query
        or not 1 <= (url.port or 443) <= 65535
        or any(not char.isascii() or ord(char) <= 32 for char in value)
        or len(value) > 253
    ):
        raise ValueError("Use https://<hostname>:8765/v1/quotas")
    return value


def board_frame(url, ssid, password, token, ntp, ca):
    if not 1 <= len(ssid.encode()) <= 32 or len(password.encode()) > 63:
        raise ValueError("The Wi-Fi SSID or password is too long")
    if not re.fullmatch("[0-9a-f]{64}", token):
        raise ValueError("The token file must contain a 64-digit relay token")
    fields = (validated_url(url), ssid, password, token, ntp)
    if any(set(field) & {"\x00", "\r", "\n"} for field in fields):
        raise ValueError("Unexpected control character in settings")
    if not ntp or len(ntp.encode()) > 253:
        raise ValueError("Invalid NTP hostname")
    if (
        not ca.startswith("-----BEGIN CERTIFICATE-----\n")
        or not ca.rstrip().endswith("-----END CERTIFICATE-----")
        or len(ca.encode()) > 2400
    ):
        raise ValueError("Use the relay's public ca.crt file in PEM format")
    body = "\n".join((*fields, ca))
    frame = b"CQCFG " + base64.b64encode(body.encode()) + b"\n"
    if len(frame) > 4097:
        raise ValueError("Configuration is too large for the board")
    return frame


def await_reply(port, expected, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        reply = port.readline(128).strip()
        if reply == expected:
            return True
        if reply == b"CQCFG ERROR":
            raise ValueError("The board rejected the configuration")
    return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--port", required=True, help="USB serial device of the Devboard"
    )
    parser.add_argument("--url", required=True)
    parser.add_argument("--ca", type=Path, required=True)
    parser.add_argument("--token-file", type=Path, required=True)
    parser.add_argument("--ntp", default="pool.ntp.org")
    args = parser.parse_args()
    try:
        ca = args.ca.read_text()
        token = args.token_file.read_text().strip()
        ssid = input("Wi-Fi SSID (2.4 GHz): ")
        password = getpass("Wi-Fi password: ")
        frame = board_frame(args.url, ssid, password, token, args.ntp, ca)
        with serial.Serial(
            args.port, 115200, timeout=0.3, write_timeout=4, exclusive=True
        ) as port:
            for _ in range(6):
                port.write(b"CQPING\n")
                if await_reply(port, b"CQBOARD 1", 0.6):
                    break
            else:
                raise ValueError("No reply from the Codex Quotas Devboard firmware")
            port.write(frame)
            if not await_reply(port, b"CQCFG OK", 8):
                raise ValueError("The board did not confirm that settings were saved")
        print("Devboard configured")
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
