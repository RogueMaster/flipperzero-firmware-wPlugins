#!/usr/bin/env python3
"""FPSI v1: securely send a new record or password to an opened FlipperPass screen."""
import argparse
import os
import struct
import sys
from getpass import getpass

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

MAGIC = b"FPSI"
VERSION = 1
MODE_PASSWORD = 1
MODE_RECORD = 2
HELLO_SIZE = 22
INFO = b"FlipperPass/FPSI/v1/PC-to-device"
LIMITS = (32, 48, 64, 48)


def printable_ascii(text, maximum, required=False):
    data = text.encode("ascii")
    if (
        len(data) > maximum
        or (required and not data)
        or any(b < 32 or b > 126 for b in data)
    ):
        raise ValueError(
            f"Expected {'1' if required else '0'}–{maximum} printable ASCII characters."
        )
    return data


def record_payload(service, login, password, domain):
    fields = [
        printable_ascii(text, limit, required=i in (0, 2))
        for i, (text, limit) in enumerate(
            zip((service, login, password, domain), LIMITS)
        )
    ]
    return bytes(map(len, fields)) + b"".join(fields)


def parse_hello(hello, mode):
    if (
        len(hello) != HELLO_SIZE
        or hello[:4] != MAGIC
        or hello[4] != VERSION
        or hello[5] != mode
    ):
        raise ValueError("Wrong USB screen or incompatible FlipperPass version.")
    return hello[6:]


def make_frame(secret, session_id, mode, payload, nonce=None):
    if len(secret) != 16 or len(session_id) != 16:
        raise ValueError("Invalid session secret or identifier.")
    if mode not in (MODE_PASSWORD, MODE_RECORD):
        raise ValueError("Invalid import mode.")
    if mode == MODE_PASSWORD and not 1 <= len(payload) <= LIMITS[2]:
        raise ValueError("Invalid password length.")
    if mode == MODE_RECORD and not 6 <= len(payload) <= 4 + sum(LIMITS):
        raise ValueError("Invalid record length.")
    nonce = os.urandom(12) if nonce is None else nonce
    if len(nonce) != 12:
        raise ValueError("Invalid nonce.")
    key = HKDF(algorithm=hashes.SHA256(), length=32, salt=session_id, info=INFO).derive(
        secret
    )
    header = struct.pack(
        "<4sBBH16s12s", MAGIC, VERSION, mode, len(payload), session_id, nonce
    )
    return header + AESGCM(key).encrypt(nonce, payload, header)


def main():
    import serial
    from serial.tools import list_ports

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", nargs="?", help="Second Flipper USB serial port")
    parser.add_argument("--list", action="store_true", help="List serial ports")
    parser.add_argument(
        "--record", action="store_true", help="Send a complete new record"
    )
    args = parser.parse_args()
    if args.list:
        for port in list_ports.comports():
            print(port.device, port.description)
        return
    if not sys.stdin.isatty():
        parser.error("Run from an interactive terminal.")

    try:
        if args.record:
            service = input("Service: ")
            login = input("Login: ")
            domain = input("Expected domain (optional): ")
            password = getpass("Password (hidden): ")
            payload = record_payload(service, login, password, domain)
            mode = MODE_RECORD
            print("Unlock FlipperPass and open Import from PC.")
        else:
            payload = printable_ascii(
                getpass("Password (hidden): "), LIMITS[2], required=True
            )
            mode = MODE_PASSWORD
            print(
                "Unlock FlipperPass, create a new record and choose USB in its password field."
            )

        code = (
            getpass("32-character one-time code from Flipper (hidden): ")
            .replace(" ", "")
            .replace("-", "")
        )
        if len(code) != 32 or any(c not in "0123456789abcdefABCDEF" for c in code):
            raise ValueError(
                "The one-time code must be exactly 32 hexadecimal characters."
            )
        secret = bytes.fromhex(code)
        input(
            "Press OK Connect on Flipper; wait for its USB ports to appear, then press Enter here: "
        )
        port = args.port
        if not port:
            for candidate in list_ports.comports():
                print(candidate.device, candidate.description)
            port = input("Second Flipper USB serial port: ").strip()
            if not port:
                raise ValueError("No serial port selected.")
        with serial.Serial(port, 115200, timeout=3, write_timeout=3) as connection:
            connection.reset_input_buffer()
            connection.write(b"?\n")
            connection.flush()
            session_id = parse_hello(connection.read(HELLO_SIZE), mode)
            frame = make_frame(secret, session_id, mode, payload)
            if connection.write(frame) != len(frame):
                raise ValueError("Incomplete transmission.")
            connection.flush()
            print("Packet sent, not yet saved. Check the Flipper display.")
            print(
                "Keep USB connected. Press OK on Flipper to review, then save locally."
            )
            input("Press Enter here only after confirming or cancelling on Flipper: ")
    except (ValueError, UnicodeEncodeError, serial.SerialException) as exc:
        # Never print secret values or packet contents.
        raise SystemExit(
            "Secure import failed: "
            + type(exc).__name__
            + ". Verify the screen, field lengths, code and port."
        ) from None
    except (KeyboardInterrupt, EOFError):
        raise SystemExit("Cancelled.") from None


if __name__ == "__main__":
    main()
