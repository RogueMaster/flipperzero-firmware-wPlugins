#!/usr/bin/env python3
"""Check private release evidence and the public, commit-bound tag attestation."""
import argparse
import hashlib
import json
import re
import sys
from datetime import datetime
from pathlib import Path

from build_info import git

ROOT = Path(__file__).resolve().parents[1]
PROFILE = "ISO/IEC/IEEE 29119 + HIL v1"
COMMANDS = 10_000
CYCLES = 100
ROUNDS = 3
SOAK_SECONDS = 3600
MAX_GAP_MS = 5000
REVIEW = (
    "MENU-01",
    "USB-02",
    "SD-02",
    "UART-02",
    "FAULT-01",
    "DATA-01",
    "COMPAT-01",
    "REG-01",
)
INCIDENTS = ("crashes", "deadlocks", "unexpected_restarts", "unexplained_corruption")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def external(path):
    path = path.resolve()
    require(not path.is_relative_to(ROOT), "Keep evidence outside the checkout")
    return path


def candidate(clean=True):
    revision = git(ROOT, "rev-parse", "HEAD")
    require(re.fullmatch("[0-9a-f]{40}", revision or ""), "Cannot identify HEAD")
    if clean:
        require(
            git(ROOT, "status", "--porcelain") == "", "Use a clean release checkout"
        )
    release = json.loads((ROOT / "release.json").read_text())
    return {
        "profile": PROFILE,
        "plan": hashlib.sha256((ROOT / "docs/acceptance.md").read_bytes()).hexdigest(),
        "commit": revision,
        "version": release["version"],
        "firmware": release["firmware_sdk"],
    }


def new_report(identity, smoke):
    return {
        **identity,
        "mode": "smoke" if smoke else "release",
        "device": {},
        "hardware": {"status": "untested", "cycles": 0, "commands": 0, "rounds": []},
        "review": {
            case: {"status": "untested", "actual": "", "evidence": ""}
            for case in REVIEW
        },
        "incidents": dict.fromkeys(INCIDENTS),
        "approved_by": "",
    }


def check_keys(obj, keys, label):
    require(
        type(obj) is dict and obj.keys() == set(keys), f"Incomplete or unknown {label}"
    )


def number(obj, key, minimum=1, maximum=None):
    n = obj.get(key)
    require(
        type(n) is int and n >= minimum and (maximum is None or n <= maximum),
        f"Invalid or insufficient {key}",
    )
    return n


def digest(value):
    return isinstance(value, str) and re.fullmatch("[0-9a-f]{64}", value)


def validate(summary, expected):
    """Same policy before tag creation and on the hosted release runner."""
    check_keys(
        summary,
        [*expected, "mode", "hardware", "review", "incidents", "report_sha256"],
        "attestation fields",
    )
    require(
        all(summary[k] == v for k, v in expected.items()),
        "Wrong candidate or test plan",
    )
    require(
        summary["mode"] == "release" and digest(summary["report_sha256"]),
        "Missing full release evidence",
    )
    check_keys(summary["review"], REVIEW, "critical cases")
    for case in REVIEW:
        require(summary["review"][case] == "passed", f"{case} did not pass")
    check_keys(summary["incidents"], INCIDENTS, "incident counts")
    for key in INCIDENTS:
        number(summary["incidents"], key, 0, 0)

    hw = summary["hardware"]
    check_keys(
        hw,
        (
            "status",
            "cycles",
            "commands",
            "rounds",
            "stress_ms",
            "max_reply_us",
            "soak_ms",
            "samples",
            "max_gap_ms",
            "min_heap",
            "max_heap",
        ),
        "hardware results",
    )
    require(hw["status"] == "passed", "Physical hardware run did not pass")
    number(hw, "cycles", CYCLES)
    number(hw, "commands", COMMANDS)
    number(hw, "stress_ms")
    number(hw, "max_reply_us", 1, 1_000_000)
    number(hw, "max_heap", number(hw, "min_heap"))
    duration = number(hw, "soak_ms", SOAK_SECONDS * 1000)
    gap = number(hw, "max_gap_ms", 1, MAX_GAP_MS)
    require(
        (number(hw, "samples", 2) - 1) * gap >= duration,
        "Incomplete heartbeat coverage",
    )
    rounds = hw["rounds"]
    require(type(rounds) is list and len(rounds) == ROUNDS, "Missing hardware rounds")
    for index, result in enumerate(rounds, 1):
        check_keys(
            result,
            ("round", "USB-01", "UART-01", "SD-01", "REC-01", "log_sha256"),
            "hardware round",
        )
        number(result, "round", index, index)
        for case in ("USB-01", "UART-01", "SD-01", "REC-01"):
            require(result[case] == "passed", f"Round {index} {case} did not pass")
        require(digest(result["log_sha256"]), "Missing SD readback digest")
    require(len({r["log_sha256"] for r in rounds}) == ROUNDS, "Repeated SD evidence")


def validate_board(device):
    require(
        re.fullmatch(r"[A-Za-z0-9._+-]+", device["board"])
        and re.fullmatch(r"unknown|[0-9a-f]{12,40}", device["board_git"])
        and device["board_profile"] in ("wifi", "wifi_legacy")
        and device["board_state"] in ("clean", "dirty", "unknown"),
        "Invalid board build identity",
    )


def attest(report, expected):
    """Only allowlisted fields leave the private bench report."""
    require(
        report["mode"] == "release" and "interruption" not in report,
        "Smoke or interrupted runs cannot qualify",
    )
    for key, value in expected.items():
        require(report[key] == value, "Report does not match the release checkout")
    device = report["device"]
    check_keys(
        device,
        (
            "source",
            "git",
            "target",
            "flipper",
            "api",
            "board",
            "board_git",
            "board_state",
            "board_profile",
        ),
        "device fields",
    )
    require(
        all(isinstance(value, str) for value in device.values()),
        "Invalid device field type",
    )
    validate_board(device)
    require(
        device["source"] == "clean"
        and device["git"] == expected["commit"][:12]
        and device["flipper"] == expected["firmware"]
        and device["target"] == "7"
        and re.fullmatch(r"\d+\.\d+", device["api"]),
        "Missing or mismatched device build",
    )
    start = datetime.fromisoformat(report["started_utc"])
    finish = datetime.fromisoformat(report["finished_utc"])
    require(
        start.tzinfo
        and finish.tzinfo
        and (finish - start).total_seconds() >= SOAK_SECONDS,
        "Execution interval cannot cover the required soak",
    )
    require(
        isinstance(report["approved_by"], str) and report["approved_by"].strip(),
        "Missing test completion approval",
    )
    check_keys(report["review"], REVIEW, "review records")
    for case, record in report["review"].items():
        check_keys(record, ("status", "actual", "evidence"), f"{case} fields")
        require(
            all(isinstance(v, str) and v.strip() for v in record.values())
            and record["status"] == "passed",
            f"{case} requires a pass, observation and evidence",
        )
    summary = {
        **expected,
        "mode": report["mode"],
        "hardware": report["hardware"],
        "review": {key: item["status"] for key, item in report["review"].items()},
        "incidents": report["incidents"],
        "report_sha256": hashlib.sha256(
            json.dumps(report, sort_keys=True).encode()
        ).hexdigest(),
    }
    validate(summary, expected)
    return summary


def tag_message(summary):
    return (
        "Release v"
        + summary["version"]
        + "\n\n"
        + json.dumps(summary, indent=2, sort_keys=True)
        + "\n"
    )


def verify_tag(tag, expected):
    require(
        tag == "v" + expected["version"] and re.fullmatch(r"v\d+\.\d+\.0", tag),
        "Tag and release version differ",
    )
    # Read the annotated tag object itself. A lightweight tag has no evidence.
    raw = git(ROOT, "cat-file", "tag", "refs/tags/" + tag)
    require(raw, "An annotated release tag is required")
    header, _, body = raw.partition("\n\n")
    require(
        header.splitlines()[:3]
        == ["object " + expected["commit"], "type commit", "tag " + tag],
        "Tag does not directly identify this candidate",
    )
    # Git separates a tag's optional signature from its annotated message.
    # The acceptance check covers the message, independently of signer policy.
    signature = git(
        ROOT, "for-each-ref", "--format=%(contents:signature)", "refs/tags/" + tag
    )
    if signature:
        require(
            body.endswith("\n" + signature)
            and re.fullmatch(
                r"-----BEGIN (PGP|SSH) SIGNATURE-----\n.+\n-----END \1 SIGNATURE-----",
                signature,
                re.DOTALL,
            ),
            "Unexpected tag signature format",
        )
        body = body.removesuffix("\n" + signature).rstrip()
    payload = body.partition("\n\n")[2]
    require(payload, "Missing release acceptance summary")
    summary = json.loads(payload)
    validate(summary, expected)
    require(body == tag_message(summary).rstrip(), "Unexpected release annotation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument(
        "--report",
        type=Path,
        help="Validate private report and write adjacent .tag.txt",
    )
    group.add_argument(
        "--verify-tag", help="Check an existing annotated tag against HEAD"
    )
    args = parser.parse_args()
    try:
        expected = candidate()
        if args.report:
            path = external(args.report)
            report = json.loads(path.read_text(encoding="utf-8-sig"))
            message = tag_message(attest(report, expected))
            output = external(path.with_suffix(".tag.txt"))
            with output.open("x", encoding="utf-8", newline="\n") as stream:
                stream.write(message)
            print("Validated release annotation written to", output)
        else:
            verify_tag(args.verify_tag, expected)
            print(
                "Mandatory ISO 29119 and HIL acceptance verified for",
                expected["commit"],
            )
    except (OSError, KeyError, TypeError, AttributeError, ValueError) as error:
        sys.exit(f"Release blocked. {error}")


if __name__ == "__main__":
    main()
