#!/usr/bin/env python3
"""Capture the authorized bench Monza's two memory maps and restore public mode."""

import argparse
import json
from pathlib import Path
import serial

from uhf_module_capture import exchange, payload


VECTOR = Path("tools/fixtures/uhf_current_test_credential_sam.json")
OUTPUT = Path("build/uhf_vectors/current_monza_private_map.json")
PUBLIC_EPC = bytes.fromhex("00007238000078c6f76308d8")
PRIVATE_EPC = bytes.fromhex("31313130323139323938382d")


def command(port, record, name, opcode, data=b"", expected=None):
    replies = exchange(port, opcode, data, timeout=0.55)
    record.append(
        {"name": name, "tx": bytes((opcode,)).hex() + data.hex(), "rx": replies}
    )
    if len(replies) != 1:
        raise RuntimeError(f"{name}: expected one reply, received {len(replies)}")
    result = payload(replies[0], expected if expected is not None else opcode)
    return result


def select_epc(port, record, epc):
    data = bytes((1, 0, 0, 0, 0x20, len(epc) * 8, 0)) + epc
    if command(port, record, "select_" + epc.hex(), 0x0C, data) != b"\x00":
        raise RuntimeError("Select failed")


def qt(port, record, password, write=False, control=0):
    data = password + bytes((int(write), 1)) + control.to_bytes(2, "big")
    return command(
        port,
        record,
        "qt_write" if write else "qt_read",
        0xE5,
        data,
        expected=0xE6 if write else 0xE5,
    )


def read_words(port, record, password, bank, start, count, name):
    data = (
        password + bytes((bank,)) + start.to_bytes(2, "big") + count.to_bytes(2, "big")
    )
    reply = command(port, record, name, 0x39, data)
    ul = reply[0]
    if len(reply) != 1 + ul + 2 * count:
        raise RuntimeError(f"{name}: unexpected length")
    return reply[1 + ul :]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="UHF module CDC serial port")
    args = parser.parse_args()
    password = bytes.fromhex(
        json.loads(VECTOR.read_text())["diversified_access_password"]
    )
    record = []
    changed = False
    restored = False
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with serial.Serial(args.port, 115200, timeout=0.05) as port:
        try:
            if command(port, record, "region", 0x08) != b"\x02":
                raise RuntimeError("US region not configured")
            if command(port, record, "power", 0xB7) != b"\x07\xd0":
                raise RuntimeError("20 dBm not configured")
            if command(port, record, "rf_on", 0xB0, b"\xff") != b"\x00":
                raise RuntimeError("RF on failed")
            select_epc(port, record, PUBLIC_EPC)
            before = qt(port, record, password)
            if not before.endswith(b"\x40\x00") or PUBLIC_EPC not in before:
                raise RuntimeError("authorized tag is not in public mode")
            record.append(
                {
                    "name": "public_tid_0_5_without_password",
                    "rx": exchange(port, 0x39, bytes((0, 0, 0, 0, 2, 0, 0, 0, 6))),
                }
            )
            changed = True  # A lost write reply cannot prove the tag stayed public.
            written = qt(port, record, password, True, 0)
            if not written.endswith(b"\x00") or PUBLIC_EPC not in written:
                raise RuntimeError("private write did not acknowledge the target")
            select_epc(port, record, PRIVATE_EPC)
            private = qt(port, record, password)
            if not private.endswith(b"\x00\x00") or PRIVATE_EPC not in private:
                raise RuntimeError("private state did not verify")
            tid = read_words(port, record, password, 2, 0, 6, "private_tid_0_5")
            public_epc = read_words(
                port, record, password, 2, 6, 6, "public_epc_in_private_tid_6_11"
            )
            read_words(
                port, record, b"\x00" * 4, 2, 0, 6, "private_tid_without_password"
            )
            read_words(
                port, record, b"\x00" * 4, 2, 6, 6, "public_epc_without_password"
            )
            record.append(
                {
                    "name": "decoded",
                    "private_tid": tid.hex(),
                    "public_epc": public_epc.hex(),
                }
            )
            if public_epc != PUBLIC_EPC:
                raise RuntimeError("private map did not contain expected public EPC")
        finally:
            if changed:
                for attempt in range(3):
                    try:
                        select_epc(port, record, PRIVATE_EPC)
                        qt(port, record, password, True, 0x4000)
                        select_epc(port, record, PUBLIC_EPC)
                        check = qt(port, record, password)
                        if check.endswith(b"\x40\x00") and PUBLIC_EPC in check:
                            restored = True
                            break
                    except Exception as exc:
                        record.append(
                            {
                                "name": "restore_error",
                                "attempt": attempt + 1,
                                "error": str(exc),
                            }
                        )
            try:
                command(port, record, "rf_off", 0xB0, b"\x00")
            finally:
                OUTPUT.write_text(
                    json.dumps(
                        {"events": record, "restored_public": restored}, indent=2
                    )
                    + "\n"
                )
    if changed and not restored:
        raise RuntimeError(
            "BENCH TAG PUBLIC RESTORATION IS UNCONFIRMED: " + str(OUTPUT)
        )
    print(OUTPUT)


if __name__ == "__main__":
    main()
