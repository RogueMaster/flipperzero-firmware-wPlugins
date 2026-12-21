"""Test the private relay from the same network as the Wi-Fi Devboard."""

import argparse
from http.client import HTTPSConnection, HTTPException
from pathlib import Path
import re
import socket
import ssl
import time
from urllib.parse import urlsplit

FRAME = re.compile(
    rb"CQ1 ([RD]) (-?[0-9]{1,3}) (-?[0-9]{1,6}) (-?[0-9]{1,3}) (-?[0-9]{1,6})\n"
)


def describe(status, body):
    if status == 401:
        return False, "HTTPS works, but the relay rejected the token."
    if status == 503:
        return (
            False,
            "HTTPS and token work, but Codex has not supplied a fresh reading.",
        )
    if status != 200:
        return False, f"Unexpected HTTP status: {status}."
    match = FRAME.fullmatch(body)
    if not match:
        return False, "The relay sent an unexpected quota frame."
    fields = [int(value) for value in match.groups()[1:]]
    for used, reset in zip(fields[::2], fields[1::2]):
        if not (
            -1 <= used <= 999 and -1 <= reset <= 864000 and (used != -1 or reset == -1)
        ):
            return False, "The relay sent an unexpected quota frame."
    mode = "demo" if match[1] == b"D" else "live"
    return True, f"Relay OK: valid TLS, accepted token, {mode} frame."


def check(url, ca, token, wait):
    target = urlsplit(url)
    if (
        target.scheme != "https"
        or target.path != "/v1/quotas"
        or not target.hostname
        or target.username
        or target.password
        or target.query
        or target.fragment
    ):
        raise ValueError("Use https://<hostname>:8765/v1/quotas.")
    if not re.fullmatch(r"[0-9a-f]{64}", token):
        raise ValueError("Invalid relay token file.")
    context = ssl.create_default_context(cafile=str(ca))
    deadline = time.monotonic() + wait
    while True:
        conn = HTTPSConnection(target.hostname, target.port, timeout=4, context=context)
        try:
            conn.request(
                "GET", target.path, headers={"Authorization": f"Bearer {token}"}
            )
            result = conn.getresponse()
            status, body = result.status, result.read(49)
        finally:
            conn.close()
        if status != 503 or time.monotonic() >= deadline:
            return describe(status, body)
        time.sleep(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", required=True)
    parser.add_argument("--ca", type=Path, required=True)
    parser.add_argument("--token-file", type=Path, required=True)
    parser.add_argument(
        "--wait", type=int, choices=range(61), metavar="0..60", default=30
    )
    args = parser.parse_args()
    try:
        ok, message = check(
            args.url, args.ca, args.token_file.read_text().strip(), args.wait
        )
    except socket.gaierror:
        ok, message = (
            False,
            "DNS failed: check that the relay name resolves on this Wi-Fi.",
        )
    except ssl.SSLError:
        ok, message = (
            False,
            "TLS verification failed: check the hostname, relay CA and system time.",
        )
    except (HTTPException, OSError, ValueError) as error:
        ok, message = False, f"Relay check failed: {error}"
    print(message)
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
