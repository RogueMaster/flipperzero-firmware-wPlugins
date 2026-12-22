#!/usr/bin/env python3
"""Run the existing C tests on a host compiler, optionally under ASan/UBSan."""
import argparse
import json
import os
import re
from pathlib import Path
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def run(args, env):
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), cwd=ROOT, env=env, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--firmware-root", type=Path)
    parser.add_argument("--exporter", type=Path)
    args = parser.parse_args()
    config = json.loads((ROOT / ".github/host-tests.json").read_text())
    header = (ROOT / "src/version.h").read_text()
    major = int(re.search(r"#define FW_VERSION_MAJOR (\d+)", header)[1])
    minor = int(re.search(r"#define FW_VERSION_MINOR (\d+)", header)[1])
    if not re.search(
        r"fap_version=\(" + str(major) + r",\s*" + str(minor) + r"\)",
        (ROOT / "application.fam").read_text(),
    ):
        raise ValueError("Application manifest and version header disagree")
    if (
        json.loads((ROOT / "release.json").read_text())["version"]
        != f"{major}.{minor}.0"
    ):
        raise ValueError("Device release version differs from application version")
    for folder in [".tools/test-build", ".tools/tests"]:
        (ROOT / folder).mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["ZIG_GLOBAL_CACHE_DIR"] = str(ROOT / ".tools/zig-global-cache")
    env["ZIG_LOCAL_CACHE_DIR"] = str(ROOT / ".tools/zig-local-cache")
    env["ASAN_OPTIONS"] = "detect_leaks=1:halt_on_error=1"
    env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
    if args.exporter:
        env["FZWIFI_LOG_EXPORTER"] = str(args.exporter.resolve(strict=True))
    flags = ["-std=c17", "-Wall", "-Wextra", "-Werror", "-pedantic", "-g", "-O1"]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if os.name != "nt":
        flags += ["-D_POSIX_C_SOURCE=200809L"]
    count = 0
    for target in config["targets"]:
        if target.get("firmware") and not args.firmware_root:
            continue
        sources = list(target["sources"])
        includes = list(target.get("includes", []))
        if target.get("firmware"):
            firmware = args.firmware_root.resolve(strict=True)
            sources += [str(firmware / p) for p in config["firmware_sources"]]
            includes += [
                str(firmware / p) for p in ["main", "tests/host/include", "tests/host"]
            ]
        executable = (
            ROOT
            / ".tools"
            / ("tests" if config["project"] == "fz-wifi-companion" else "test-build")
            / target["name"]
        )
        if os.name == "nt":
            executable = executable.with_suffix(".exe")
        run(
            [
                *shlex.split(args.cc),
                *flags,
                *["-I" + p for p in includes],
                *["-D" + p for p in target.get("defines", [])],
                *sources,
                "-o",
                executable,
            ],
            env,
        )
        run([executable, *target.get("args", [])], env)
        count += 1
    for test in config.get("python", []):
        run([sys.executable, test], env)
    if args.exporter:
        for test in config.get("exporter_python", []):
            run([sys.executable, test], env)
    if config["project"] == "fz-wifi-companion":
        validate_reports()
    print(
        f"PASS: {count} compiled C test executables, plus configured Python/report checks"
    )
    if config.get("firmware_sources") and not args.firmware_root:
        print("Board integration is optional; pass --firmware-root to run it locally.")
    if config.get("exporter_python") and not args.exporter:
        print(
            "Rust-exporter integration is optional; pass --exporter to run it locally."
        )


def validate_reports():
    folder = ROOT / ".tools/tests"
    rows = [
        json.loads(line)
        for line in (folder / "auto-report-fixture.jsonl").read_text().splitlines()
    ]
    maximum = json.loads((folder / "auto-report-max.jsonl").read_text())
    assert len(rows) == 2 and not rows[0]["final"] and rows[1]["final"]
    assert (
        rows[1]["status"] == "success" and rows[1]["clients"][0]["indicator_mask"] == 15
    )
    assert rows[1]["clients"][0]["validation"] == "structural_only"
    assert maximum["ssid"] == '"' * 32 and maximum["reason"] == "\\" * 63
    assert len(maximum["clients"]) == 32 and all(
        c["reason"] == '"' * 63 for c in maximum["clients"]
    )
    batch = [
        json.loads(line)
        for line in (folder / "batch-report-fixture.jsonl").read_text().splitlines()
    ]
    assert len(batch) == 2 and not batch[0]["final"] and batch[1]["final"]
    assert batch[1]["kind"] == "batch" and batch[1]["status"] == "stopped"
    assert batch[1]["completed"] == 2 and len(batch[1]["aps"]) == 32
    assert batch[1]["reason"] == "\\" * 63 and all(
        a["ssid"] == '"' * 32 for a in batch[1]["aps"]
    )
    assert sum(a["outcome"] == "not_run" for a in batch[1]["aps"]) == 30
    print("PASS: Independent JSONL report parsing and content verification")


if __name__ == "__main__":
    main()
