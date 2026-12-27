"""Command line entry point for an offline Flipper Survey report."""

import argparse
from decimal import Decimal, DecimalException
from pathlib import Path
import sys

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from host.analysis import Range, analyze, compare
from host.report import write_reports


def pair(value, multiplier, maximum):
    try:
        left, right = [Decimal(part) * multiplier for part in value.split(":")]
        if not (
            left.is_finite()
            and right.is_finite()
            and 0 <= left <= right <= maximum
            and left == left.to_integral_value()
            and right == right.to_integral_value()
        ):
            raise ValueError
        return int(left), int(right)
    except (DecimalException, ValueError):
        raise argparse.ArgumentTypeError(
            "Expected an ordered LOW:HIGH pair within the supported precision and bounds."
        ) from None


def frequency_range(value):
    low, high = pair(value, 1_000_000, 2**32 - 1)
    return Range(f"{low / 1e6:g}–{high / 1e6:g} MHz", low, high)


def time_window(value):
    return pair(value, 1000, 2**48)


def bounded_int(low, high):
    def parse(value):
        try:
            number = int(value)
        except ValueError:
            raise argparse.ArgumentTypeError("Expected an integer.") from None
        if not low <= number <= high:
            raise argparse.ArgumentTypeError(
                f"Expected an integer from {low} to {high}."
            )
        return number

    return parse


def parser():
    p = argparse.ArgumentParser(
        description="Flipper Survey: analyze local SGS1 recordings and legacy RF Survey sweep CSV offline."
    )
    p.add_argument("files", nargs="+", type=Path)
    p.add_argument(
        "--output",
        required=True,
        type=Path,
        help="New directory for report.html and summary.json",
    )
    p.add_argument(
        "--label",
        action="append",
        help="Optional recording label, repeated once per input in order",
    )
    p.add_argument(
        "--threshold",
        type=bounded_int(-127, 127),
        default=-85,
        help="Common threshold in dBm (strictly above, default -85)",
    )
    p.add_argument(
        "--legacy-bandwidth-hz",
        type=bounded_int(1, 2**32 - 1),
        help="Independently established nominal bandwidth of all legacy inputs, in Hz",
    )
    p.add_argument(
        "--bandwidth-evidence",
        help="Attest the independent source that establishes the supplied bandwidth for every legacy input",
    )
    p.add_argument(
        "--range",
        dest="ranges",
        action="append",
        type=frequency_range,
        default=[],
        help="Extra descriptive frequency range LOW:HIGH in MHz, repeatable (up to 8)",
    )
    p.add_argument(
        "--window",
        action="append",
        type=time_window,
        default=[],
        help="Extra descriptive time window START:END in seconds from first row, repeatable (up to 8)",
    )
    p.add_argument(
        "--motion",
        action="append",
        choices=["stationary", "moving", "unknown"],
        help="Motion context, repeated once per input",
    )
    p.add_argument(
        "--power",
        action="append",
        choices=["battery", "USB", "mixed", "unknown"],
        help="Declared legacy power context, repeated once per input",
    )
    return p


def next_measurement(recordings, comparison):
    if any(
        r["quality"] == "invalid" or r["integrity"] in ("incomplete", "corrupt")
        for r in recordings
    ):
        return "Record a new full-grid run and check the file and valid visits before interpreting changes."
    if any(r["quality"] == "limited" for r in recordings):
        return "Record at least 20 complete full-grid sweeps with matching settings and no pauses over 10 seconds."
    if comparison and comparison["status"] == "excluded":
        return "Use the same grid, receiver bandwidth, preset, gain and settling time for a matched recording."
    return "Repeat at one fixed site with the same receiver settings, motion and power source to check the readings."


def main(argv=None):
    p = parser()
    args = p.parse_args(argv)
    count = len(args.files)
    if count > 16 or len(args.ranges) > 8 or len(args.window) > 8:
        p.error("Use at most 16 input files, 8 additional ranges and 8 time windows.")
    for option, values in (
        ("--label", args.label),
        ("--motion", args.motion),
        ("--power", args.power),
    ):
        if values is not None and len(values) != count:
            p.error(f"{option} must occur once per input file.")
    if args.label and any(len(label) > 200 for label in args.label):
        p.error("Recording labels must be at most 200 characters.")
    if bool(args.legacy_bandwidth_hz) != bool(
        args.bandwidth_evidence and args.bandwidth_evidence.strip()
    ):
        p.error(
            "Supply both --legacy-bandwidth-hz and nonempty --bandwidth-evidence together."
        )
    if args.output.exists() or args.output.is_symlink():
        p.error("Output directory already exists. Choose a new directory.")
    labels = args.label or [f"Recording {n + 1}" for n in range(count)]
    motion = args.motion or ["unknown"] * count
    power = args.power or ["unknown"] * count
    recordings = []
    seen = {}
    for path, label, movement, supply in zip(args.files, labels, motion, power):
        report = analyze(
            path,
            label,
            args.threshold,
            args.ranges,
            args.window,
            args.legacy_bandwidth_hz,
            args.bandwidth_evidence,
            movement,
            supply,
        )
        digest = report.get("digest_sha256")
        if digest is not None:
            if digest in seen:
                report["warnings"].append(f"Duplicate input bytes: {seen[digest]}.")
            else:
                seen[digest] = label
        recordings.append(report)
    comparison = compare(*recordings) if count == 2 else None
    summary = {
        "schema_version": 1,
        "threshold_dbm": args.threshold,
        "threshold_rule": "strictly greater than",
        "units": {
            "frequency": "Hz",
            "signal": "dBm",
            "difference": "dB",
            "relative_time": "ms",
        },
        "screening_rules": {
            "min_complete_sweeps": 20,
            "min_valid_visits_per_band_fraction": 0.95,
            "max_sweep_interval_ms": 10000,
            "comparison_min_sweeps_per_side": 20,
            "comparison_min_median_difference_db": 6,
        },
        "recordings": recordings,
        "comparison": comparison,
        "next_measurement": next_measurement(recordings, comparison),
    }
    try:
        write_reports(args.output, summary)
    except OSError as error:
        print(
            f"Unable to create the report directory or files (OS error {error.errno}).",
            file=sys.stderr,
        )
        return 2
    for report in recordings:
        print(
            f'{report["label"]!r}: integrity {report["integrity"]}, quality {report["quality"]}'
        )
    print("Wrote report.html and summary.json.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
